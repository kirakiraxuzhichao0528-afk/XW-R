# 序列と昇格（序列与晋升）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `AGENT.Sequence` |
| 系統 | 成長（`GROWTH`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/GROWTH/序列与晋升.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Sequence` | `Source/XWCore/Public/World/Sequence.h`<br>`Source/XWCore/Private/World/Sequence.cpp` |
| `XWCore: World/SequenceParams` | `Source/XWCore/Public/World/SequenceParams.h` |
| `XWCore: World/SequencePromotion` | `Source/XWCore/Public/World/SequencePromotion.h`<br>`Source/XWCore/Private/World/SequencePromotion.cpp` |
| `XWCore: Entity/SequenceTable` | `Source/XWCore/Public/Entity/SequenceTable.h`<br>`Source/XWCore/Private/Entity/SequenceTable.cpp` |
| `XWCore: World/Mutations` | `Source/XWCore/Public/World/Mutations.h`<br>`Source/XWCore/Private/World/Mutations.cpp` |
| `XWCore: World/Era` | `Source/XWCore/Public/World/Era.h`<br>`Source/XWCore/Private/World/Era.cpp` |

### データ表（`Content/XW/Data/`）

- `SequencePromotion.csv`
- `Params.csv#Promotion`
- `Sequences.csv`
- `Mutations.csv`
- `Params.csv#Era`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
<!-- AUTO:END -->

## 概要

人の位階「序列」（凡人 · 信徒 · 司祭 · 主教 · 天使 · 準神 · 神）と、そこを上る昇格を扱う系統。旧「途径」カードと旧「時代」カードもここに統合されている。
各段の昇格はそれぞれ一つの仕組みを試す：信徒は信仰、司祭は奉仕、主教は神の注視、天使は構築神跡、準神は神に選ばれて特質を宿す容納儀式。どの段でも理性の葉を食べ、神性と理性容量の二つの関門を通る（容納儀式は二関門を見ない）。準神が持つ力は究極権能（大技）である。
人の神性上限は毎年少しずつ凝集して伸び、その費用は城の神性庫から出る。
世界の時代（太古 · 古典 · 蒸気 · 神々）は昇格の累計で進み、後戻りしない。
プレイヤーにとっては、限られた枠と葉を誰に回して準神を育てるか、そして準神が増えるほどヨグの理性との釣り合いが難しくなることが、この系統の核心である。

## 構成要素

### データ構造

| 名前 | 中身 | ファイル |
| --- | --- | --- |
| `ESequenceRank` | `Mortal` · `Believer` · `Priest` · `Bishop` · `Angel` · `QuasiGod` · `God` | `Entity/SequenceTable.h` |
| `ESequencePromoteNeed` | 昇格で試すもの：`None` · `Faith` · `Serve` · `Gazed` · `Wonder` | 同上 |
| `FPersonMovementParams` | 飛行・年ごとの移動力の基礎値（序列表に付随） | 同上 |
| `EBreakthroughResult` | 昇格の可否と結果（`NotEnoughDivinity`、`NotEnoughReason`、`QuotaFull`、`NoFaith`、`NotServed`、`NotGazed`、`GazerNotBelieved`、`GodSkillTaken`、`NoWonder`、`RiteNotOpen`、`NotChosen`、`PromotionFailed` など） | `World/Sequence.h` |
| `FSequenceParams` | `PromotionDivinityCostRatio`（0.5、コード既定値） | `World/SequenceParams.h` |
| `FPromotionParams` | `Params.csv` の Promotion 段：`TierCoverage`、`TierStoredReason`、`TierHeadBonus`、`TierOtherBonus`、`OvertierFailPerPiece`、`OvertierBonusPerPiece`、`OvertierMaxPieces` | 同上 |
| `XWSequence::FPromotionGate` | 人物パネルの昇格欄の 1 項目：`Id`（`Fruit` · `Faith` · `Serve` · `Gazed` · `Wonder` · `Divinity` · `Reason` · `Quota`）、`bMet`、`Missing`、`Years`、`God` | `World/Sequence.h` |
| `FSequencePromotionDef` | 昇格で食べる葉 1 行：`From`、`Tier`、件数、`bAnyAttribute` | `World/SequencePromotion.h` |
| `FMutationDef` | 天使の異化 1 行：`Pathway`、`Name`、一級の四維 `Effects`、詞条 `Affix2` / `Affix3` | `World/Mutations.h` |
| `EEra` | `Ancient` · `Classical` · `Steam` · `Gods` | `World/Era.h` |
| `FEraParams` | `EntryCount`、`GodsQuasiCount` | 同上 |
| `FWorldEra` | 世界の時代：`Current`、`EnteredTurn[]`、`EnteredBy[]`、`EnteredByName[]`、`Reached[]` | 同上 |
| `XWEra::FEraArrival` | 時代告示の中身：時代、進入した年、要る段 `Rank`、時代をもたらした人 `Heralds`、次の段 `NextRank` | 同上 |

