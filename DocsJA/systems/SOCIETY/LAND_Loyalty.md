# 寝返り（倒戈）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Loyalty` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/倒戈.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Loyalty` | `Source/XWCore/Public/World/Loyalty.h`<br>`Source/XWCore/Private/World/Loyalty.cpp` |
| `XWCore: World/LoyaltyParams` | `Source/XWCore/Public/World/LoyaltyParams.h` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Loyalty`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Chronicle` | 書き |
| `BASE.Network` | 読み書き |
| `AGENT.Sequence` | 読み |
<!-- AUTO:END -->

## 概要

都市が誰のものになるかを、城内の人々の立場（関係ネットワークの立場モジュール：国への帰属意識、国の首長への忠誠）による投票で決める。都市そのものに「忠誠度」の数値はない。
毎年、他国に傾いた票が線を越えた城はその国へ寝返り、誰にも帰属しない人が過半になった城は国を離れて信仰なき都市になる。
駐屯による威圧、抵抗者による産出の減少、隣国の引力と自国の手当て、攻め落とした城への懐柔・鎮圧・教化もこの系統が持つ。

## 構成要素

### データ構造（`Source/XWCore/Public/World/Loyalty.h`・`LoyaltyParams.h`）

| 名前 | 中身 |
| --- | --- |
| `FLoyaltyParams`（`LoyaltyParams.h`） | `Params.csv` の Loyalty 段：公民圧力（`CitizenPressureScale` / `CitizenPressureRange` / `PullMaxPerYear`）、投票（`GovernorShare` / `DefectThreshold` / `DefectLineByMorale` / `DisbandLineByMorale` / `LeanLoyaltyBelow`）、離散（`DisbandIdentityBelow` / `DisbandShare`）、駐屯（`GarrisonFearPerStrength` / `GarrisonFearMax` / `GarrisonTerrorPerYear` / `CowedFear`）、攻略後の令（`PacifyWindowYears` / `PacifyYears` / `Conciliate*` / `Suppress*` / `EdifyFaith` / `EdifyPickBase` / `EdifyPickFaith`）、`ResistYieldPenalty`。値は `FXWWorld::LoyaltyParams` に入る |
| `FCityCare` | 自国の手当て（毎年の帰属意識の増減）：`Buildings`、`Governance`（いまは出所がなく常に 0、表示のために残す）、`GetTotal()` |
| `FCityGarrison` | 駐屯と抵抗：`People`、`Leaning`、`Resisters`、`Strength`、`GetResistShare()` |
| `FDefectionPoll` | 投票の結果：`LeaningTo`（最多票の外国）、`Share`、`Cities`（合同投票の城数） |
| `EPacifyResult` | 攻略後の令の判定：`Ok`・`NoCity`・`NotCaptured`・`AlreadyChosen`・`BadKind`・`EdifyForbidden` |

### 関数（`namespace XWLoyalty`）

| 関数 | 役割 |
| --- | --- |
| `TickYearPressure` | 毎年・立場の前：駐屯による威圧 |
| `TickYearJudge` | 毎年・民心の後：隣国の引力と自国の手当てを帰属意識に書き、投票し、すべて判定してから寝返り・離散を実行 |
| `Poll` | その城がいま投票したら誰に何票か（観察層、読み取り、効果条件「不分心」も使う） |
| `GetGarrison` | 駐屯と抵抗の集計（産出の減少、観察層、読み取り） |
| `GetCityCare` | 自国の手当ての内訳 |
| `CanPacify` / `Pacify` / `GetPacifyTurnsLeft` | 攻略後の令（`Conciliate` / `Suppress` / `Edify`）の可否・実行・残りターン |
| `TickTurnPacify` / `TickYearPacify` | AI の城の令の選択（毎ターン）、懐柔・教化の年次結算 |

内部では効果骨格の条件「不分心」`Undivided`（`FXWModifierConditionRegistrar`）を登録する。寝返りの所有者変更は `XWCityDefense::ChangeOwner`、首都の選び直しは `XWCityDefense::PickCapital` を使う（占領と共通）。

### 年頭の順序（`XWWorldTurn.cpp` の `FXWWorld::ResolveYear`）

