# 信仰（信仰）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.Faith` |
| 系統 | 神々（`GODS`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/GODS/信仰.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `LAND.Government`、`BASE.Network`、`BASE.Effects`、`BASE.Bonds` |
| 下流（これを呼ぶ・読む） | `LAND.Governor`、`YOG.Gaze`、`DRIVE.RuleAI`、`LAND.Wonders` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Missionary` | `Source/XWCore/Public/World/Missionary.h`<br>`Source/XWCore/Private/World/Missionary.cpp` |
| `XWCore: World/FaithParams` | `Source/XWCore/Public/World/FaithParams.h` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Faith`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Chronicle` | 書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み |
<!-- AUTO:END -->

## 概要

人が神を信じるようになる道筋を扱う系統。信仰が広がる道は三つだけ：親から子へ、身近な人から人へ（人伝て）、布教。

信仰は盤上の戦場でもある。人が主に信じる神が、その人の死後に理性が流れる先を決める（ヨグを信じる人や無信仰の人の理性は樹に戻る）。

この系統は信仰度を足すだけで、改宗するかどうかは立場（`XWStances`）が決める。ある神への信仰度が信仰線に達し、かつ最も高ければ改宗する。

プレイヤーは勅令で人を布教に送り、他国の神の信者を自国の神へ引き寄せる。逆に、身近な人の信仰に染まって他国の神へ流れる自国民もいる。

教会・教派・国教・教義・教義の建物は削除済みで、主神とは文明が建国時に信じた神のことである。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FFaithParams` | `World/FaithParams.h` | `Params.csv` の Faith 段（抵抗・説法・布教年数・人伝て・布教のやり方・神託の達成と報いによる信仰と恐れ・献上の恐れ） |
| `EPreachResult` | `World/Missionary.h` | 布教を始められない理由：`Ok` / `NoPerson` / `NotOnMap` / `Incapacitated` / `NotEligible` / `NotUnlocked` / `NoCity` / `NotAdjacent` / `AlreadyActed` |
| `FPreachPreview` | 同上 | 確認カード用の見込み：説法、城内の非信者数、今回改宗する人数、あと一人改宗させるのに足りない説法（`NextGap`） |

### 関数群（`XWMissionary`）

| 関数 | 役割 |
| --- | --- |
| `GetFaithResist` | その人のその神に対する抵抗（足される信仰度の割る数） |
| `GetPreach` | その人の説法（有効知力 × 倍率 × 効果骨格の「布教」%） |
| `CanStart`、`Start` | 布教を始められるかの判定と開始（目標の城を記録、その年の行動を使い切る、世界イベント `PreachStarted`） |
| `Interrupt` | 中断（進み具合を 0 に戻す）。理由コード：`Attacked` / `SelfStopped` / `Moved` / `CityLost` / `Gone` / `LeftArea` / `EnteredBattle` |
| `TickPreaching` | 毎ターン（戦闘の後）：布教中の人の中断判定、進み具合 +1、満ちたら `Resolve` |
| `Resolve`、`Preview` | 一回の判定（城内の非信者に信仰度を足す）と、その見込み計算（世界を変えない、同じ選び方） |
| `GetMissionTurns` | 布教にかかるターン数（`MissionYears` を年あたりのターン数で換算、切り上げ、最低 1） |
| `TickKinFaith` | 人伝て（毎年の年頭、立場の年次決算の前） |
| `GetMajorityGod` | 城の多数派の信仰（`XWStances::GetCityMajorityGod` へそのまま委譲） |

### 処理の流れ