### 関数群

| 名前空間・単位 | 主な関数 | 役割 |
| --- | --- | --- |
| 序列表（`Entity/SequenceTable`） | `GetDivinityThreshold`、`GetCondenseCeiling`、`GetSequenceUpkeep`、`GetSequenceGarrisonWeight`、`GetSequenceLifespan`、`GetSequenceQuota`、`IsSequenceQuotaLimited`、`CanSequenceFly`、`GetSequencePromoteNeed`、`GetSequencePromoteServeTurns`、`GetSequenceConstructSlots`、`GetSequenceOpensEra`、`GetSequenceRankName` / `GetSequenceRankId` | 段ごとの数値の唯一の読み口（`C1-13`） |
| `XWSequence`：枠と途径 | `GetPathwayOf`、`CountRankOnPathway`、`HasQuotaOnPathway`、`GetPathwayPrimaryAttributes`、`FitsPathway`、`FitsPromotion` | 人の途径、途径ごとの枠、葉が途径に合うか |
| `XWSequence`：凝集と奉仕 | `GetCondenseRate`、`TickCondense`、`GetServedTurns`、`TickServe` | 神性上限の伸び、奉仕年数の積み上げ |
| `XWSequence`：昇格 | `CanPromote`、`CountPromotionOvertier`、`GetPromotionChance`、`GetPromotionBonus`、`Promote`、`GetPromotionGates` | 昇格の判定と実行、画面用の読み口 |
| `XWSequence`：神賜と神跡 | `PickGodSkillFor`、`GetGodSkillHolder`、`GetWonderAngel`、`FreeWonderIn`、`FreeWonderOfCiv` | 神賜の選択、天使と神跡の結び付き |
| `XWSequence`：準神 | `TickGodPick`、`GetChosenOf`、`CanContain`、`TryContain` | 神挑み・容納儀式 |
| `XWSequencePromotion` | `GetAll`、`FindFor` | `SequencePromotion.csv` の参照 |
| `XWMutation` | `GetAll`、`Find`、`Describe` | `Mutations.csv` の参照、異化の説明文 |
| `XWEra` | `GetEra`、`GetEntryRank`、`Enter`、`GetArrival`、`CountLiveQuasiGods`、`TickGods`、`GetNextProgress`（ほか `GetEraId` / `GetEraName`） | 時代の進入と告示の内容 |

### 処理の流れ

| いつ | 内容 |
| --- | --- |
| 毎年 | `TickCondense`（神性上限の凝集）、`TickServe`（奉仕の年数）、`TickGodPick`（神注視の後：旧支配者が天使を選び、すぐ `TryContain`）、`XWEra::TickGods`（主角の封印解除 `TickUnseal` の後：同時に生きる準神を数える） |
| 昇格のとき | `CanPromote` → `Promote`：葉を食べ（理性を理性容量へ）、神性を差し引き、段を上げ、四維を足す。年代記に記し、世界事件「昇格」を出す |
| 世界事件「昇格」を受けて | 時代がその人を `Reached` に記録し、`Era.EntryCount` 人そろえば進入（`Enter`）。人間関係・物語も同じ事件を聞く |
| 世界事件 `BeliefChanged` を受けて | 主教以上の主信が改信前の主信（事件の `OtherGod`）から別の神へ変わったら（または信仰を失ったら）司祭へ落とす |