| 順 | 処理 |
| --- | --- |
| 1 | `XWBonds::TickYearTogether`（人際） |
| 2 | `XWLoyalty::TickYearPressure`（駐屯の威圧。立場が忠誠を計算する前に畏怖を書く） |
| 3 | 名分（`XWAuthority::TickYear`）・信仰の人から人への伝播・同一陣線 → `XWStances::TickYear`（立場） → `XWSerenity::TickYear`（民心） |
| 4 | `XWLoyalty::TickYearJudge`（引力と手当て → 投票 → 寝返り → 離散） |
| 後段 | `XWLoyalty::TickYearPacify`（懐柔・教化の結算）。毎ターンは `TickTurnPacify` |

## 主なルール

| 項目 | 内容 |
| --- | --- |
| 他国 X に傾く | X への帰属意識 ＞ 自国への帰属意識、かつ国の首長（王がいれば王、いなければ代表者）への忠誠 ＜ `LeanLoyaltyBelow` ＝ 30。X は帰属意識が最も高い外国（同値なら番号の小さい方、滅んだ文明は除く）。主人公と王は傾かない |
| 自国に忠実 | 自国への帰属意識 ≥ どの外国への帰属意識、かつ首長への忠誠 ≥ 30。主人公と王は常に忠実。それ以外は中立 |
| 投票 | 毎年 1 回。在任の城主が全体の一定割合（政体の `DefectGovernorShare`、空欄なら `GovernorShare` ＝ 0.4。現在の唯一の政体では 0.45）を持ち、残りを市民で均等に分ける。城主不在なら全票が市民、城主しかいなければ城主の全票。自国の人だけを数え、怪物は数えない。同じ国へ傾いた票が線を越えればその国へ寝返る（複数なら最多票、同票は番号の小さい方）。全都市を判定してから実行する |
| 寝返りの線 | `DefectThreshold` ＝ 0.5 × 民心の段階ごとの倍率 `DefectLineByMorale`（太平 1.2・平穏 1.0・不安 0.85・騒乱 0.7・狂乱 0.5）。民心が低いほど寝返りやすい |
| 政体による投票 | 体制表 `Regimes.csv` の政体ごと：`DefectGovernorShare`（城主の票の割合、空欄は `GovernorShare`）、`DefectFaithWeight`（自国の主神を主に信じる市民 1 人の票の重み、空欄は 1）、`DefectTerritory`（同じ領地の自国の城をまとめて投票し、投票人数で加重して合成、越えれば一緒に寝返る）。「不分心」は常にその城だけを見る。各国とも表の唯一の行 `Polity.Abdication` を使い（見えず、替えられない）、その値は城主の割合 0.45、信仰の重み 1（空欄）、合同投票なし |
| 寝返り | 自国に忠実な人は城を出て（`LeaveCity`、周囲 1 マスに立つ、自国のまま）、出られない人は中立として残る。城主が城と一緒に移らなければ空席。他の人は城とともに国を替える（`XWCityDefense::ChangeOwner`：市民の文明の変更、首都の引き継ぎ）。年代記「都市の寝返り」`CityDefected`（重要度 2） |
| 離散 | 寝返らなかった城で、自国の人（人数、怪物除く）の過半（`DisbandShare` ＝ 0.5）が「誰にも帰属しない」＝ 自国にもどの外国にも帰属意識 ＜ `DisbandIdentityBelow` ＝ 20 × `DisbandLineByMorale`（太平・平穏・不安 1.0、騒乱 1.2、狂乱 1.5）なら、城は国を離れ信仰なき都市になる（文明が滅んだときと同じ種類の城）。旧主を慕う被占領者、旧国を慕う移住者は「帰属なし」に数えない |
| 離散の後 | 自国に忠実で自国への帰属意識が 20 以上の人は城を出る。残る自国の人は帰属なしの人になる。区域・建物・道具はそのまま、城主は空席。首都なら自国に残る最も古い城を首都にする（`XWCityDefense::PickCapital`）。年代記「都市の離散」`CityDisbanded` |
| 他国に心を寄せる人 | 城内の自国の人（怪物と主人公を除く）で、ある外国への帰属意識が自国より高い人（占領された城の人が旧主を慕う場合を含む） |
| 駐屯 | 城内で自国に心を寄せ、立っている人。強さ ＝ 各人の序列ごとの係数（`Sequences.csv` の `GarrisonWeight`：凡人 1・信徒 1.25・司祭 1.5・主教 2・天使 2.6・準神 3）の和 |
| 駐屯の威圧 | 毎年・立場の前：他国に心を寄せる各人の首長への畏怖 ＋ min(`GarrisonFearMax` ＝ 15, `GarrisonFearPerStrength` ＝ 10 × 駐屯の強さ ÷ 心を寄せる人数)、心境「恐怖」＋`GarrisonTerrorPerYear` ＝ 5（事由 Garrison）。畏怖は立場の式で忠誠に入り（+0.2 × 畏怖）、毎年 10 ずつ忘れられる |
| 抵抗 | 他国に心を寄せ、首長への畏怖が `CowedFear` ＝ 30 未満の人が抵抗者。城の全産出 ×（1 − `ResistYieldPenalty` ＝ 0.5 × 抵抗者の割合）。期限はなく、帰属意識が戻るか、改宗するか、威圧されれば終わる |
| 帰化 | 「この国の人か」は関係ネットワークの身分「国民」（文明への排他ラベル）。立場の年次処理が未付与の人に与え、自国への帰属意識を 50 以上に引き上げる（`XWStances::Naturalize`）。占領された人は人際事件表 `CapturedCitizen` でその場で身分を得、帰属意識は 10 から（`CapturedIdentity`） |
| 信仰なき都市の取得 | 文明を持つ人が城の縁に立つとき、城内に帰属なしの人がいなければその国のものになる。いれば、彼らの（来た国への帰属意識＋来た者への好意）÷ 2 の平均が `CivBirth.ShelterAttitude` ＝ 20 以上なら受け入れ：城はその国に、城内の人は入籍（身分「国民」、帰属意識 30 以上、`CivBirth.ShelterIdentity`、事由 Sheltered）、世界事件「庇護」`Sheltered`。足りなければ受け入れず、攻め落とすしかない |
| 攻略の威圧 | 城が攻め落とされると、城内の人の新しい主の国の首長への畏怖 ＋30（人際事件表 `Conquered`） |
| AI の駐屯 | 規則 AI（ヨグの国は動かない）：自国の城の駐屯の強さ ＜ 0.3 × 他国に心を寄せる人数（`AIRules.csv` の `GarrisonStrengthPerLeaning`）のとき、3 歩で城に戻れる自国の人（空間骨格の範囲 `Walk3`）を駐屯係数の高い順に補う。縁の 1 マスにいればその場で入城、遠ければ「駐屯」の仕事で向かわせ、足りれば終える（`Rule.JobEnd.GarrisonEnough`）。救助中の人は動かさない |
| ヨグの城 | 保護はない。唯一の城でも寝返りや離散は起きる。その前に主人公とヨグの非凡者が城を出て亡命し、ヨグの国は解散せず、ゲームも終わらない（主人公の死だけが結末） |
| 隣国の引力 | 毎年：9 マス（`CitizenPressureRange`）以内の外国 X の公民圧力（人口 ÷ 距離 × `CitizenPressureScale` ＝ 1）が自国側（自城の人口＋自国の近隣の城）を上回ると、城内の自国の人の X への帰属意識 ＋ 差、最大 `PullMaxPerYear` ＝ 5（事由 NeighborPull） |
| 自国の手当て | 毎年：城の人の自国への帰属意識 ＋ 効果骨格の「毎年の帰属意識」`IdentityPerYear`（建物・体制・国策・教義・構築神跡など、すべて事由 Buildings）。事由 Governance の項は出所がなく常に 0。厭戦は帰属意識を減らさない |
| 「不分心」の文化 | 旧支配者のオベリスクは、城に他国へ傾く票が 0 のとき文化 ＋1（`Yield.Culture 1 \| Undivided`）。条件 `Undivided` はこの系統が効果骨格に登録する |
| 攻略後の令 | 攻め落としてから `PacifyWindowYears` ＝ 1 年以内に、城の指令 `PacifyCity` で三つから一つを一度だけ（`FCity::PacifyKind`、再び攻め落とされればやり直し）。懐柔 `Conciliate`：`PacifyYears` ＝ 3 年、城の産出 `ConciliateYieldPct` ＝ −25%（効果骨格）、城の自国の人の新王への好意 ＋`ConciliateAffection` ＝ 5・信頼 ＋`ConciliateTrust` ＝ 5／年。鎮圧 `Suppress`：外国への帰属意識が最も高い `SuppressCount` ＝ 2 人をその場で処刑（城主・王は除外、誰も傾いていなければ殺さない）、他の人の新王への恐れ ＋`SuppressFear` ＝ 15・心境「恐怖」＋`SuppressTerror` ＝ 10、死者の親・子・兄弟姉妹・配偶者と、死者を友・親友・恋人とする人の城主と新王への憎悪 ＋`SuppressHatred` ＝ 30。教化 `Edify`：3 年、城の自国の人の自国の主神への信仰度 ＋`EdifyFaith` ＝ 10／年。自国に主神がなければ選べない（`EdifyForbidden`） |
| AI の令の選び方 | 城主の着任後、城主の性格で選ぶ：「情に厚い」→ 懐柔、「根に持つ」→ 鎮圧、自国の主神への信仰度（`EdifyPickBase` ＝ 0.8 ＋ `EdifyPickFaith` ＝ 0.45 × 信仰度 ÷ 100）→ 教化、の最も高いもの |
| 読み取り | 観察層：他国に傾く人がいれば `leaningTo`・`defectShare`、抵抗者がいれば `resistShare`。長時間シミュレーションの城の行 `(defect N% to X \| care +N \| leaning N resisting N garrison N)` |