| 時機 | 処理 |
| --- | --- |
| 毎ターン（神の注視の後） | `XWMissionary::TickPreaching` |
| 毎年の年頭 | `XWMissionary::TickKinFaith` → 立場の年次決算 |
| 布教の任務 | 任務の計画網で、担当者がやり方（`Open` / `Friends` / `Alms`）を一つ選ぶ（`FErrand::PlanMethod`） |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 信仰の来る道 | 人伝てと布教の二つで改宗が起きる。神託の達成・報い・献上の目撃は信仰度と恐れを少し足すだけ。城と城の間の受動的な伝播はなく、無信仰の人がひとりでに帰依することもない |
| 足すだけ | 布教も人伝ても `XWStances::AddFaith` で信仰度を足すだけ。ある神への信仰度が信仰線 `Stances.FaithLine`（40）に達し、かつ最も高ければ立場が改宗させる。改宗しにくさは今の主神への信仰度のリードで決まる |
| 布教できる人 | 文明に属し、主に信じる神があり、序列が信徒以上で、地図上に立っている人。文明が能力「布教」（`Missionary`、星 `Star.Preaching` で解放）を持っていること。満たさなければ `NotEligible` / `NotUnlocked` |
| 布教の開始 | 城の周囲 1 タイルに立って命じる。自国の城も対象（自国の主神を信じない人が説かれる）。信仰は消費しない。開始した年は行動を使い切る |
| 布教の期間 | `Faith.MissionYears`（1.5 年）。1 ターン 1 年（`Aging.TurnsPerYear` 1）なので 2 ターン目に判定 |
| 中断 | 移動・攻撃・戦闘に入る・城の周囲を離れる・瀕死・城がなくなる → 進み具合は 0 に戻る |
| 判定 | 城内のその神を信じていない人（無信仰も含む、主人公は除く）一人ずつに、その神への信仰度 + 説法 ÷ 抵抗。一回ではたいてい改宗させられず、何度も通う必要がある |
| 説法 | 有効知力（装備・受動術式込み）× `Faith.PreachMultiplier`（1）×（1 + 効果骨格「布教」`PreachPct` ÷ 100） |
| 布教のやり方 | 公開説教：説法 +`PreachOpenPct`（30）%、他の神を信じる説かれた人の布教者への嫌悪 +`PreachOpenDislike`（3）。知人を説く：布教者への好意か信頼が `PreachFriendsLine`（20）以上の人だけを説き、説法 +`PreachFriendsPct`（60）%。施し（一回 30 金貨）：説法 +`PreachAlmsPct`（20）%、城の士気が不安以下ならさらに +`PreachAlmsPoorPct`（50）% |
| 抵抗 | 城主なら × `Faith.GovernorResist`（2）、さらに個人の士気による心の守り（`MoraleTiers.csv` の `Resist`：太平 1.25・平穏 1・不安 0.9・騒乱 0.6・狂乱 0.5）を掛ける。その神が自国の主神でなければ ×（1 + 効果骨格「異神への抵抗」`FaithResistPct` ÷ 100） |
| 人伝て | 毎年、各人の各神への信仰度 + Σ（同じ城の、自分が気にかけている人のうちその神を主に信じる人について：気にかける度合い ÷ 100 × `Faith.KinFaithPerYear`（12））。恋人・最愛・配偶者は × `Faith.KinLoverMultiplier`（2）。自分の主神以外の神を推されるときは ×（1 − 自分の主神への信仰度 ÷ `Faith.OwnFaithShield`（200））。全員分を先に計算してから一度に足す |
| 神託 | 神託の札が達成された瞬間、ヨグの国の各都市でヨグを主に信じる人のヨグへの信仰度 +`Faith.OracleDoneFaith`（3）、畏れ（`Dread`）+`Faith.OracleDoneDread`（5）。報いが落ちたときは同じ人々のヨグへの恐れ +`Faith.BacklashDread`（10）。未達成の罰では足さない（`Oracles.cpp` の `YogBelieversTowardYog`） |
| 献上を目撃した恐れ | 自国の人が献上された城では、同じ城の人の受け取った神への恐れ（`Dread`）+`Faith.OfferDread`（5）。神への畏れは関係ネットワーク（人 → 神）にある |
| 誰が起こしたか | 布教で足された信仰度には「起こした人＝布教者」が記録され、神の注視が読む（クトゥルフの好む変化「信仰の広まり」） |
| 布教開始のイベント | 世界イベント `PreachStarted` を出し、外交がそれを聞いて「布教しない約束」を確かめる |
| 多数派の信仰 | 各神の点数 = 城内でその神を主に信じる人のその神への信仰度の合計。最高の神が多数派、同点ならなし。信仰レンズと外交の信仰摩擦が読む |
| ルール AI の布教 | 派遣元の城から「布教の最大距離」（`AIRules.csv` の `PreachMaxDistance` 15）タイル以内を近い順に選ぶ。自国の城でも自国の主神を信じない人がいれば対象。他国の城は見たことがあり、交戦中でなく、布教しない約束をしていないもの。一回の判定で誰も改宗しなければ次の城に移る |

未実装（需要のみ）：布教先の距離を空間骨格で高低差込みに測ること。

## 状態とセーブ

この系統は自分のセーブセクションを持たない。

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 人の神への信仰度・恐れ | 関係ネットワーク（人 → 神の `Faith`、`Dread`） | 関係ネットワークのセクション |
| 主に信じる神 | `FPerson::MainGod`（立場が管理） | 人の項目に含まれる |
| 布教の目標の城・進み具合 | `FPerson::PreachCity`、`FPerson::PreachTurns` | 人の項目に含まれる |
| 布教のやり方 | 任務の `FErrand::PlanMethod` | 任務のセクション |

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EPreachResult.*`、`Enum.EChronicleKind.Preached`、`Enum.ECommandVerb.Preach` / `StopPreach`、`Enum.EPersonJobKind.Preach` | 結果・年代記の種類・命令名 |
| `Chronicle.csv` | `ChronicleText.Preached`（`.0`、`.Neg1` を含む） | 年代記「布教」（改宗人数、誰も改宗せず、中断） |
| `Core.csv` | `Event.Preached`、`Rule.Why.Preach*`、`Rule.Delegate.Preach*` / `NoMissionary`、`Rule.JobEnd.PreachChecked`、`Command.NotPreaching`、`Deal.NoPreach` | 出来事、ルール AI の理由、命令エラー、取引項目 |
| `Data.csv` | `Edicts.Preach.*`、`ErrandKinds.Preach.Name`、`ErrandPlans.Preach.{Open,Friends,Alms}.Name`、`ModifierEffects.PreachPct.Name` / `FaithResistPct.Name`、`ProgressTree.Star.Preaching.*`、`RelationReason.Preached`、`PlayerEvents.Preached.*` | 勅令・任務・やり方・効果名・星・関係の理由 |
| `Game.csv` | `Lens.MajorityFaith`、`Lens.NoMajorityFaith` | 信仰レンズの多数派表示 |

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の「勅令書（谕令单）」の行 | 勅令「布教」とやり方の選択、確認カードの見込み（`Preview`） |
| `DocsJA/ui.md` の「任務（差事）」の行 | 布教の任務の進み具合 |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | 命令 `Preach` / `StopPreach` |
| `DocsJA/ui.md` の「レンズ切り替え（透镜）」の行 | 信仰レンズ（多数派の信仰） |
| `DocsJA/ui.md` の「年代記（编年史）」の行 | 年代記「布教」 |