## 主なルール

### 序列表（`Sequences.csv`）

| 段 | 神性の関門 | 凝集の天井 `CondenseCeiling` | 維持費 | 駐屯の重み | 寿命 | 枠（途径ごと、その段以上の合計） | 飛行 | 試すもの `PromoteNeed` | 構築術式枠 | 開く時代 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 凡人 | 0 | 120 | 0.4 | 1 | 60（中央値） | なし | — | — | 0 | — |
| 信徒 | 100 | 360 | 2 | 1.25 | 160 | なし | — | `Faith` | 1 | — |
| 司祭 | 300 | 960 | 6 | 1.5 | 300 | 27 | — | `Serve:10` | 2 | — |
| 主教 | 800 | 1800 | 24 | 2 | 600 | 9 | — | `Gazed` | 2 | 古典 |
| 天使 | 1500 | 2520 | 100 | 2.6 | 2000 | 3 | 飛ぶ | `Wonder` | 2 | 蒸気 |
| 準神 | 2100 | 2520 | 240 | 3 | 老いて死なない | 1 | 飛ぶ | — | 2 | — |
| 神 | 2100 | 9000 | 0 | 3 | 老いて死なない | なし | 飛ぶ | — | 2 | — |

主教の神賜枠は構築術式枠の後ろの 1 枠（3 番目）。装着できる術式の品級に上限はなく、自文明が研究で解いたものなら何でも装着できる。

### 凝集（神性上限の伸び）

| ルール | 内容 |
| --- | --- |
| 二層 | 人の神性上限 `FPerson::DivinityCap` は凝集でゆっくり伸びる。上限以下の現在の神性は徴兵で回復する（戦闘系統）。戦闘の血量上限 = 神性上限 |
| 上限の上限 | その段の凝集の天井と理性容量の小さいほう（`FPerson::GetCondenseLimit`） |
| 毎年の伸び | `GetCondenseRate` = 主信の神がいれば祈り `PrayCondense` 3 + 持ち場（聖堂で働く奉仕 `ServeCondense` 12、「修行」`Cultivate` タグの建物がある区域で働く `CultivateCondense` 24 の高いほう）+ 城の神性の濃さ（その城の神性産出 ÷ 市民数 × `CityAuraCondense` 0.5、一人 `CityAuraCondenseMax` 4 まで）+ 人の効果 `DivinityCondense`。数値は `Params.csv` の DivinityFlow 段 |
| 費用 | 1 伸びるごとにその人の城の庫（首都なら国庫）から `CondenseCost` 1 の神性を払う。足りなければ払える分だけ。自国の城がない人は凝集しない。神国の神である準神は凝集しない（神性がそのまま国庫） |
| 関門との関係 | 昇格の関門は「現在の神性 ≥ 次の段の関門」なので、まず上限を関門まで凝集する必要がある。昇格しても上限は変わらない |
| 神の恩寵 | 神に注視され注視度が恩寵線以上の人は、毎年神から上限 +20（神注視系統） |

### 昇格