## 状態とセーブ

この系統自身のセーブ項目は都市の令の 2 つだけで、立場（帰属意識・忠誠・畏怖）は関係ネットワークにある。

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 帰属意識・忠誠・畏怖・恐怖・身分「国民」 | 関係ネットワーク（Stance 類の `Identification`・`Loyalty`・`Citizen`、Emotion 類の `Fear`、Self 類の心境 `Terror`） | 関係ネットワークと一緒に保存 |
| 攻略後に下した令と期限 | `FCity::PacifyKind`（`FName`）、`FCity::PacifyUntil`（`int32`） | 入る（`FCity` の `operator<<`、セーブ版 125 で追加） |
| 攻め落とされたターン | `FCity::CapturedTurn`（令を出せる期間の起点） | 入る（`FCity` の `operator<<`） |
| パラメータ | `FXWWorld::LoyaltyParams` | 入らない（`Params.csv` から読む） |

## 文字表

| ファイル（`zh-Hans` / `ja` 共通） | キー | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EPacifyResult.*`（`Ok` ～ `EdifyForbidden`、`Default`） | 攻略後の令の判定結果（`GetPacifyResultName`） |
| `Panels.csv` | `Pacify.Conciliate`・`Pacify.Suppress`・`Pacify.Edify` | 令の名前（懐柔・鎮圧・教化）。`Pacify.Conciliate` は懐柔による産出減の出所名にも使う |
| `Data.csv` | `ModifierEffects.YieldPct.<産出>.Name`（`Food` / `Production` / `Gold` / `Science` / `Culture` / `Divinity`） | 懐柔の産出減の効果語（コード側の効果語は `YieldPct.Food` など 6 種の産出）の表示名 |
| `Chronicle.csv` | `ChronicleText.CityDefected`・`ChronicleText.CityDisbanded` | 年代記の文（年代記系統が引く） |
| `UI_City.csv` | `UI.City.Defect`・`UI.City.DefectLine`・`UI.City.MoraleSummary`・`UI.City.VotesApprox`・`UI.City.EffIdentity`・`UI.City.GarrisonLine`・`UI.City.Src.Resist` など | 都市パネルの寝返り・抵抗・駐屯の表示（画面側のキー） |

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の「都市パネル（城市面板）」行 | 「城内の人と民心」ページ：民心ブロックの寝返り行（傾く先の国、傾いた票と寝返りの線の比較バー、線を越えれば「高」・越えなければ「低」・誰も傾いていなければ「無」）、4 つの結果欄の「寝返りの線」。攻め落とした城では最上部に「攻略後の処置」（令、残り年数、領地の合同投票の城数、他国に傾く人と抵抗者）。抵抗による産出減は出所ブロックの「抵抗」行 |
