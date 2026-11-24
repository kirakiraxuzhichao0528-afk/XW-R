# 好みと欲求（爱好与需求）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Tastes` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/爱好与需求.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Tastes` | `Source/XWCore/Public/World/Tastes.h`<br>`Source/XWCore/Private/World/Tastes.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Tastes`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 読み |
| `BASE.Network` | 読み書き |
| `YOG.Reason` | 読み書き |
<!-- AUTO:END -->

## 概要

人が珍品それぞれをどれだけ好むか嫌うか（好み）と、その人がいま何を欠いているか（欲求）を扱う。好みの値は関係ネットワーク（人 → 興味の「好み」`Fondness`・「嫌悪」`Aversion`）に置き、この系統は出生時の初期値を決め、欲求をその場で計算する。
好みと欲求は贈り物の効き目、交渉の条件、民心の喜び、外交・交易の値付けに読まれ、人物パネルの「望むもの」として見える。贈り物（指令 `Gift`）の実行もこの系統が持つ。

## 構成要素

### データ構造

| 名前 | 場所 | 中身 |
| --- | --- | --- |
| `FTasteParams` | `World/Interests.h` | `Params.csv` の Tastes 段（初期値・段階の線・贈り物・規則 AI・民心・外交値付けの数） |
| `ETasteTier` | `World/Interests.h` | `Hate`・`Dislike`・`Neutral`・`Like`・`Love` |
| `FAppeasementNeed` | `World/Tastes.h` | 理性の葉が何枚足りないか：`Missing`、品級の範囲 `MinTier` ～ `MaxTier`、1 枚ごとの主属性 `Attributes` |
| `FPersonNeeds` | `World/Tastes.h` | 欲求（保存しない）：`Luxuries`（欲しい珍品）、`Promotion`（昇格に足りない葉）、`GearSlot` / `GearTarget` / `Gear`（装備の格上げに足りない葉）、`bWantsGaze`（神の注視を望む） |
| `EGiftResult` | `World/Tastes.h` | 贈れるかの判定結果：`Ok`・`NoGiver`・`NoRecipient`・`SamePerson`・`NotMet`・`NoLuxury`・`NotInVault`・`NotGiftable`・`NotRuler`・`Nothing` |
| `FGiftOption` | `World/Tastes.h` | 贈れる品 1 つと効果の見込み：`Luxury` か `Item`、`Affection`、`bFillsNeed`、`Tier` |

### 関数（`namespace XWTastes`）

| 関数 | 役割 |
| --- | --- |
| `SeedTastes` | 出生時の好みの初期値（「出生」`Born` 信号の受け手 `OnTasteSignal` から呼ぶ） |
| `GetNeeds` | その人の欲求を計算 |
| `CanGive` / `Give` / `PreviewGift` / `GetGiftOptions` | 贈り物の可否、実行、効果の見込み、贈れる品の一覧（効果の高い順） |
| `FillsNeed` | その葉・装備がその人の欲求（昇格・装備）を埋めるか |
| `IsNeededInCiv` | その国に使える人が 1 人でもいるか（交易の値付け用） |
| `FNeedCacheScope` / `InvalidateNeedCache` | `IsNeededInCiv` の結果を（国, 品）ごとに 1 回だけ計算するキャッシュ。どの指令が実行されても無効化 |