| ルール | 内容 |
| --- | --- |
| 開いている段 | 凡人 → 信徒 → 司祭 → 主教 → 天使。準神はこの経路ではなく、神挑みと容納儀式（下記） |
| 実の枝 | 自国が星位図でその段の実の枝を結んでいること（`XWProgress::IsUnlocked`）。未だなら `RiteNotOpen` |
| どこで | 自国のその城の市民であること |
| 二つの関門 | 理性容量 < 関門 = 生涯上がれない（先に報告）。体内の神性 < 関門 = 一時的。昇格時に関門 × `PromotionDivinityCostRatio`（0.5）の神性を差し引く |
| 信徒 | 主信の神がいること（どの神でもよい。`NoFaith`） |
| 司祭 | 祭祀系の建物（`Serve` タグ）で通算 10 年働いたこと（`NotServed`）。奉仕は関係ネットワークの「奉仕」計数（人 → 当時の主信の神、毎年 +1、減らない）で、判定時は神ごとの計数を合算。王は持ち場を占めず、主信の神がいて首都に `Serve` タグの建物があれば毎年 1 年分を積む（総督にはこの扱いはない） |
| 主教 | 現在の主信の神に注視されたこと（`NotGazed`）。別の神に注視されているが主信が違えば `GazerNotBelieved`（先に改信が要る） |
| 天使 | 自国に本途径の構築神跡が建っていて、まだ天使が結び付いていないこと（どの城でもよい。`NoWonder`、`FreeWonderOfCiv`）。昇格時に自国の表順で最初のそのような神跡を `FPerson::BoundWonder` に記録（天使 1 人に神跡 1 つ）。試練はない |
| 食べる葉 | `SequencePromotion.csv`：凡人 → 信徒 並 2（`AnyAttribute`）· 信徒 → 司祭 良品 2 · 司祭 → 主教 無瑕 2 · 主教 → 天使 完璧 2 · 天使（容納儀式）神話 2。求める品級以上なら可。第一属性が本途径の主属性で（`AnyAttribute` の段は不問）、種類はすべて違うこと。葉は本人が持っているものだけ（`XWItems::IsAvailableTo`）。国庫の葉は王が賜るか市場で買う |
| 完璧な昇格 | 求める品級を上回る葉は 1 枚ごとに成功率 − `OvertierFailPerPiece` 0.125、最大 `OvertierMaxPieces` 2 枚。成功すればその回の四維加算すべて × (1 + `OvertierBonusPerPiece` 0.125 × 枚数)。失敗すれば葉は失われ（理性はヨグへ戻る）、神性は差し引かれ、段は上がらない |
| 四維の加算 | 食べた葉 1 枚ごとに、その種類の四維の並びの先頭から `TierCoverage`（並 1 · 良品 2 · 無瑕 3 · 完璧以上 4）項目へ、先頭に `TierHeadBonus`（20 · 20 · 20 · 20 · 24 · 28）、ほかに `TierOtherBonus`（10 · 10 · 10 · 10 · 12 · 14）を成長倍で足す。さらに × (1 + 人の効果 `PromotionBonusPct`)（国策「誰でも登れる階段」+15%）。凝固した理性は全額理性容量へ |
| 天賦 | 理性容量 300 〜 2800、中央値 450。中央値の資質は司祭（300）までは届くが主教（800）には届かない |
| 記録 | 信徒以上への昇格は年代記へ（準神以上は重要度 3）、世界事件「昇格」を出す |
| 優先昇格 | 王が名指しした人（`PromoteFirst`、一国同時に `Edicts.PromoteFirstMax` 3 人）は規則 AI の昇格順で先頭、首都庫の葉も先に回す。昇格すれば名指しは外れる |
| 枯れぬ葉 | 持っていれば凝固した理性が理性容量の関門に加わる。昇格で食べず、件数にも数えない |

### 神賜・改信

| ルール | 内容 |
| --- | --- |
| 主教の神賜 | 主教への昇格時に神賜（術式または領域）を神賜枠に入れる。どの神から授かったかは別に記録せず、降格の判定は改信前の主信で見る |
| 神賜の選択 | 主教になるとき本途径の神賜 9 つから 1 つ。すでに誰かが持っていれば `GodSkillTaken`（一人一条）。AI は `PickGodSkillFor` で空いているものから、その神賜が使う属性（`Scaling`、なければ攻撃 = 力、策略 = 知、内側の指令も数える）で有効四維が最も高いものを選ぶ。選べなければ主教に上げない |
| 主教以上の改信 | 主信は `SetBelief` だけが書き、変われば世界事件 `BeliefChanged`（改信前の主信を `OtherGod` に載せる）。序列 ≥ 主教で主信が別の神に変わった（または信仰を失った）なら司祭へ落ち、神賜を外し（交戦中に展開中の領域は次の再計算で畳まれ、構築枠の構築領域は毎年の枠検査で外れる）、天使の神跡の結び付きと異化もなくなる。年代記「神の眷顧を失う」（`Defrocked`、重要度 2）。神性は差し引かない。主角が開局時に主信なしからヨグを信じるのは改信に数えない。新しい神に注視されればその神の主教へ上がり直せる |
| 枠の数え方 | 枠は途径ごと、途径は本人の主信の神で決まる。主角がまだ準神でないときも、ヨグの途径の準神枠を 1 つ占める（`CountRankOnPathway`） |
| 序列で変わらないもの | 移動力は敏捷だけで決まる。神賜術式と自前の術式は序列で威力を縮めない |

### 天使の異化（`Mutations.csv`）

天使に昇格すると本途径の異化が体に生じる（途径ごとに 1 種、固定）。中身は神話装備 1 件と同じ：一級の四維 主 +9.9 · 副 +7.9（人の効果 `Attr.*`、この単位を効果骨格の提供元として登録）と、二級・三級の詞条を 1 条ずつ（装備と同じ `SkillEffects.json` の `Affix.*`、`FPerson::MutationAffixes`）。

| 途径 | 神 | 異化 | 四維 主 / 副 | 二級詞条 | 三級詞条 |
| --- | --- | --- | --- | --- | --- |
| `Path.Slumber` | クトゥルフ | 第三の瞼 | 知 / 耐 | `TakenControlled` | `PierceIntelligence` |
| `Path.Yellow` | ハスター | 復誦の口 | 力 / 知 | `ActivePursuit` | `HuntWeakened` |
| `Path.Deep` | ダゴン | 鰓と水掻き | 耐 / 力 | `TakenAll` | `VigorGreat` |
| `Path.Wind` | イタクァ | 踵なき足 | 敏 / 力 | `EarlyBasic` | `AttackRange` |
| `Path.Ember` | クトゥグア | 焦げた骨 | 知 / 力 | `BurnDot` | `DotHeal` |
| `Path.Scale` | イグ | 新鱗 | 耐 / 敏 | `TakenActive` | `FirstDodge` |
| `Path.Yog` | ヨグ＝ソトース | 黄金の瞳 | 知 / 力 | `Strategy` | `FirstHitGuard` |

### 準神：神挑みと容納儀式

| ルール | 内容 |
| --- | --- |
| 神挑み | 毎年、各旧支配者（ヨグを除く：門の鍵の準神は主角だけ）が本途径の天使のうち注視度が最も高い者を選び、関係ネットワーク「神に選ばれた」（神 → 人、身分、神ごとに 1 人）に書く。天使がいなければ待つ。途径の準神枠が埋まっていれば選ばない（`TickGodPick`、神注視の後） |
| 容納儀式 | 選ばれた天使はその年に 1 回試す（`CanContain` / `TryContain`）。条件：その国が準神の実の枝（禁 2「神鋳の法」・禁 3「喚葉の儀」・文 13）を結んでいる、途径の枠が空いている、その国にまだ神国の神である準神がいない（一国に準神は一人、アダムは数えない。いれば `QuotaFull`）、本人が神話の葉 2 枚（種類違い、第一属性が本途径）を身の上に持っている。食べて（理性は理性容量へ）準神に上がる（神性の差し引き・年代記・世界事件「昇格」は通常どおり）。神性・理性の二関門は見ない。選ばれた天使のための葉は首都庫で取り置かれ、昇格・鍛造・市場・オークションに使われない |
| 葉の調達 | 首都庫に合う葉があれば規則 AI の王が毎年本人に賜る。なければ国庫で各国の市場から買って賜る |
| 神話の葉の保底 | 選ばれた天使が葉だけで止まっている年ごとに、神 → その国の計数 `MythicWait` +1。`MythicGift.WaitYears`（5）年に達し、その途径のための所が地図上になければ、天使の住む城の `MythicGift.Radius`（3）マス以内の自国領に難度 `MythicGift.Difficulty`（4）の落ち葉の地を置く（`XWExploration::PlaceMythicGift`、探索系統） |
| 準神の称号 | 途径の特質名（文字表 `God.<途径>.Trait`、途径 Id から `Path.` を除いた形。例 `God.Deep.Trait`）を人物詞条として表示（`XWPersonaTags::GetDisplayed` の `Title`、その場で計算） |
| 準神の力 | 準神が持つのは途径ごとの究極権能（大技、`Ultimates.csv`）。規則は外神系統（`DocsJA/systems/GODS/YOG_OuterGods.md`）の「準神の大技」 |