好みの読み書き自体は `XWInterests::GetTaste` / `AddTaste` / `GetTasteTier`（関係ネットワーク系統）を使う。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 「望むもの」 | 珍品への好み＋計算した欲求＋個人目標（関係ネットワークの「個人目標」）。好みを持つのは珍品（34 種、名前は資源表のもの）だけ。興味一覧の活動・物事・原始的欲望の行は残すが、人はそれらに好みを持たない |
| 好みの値 | 好み − 嫌悪、−100 ～ 100（`XWInterests::GetTaste`）。正の変化は好みに、負の変化は嫌悪に足す（`AddTaste`、出所を記録）。自然には戻らない |
| 段階 | `LoveLine` ＝ 60 以上で大好き、`LikeLine` ＝ 25 以上で好き、−24 ～ 24 はどちらでも（表示しない）、−25 以下で嫌い、−60 以下で大嫌い |
| 初期値を決める時 | 「出生」信号のとき（アダムの投入、出生プール、アダムの孕み、城での出産のいずれも発信。親を記録してから発信）。すでに好みを持つ人は決め直さない。信号を経ない人（主人公・怪物）は好みを持たない |
| 初期値：親 | 珍品ごとに両親の好みの平均 × `ParentShare` ＝ 0.5（片親なら片親の値） |
| 初期値：ランダム | 珍品 `LuxuryLikeCount` ＝ 2 種に ＋`LuxuryLike` ＝ 40、`LuxuryDislikeCount` ＝ 1 種に −`LuxuryDislike` ＝ 30（重複なし）。世界の種＋人のハンドルから計算し、乱数流は使わない |
| 欲求：珍品 | 好き・大好きの珍品のうち自国にないもの（領土に改良済みの産地がなく、蔵にも 1 つ未満）を好みの高い順に最大 `NeedLuxuryMax` ＝ 3 種 |
| 欲求：昇格 | 昇格の検査どおり：次の段に要る枚数、品級が適合か一段上、主属性が自分の途径の主属性、種類がすべて異なる、を自分の身に持つ分で数え、足りなければ欠ける（首都の国庫は数えない）。天使以上は対象外 |
| 欲求：装備 | 武器・防具のうち格の低い方（空きは最低扱い）を次の格へ上げるのに要る理性の葉：精製は並 ～ 良品、秘紋は無瑕 ～ 完璧、神鋳は伝説 ～ 神話。各枚の主属性はその装備のタグに合うこと。自分の身と首都の国庫で足りなければ欠ける。両方とも神鋳なら欲しがらない |
| 欲求：注視 | 主に信じる神がいて、まだその神に注視されていない |
| 贈り物：誰が何を | 指令 `Gift`。自国の誰でも、自国または他国（その文明と面識あり）の人に贈れる。自分の身にある理性の葉・装備・珍品（個人の持ち分）は誰でも贈れ、珍品は自分の分から先に出す。国庫の品（国庫の珍品 1 つ、首都の国庫の葉と装備）は王（王がいなければ代表者）だけが贈れる |
| 贈り物：品の行き先 | 珍品は贈った時点で消費。葉と装備は受け手の身（私財）へ入り、その装備枠が空なら即座に装着 |
| 贈り物：好意 | 受け手の好みで決まる：大好き `GiftLove` ＝ +10、好き `GiftLike` ＝ +5、どちらでも `GiftNeutral` ＝ +2、嫌い `GiftDislike` ＝ −5、大嫌い `GiftHate` ＝ −10（負は嫌悪として記録）。葉と装備は好みに入らず、欲求を埋める（または今の装備より良い）なら大好き扱い＋恩義 `GiftNeedGratitude` ＝ +5、そうでなければどちらでも扱い。同じ組で `GiftDecayTurns` ＝ 3 ターン（1 ターン＝1 年）以内に贈り重ねるたびに効果は半分 |
| 贈り物：好みの変化 | 珍品を 1 つ受け取るとその珍品への好み ＋`GiftTasteGain` ＝ 5。国庫の品を贈られて手放したことは「奪われた」扱いにせず、好みも恨みも変わらない |
| 贈り物：他国の首長 | 受け手が他国の首長なら、その国から贈り手の文明への関係値 ＋ 好意 × `GiftOpinionScale` ＝ 1（出所「贈り物をした」） |
| 贈り物：規則 AI | 毎年 1 回、王が自分への忠誠が `AiGiftLoyaltyBelow` ＝ 40 未満で最も低い城主または職位持ちに贈る。珍品は国庫に `AiGiftLuxuryKeep` ＝ 2 以上あるものだけ |
| 読み手：交渉 | 5 つ目の条件「品を 1 つ求める」：王が贈れる品のうち、相手の大好きか欲求を埋めるものは 15 点、好きなものは 10 点を補う。応じた場合は王が贈り物として渡す（規則は「聴令」のカード） |
| 読み手：民心 | 毎年の喜び：自国にあるか身に持つ珍品 1 種ごとに ＋`LuxuryJoyBase` ＝ 1、好きならさらに ＋`LuxuryJoyLike` ＝ 2、大好きならさらに ＋`LuxuryJoyLove` ＝ 4、珍品の項は最大 `LuxuryJoyMax` ＝ 10（施設と合わせて事由「城の施設と珍品」。規則は「都市」のカード） |
| 読み手：外交の値付け | 珍品の価値 ×（1 ＋ 値付けする国の王の好み ÷ 100 × `DealTasteSpan` ＝ 0.5）、0.5 ～ 1.5 倍（規則は「外交」のカード） |
| 読み手：交易の値付け | 理性の葉・装備は自国に使える人がいれば（`IsNeededInCiv`）× 1.5（規則は「外交」のカード） |

## 状態とセーブ

この系統自身の状態はない。

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 好み・嫌悪 | 関係ネットワーク（人 → 興味の `Fondness` / `Aversion`、Self 類の組 Taste） | 関係ネットワークと一緒に保存 |
| 欲求 | 保存しない（読むたびに計算） | — |
| `IsNeededInCiv` のキャッシュ | `FNeedCacheScope` の一時マップ | 入らない |

## 文字表

| ファイル（`zh-Hans` / `ja` 共通） | キー | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EGiftResult.*`（`Ok` ～ `Nothing`、`Default`） | 贈り物の判定結果（`GetGiftResultName`） |
| `Enums.csv` | `Enum.ECommandVerb.Gift` | 指令名「贈り物」（指令系統が引く） |
| `UI_Person.csv` | `UI.Person.Want`、`UI.Person.WantLeaves`、`UI.Person.WantGaze`、`UI.Person.Likes`、`UI.Person.Hates` | 人物パネルの「望むもの」・好き・嫌い（画面側のキー） |

珍品の名前は興味一覧・資源表の文字（この系統のキーではない）。

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の「人物パネル（人物面板）」行 | 人心ページの「心境と求めるもの」：目標・望むもの・好き・嫌い。昇格に足りない理性の葉もここの欲求を読む（`XWC3Person.cpp` が `XWTastes::GetNeeds` を呼ぶ） |

UI カード「人物面板」の `reads:` にはこの系統（`BASE.Tastes`）が入っていない。原本カードの「呈现需求」節にある「贈り物」行（王が贈れる品と好意の見込みの一覧）は、現在の画面コードに `GetGiftOptions` の呼び出しが見当たらない（呼んでいるのは聴令の交渉 `Obedience.cpp` と規則 AI の王 `RulesKing.cpp`）。