### 途径

| ルール | 内容 |
| --- | --- |
| 途径 | 7 柱の神に 1 本ずつ。ツァトゥグア、グロース、アダムの黒山羊の 3 本は表に残り `NoGod` |
| 人の途径 | `GetPathwayOf` が決める：① 個別に指定された途径（`FPerson::AssignedPathway`、アダムなど）② 本人の主信の神 ③ 本人が誰も信じていなければ文明の主神。改信すれば途径も変わる |
| 主角 | 開局から門の鍵の準神（ヨグの途径で唯一の準神枠）。維持費を払わない |
| 称号 | 信徒から天使までは途径の称号を持たない。準神だけが特質名を称号として表示する |

### 時代

| ルール | 内容 |
| --- | --- |
| 四つの時代 | 太古（開局）· 古典 · 蒸気 · 神々。世界で一つ、文明ごとではない |
| 古典・蒸気への進入 | 世界事件「昇格」を聞き、上がった段が序列表 `OpensEra`（主教 → 古典、天使 → 蒸気）に当たれば、その人を時代の `Reached` に記録（累計、死んでも数える、主角文明の人・主角本人も数える）。次の時代が `Era.EntryCount`（3）人そろえば進入。一度に複数進むこともあり、順に入る |
| 神々の時代 | 累計でなく、同時に生きる準神が `Era.GodsQuasiCount`（3）人そろえば入る（`TickGods`、毎年主角の封印解除の後）。主角は禁制が解けた後、アダムは救出された後から数える（`CountLiveQuasiGods`）。前の時代を飛ばしても入る |
| 後戻りしない | `XWEra::Enter` は進むだけ |
| 進入の記録 | 進入した年と人（ハンドルと名前）を記録。年代記「時代の移り変わり」を世界に 1 条（重要度 3、全世界が知り、告示を出す、時代名を `OtherName` に保存）、世界事件 `EraChanged` を出す |
| 告示 | 物語表の告示 `Notice.EraChanged`。全画面の告示に要る内容は `GetArrival`（時代、進入年、要る段、時代をもたらした `Era.EntryCount` 人、次の段） |
| 次までの人数 | `GetNextProgress`：次の時代、すでに届いた人数（神々は同時に生きる準神）、要る人数（ヘッダのヒントが読む） |
| 時代で変わるもの | 時代は何も縛らない。時代で変わる数は星位図の星に付く（`C1-15`） |
| 開発コマンド | `XW.Era`（各時代の進入年と人）· `XW.Era <Id>`（進入、進むだけ） |

### 規則 AI の昇格順（N10）

王が最も上げたい人から：王本人は王の心気、ほかの人は王から見た（信頼 + 尊敬 + 気にかけ）÷ 3 − 王から見た猜疑・競争・恨みのうち最も強いもの。同点なら理性容量。王自身の心の中の数だけを読む（`C1-05`）。司祭の候補（信徒）は、主教の関門まで理性容量が届く者を先に並べる（`PriestQuotaTight` 27 = 司祭枠、最初から）。主教の候補（司祭）は、枠の残りが `BishopQuotaTight`（9）以下のとき、天使の関門まで届く者を先に並べる。並び順を変えるだけで、届く者がいなければ通常どおり。

## 状態とセーブ

| 置き場 | 項目 | セーブ |
| --- | --- | --- |
| `FPerson` | 序列 `Rank`、理性容量 `ReasonCapacity`、神性上限 `DivinityCap`（セーブ版 148 から）、天使の神跡 `BoundWonder`（127 から）、異化 `Mutation`（130 から）と `MutationAffixes` | 人物の `operator<<` で保存 |
| `FXWWorld::Era`（`FWorldEra`） | `Current`、時代ごとの `EnteredTurn` / `EnteredBy` / `EnteredByName` / `Reached` | `FWorldEra` の `operator<<`（現在の時代を 1 バイトで、続けて時代ごとに 4 項目） |
| 関係ネットワーク | 奉仕の計数 `Served`（人 → 神）、神に選ばれた `Chosen`（神 → 人、Divine 類）、`MythicWait` の計数（神 → 国） | 関係ネットワーク側で保存 |
| データ表 | 段ごとの数は `Sequences.csv`、昇格の葉は `SequencePromotion.csv`、異化は `Mutations.csv` | 保存しない |

途径そのものは神の内容にあり、人の途径は `GetPathwayOf` で導くので、独自の保存項目はない（個別指定の `AssignedPathway` だけは人物と一緒に保存）。

## 文字表

`Content/XW/Text/zh-Hans/` と `Content/XW/Text/ja/` の同名ファイル。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.ESequenceRank.` | 序列名（凡人〜神） |
| `Enums.csv` | `Enum.EBreakthroughResult.` | 昇格の可否と結果 |
| `Enums.csv` | `Enum.EEra.` | 時代名（太古 · 古典 · 蒸気 · 神々） |
| `Enums.csv` | `Enum.EChronicleKind.Promoted` / `Enum.EChronicleKind.EraChanged` / `Enum.EChronicleKind.Defrocked` | 年代記の種類名 |
| `Chronicle.csv` | `ChronicleText.Promoted` / `ChronicleText.EraChanged` / `ChronicleText.Defrocked` | 年代記の本文 |
| `Data.csv` | `Mutations.<途径>.Name` | 異化の名前（7） |
| `Core.csv` | `Mutation.Line`、`Common.ListSep`（と詞条の `Affix.<名>.Text`） | 異化の説明文 |
| `Content.csv` | `God.<途径>.Trait`（例 `God.Deep.Trait`） | 準神の称号（特質名） |
| `UI_Person.csv` | `UI.Person.Promotion` / `UI.Person.PromotionTo` / `UI.Person.PromotionReady` / `UI.Person.PromotionNeed` / `UI.Person.PromotionNone` | 人物パネルの昇格欄（画面側のキー） |
| `UI_Banner.csv` | `UI.Era.` | 時代の横断幕（画面側のキー） |
| `UI.csv` | `UI.Hud.EraNext` | ヘッダの「次の時代まで」（画面側のキー） |

告示 `Notice.EraChanged` の文は文字表ではなく物語ファイル `Content/XW/Text/Story/00-布告.json`（日本語は `Content/XW/Text/ja/Story/00-布告.json`）にある。

## 画面

| 画面 | 何を見せるか |
| --- | --- |
| `DocsJA/ui.md` の「人物パネル（人物面板）」行 | 「昇格」欄：次の段の項目（実の枝、その段で試すもの、神性、理性容量、理性の葉、枠）を 1 行ずつ、満たせばチェック、満たさなければ「必要：〇〇」。判定は読み口 `XWSequence::GetPromotionGates`（`CanPromote` と同じ判定、神性の年数は見込み） |
| `DocsJA/ui.md` の「ヘッダ・警報行（顶栏）」行 | 現在の時代。マウスを載せると次の時代まであと何人か（`GetNextProgress`） |
| `DocsJA/ui.md` の「告示・時代横断幕（布告）」行 | 新しい時代に入ったときの全画面の告示（`Notice.EraChanged` + `GetArrival`） |
| `DocsJA/ui.md` の「星位図（星位图）」行 | 各段の昇格を開く実の枝 |
