# 星位図（星位图）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Progress` |
| 系統 | 成長（`GROWTH`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GROWTH/星位图.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `LAND.Government` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Progress/ProgressTree` | `Source/XWCore/Public/Progress/ProgressTree.h`<br>`Source/XWCore/Private/Progress/ProgressTree.cpp` |
| `XWCore: Progress/ProgressTypes` | `Source/XWCore/Public/Progress/ProgressTypes.h`<br>`Source/XWCore/Private/Progress/ProgressTypes.cpp` |
| `XWCore: Progress/ProgressContent` | `Source/XWCore/Private/Progress/ProgressContent.cpp` |
| `XWCore: Progress/CivilizationProgress` | `Source/XWCore/Public/Progress/CivilizationProgress.h`<br>`Source/XWCore/Private/Progress/CivilizationProgress.cpp` |
| `XWCore: Progress/UnlockTexts` | `Source/XWCore/Public/Progress/UnlockTexts.h`<br>`Source/XWCore/Private/Progress/UnlockTexts.cpp` |

### データ表（`Content/XW/Data/`）

- `ProgressTree.json`
- `UnlockTexts.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 書き |
| `BASE.Chronicle` | 読み |
<!-- AUTO:END -->

## 概要

星位図は、科学と文化の二本の幹と、幹から伸びる「葉の枝」「果実の枝」からなる研究の図で、ゲーム中のあらゆる解放の出どころである。
各文明は二本の幹でそれぞれ一つずつ星を研究し、毎年の科学・文化の産出を注いで点灯させる。点灯すると建物・改良・国策・機構・装備・構築神跡・術式研究の等級などが解放され、一部の星は効果骨格に効果を渡す。
果実の枝をそろえると果実が実り、序列の次の階位（信徒 ～ 準神）への昇格が開く。星は「何が解放されるか」を名前で示し、味わいは説明文に書く。

## 構成要素

### データ構造

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `EProgressTree` | 列挙 | `Technology`（科学の幹、燃料は科学）・`Civic`（文化の幹、燃料は文化） |
| `EProgressNodeKind` | 列挙 | `Trunk` 幹・`Fruit` 果実の枝・`Leaf` 葉の枝 |
| `EUnlockType` | 列挙 | `Building`・`Improvement`・`Unit`・`Regime`・`SequenceRank`・`Other`・`Project`・`Wonder`・`Equipment`・`Tag`・`SkillGrade`・`Edict`・`Policy`・`Institution` |
| `FProgressUnlock` | 構造体 | 解放物一つ：`Type` + `Id` |
| `FProgressNode` | 構造体 | 星一つ：`Id`・`DisplayName`・`Description`・`Tree`・`Prerequisites`（AND）・`Cost`・`Kind`・`Era`・`Fruit`・`Unlocks`・`Effects`（`FModifierEntry`）・`EffectsText` |
| `FProgressFruit` | 構造体 | 果実一つ：`Rank`（序列 Id）・`Requires`（先に実るべき果実）・`Branches`（果実の枝の星） |
| `FProgressTreeSet` | クラス | 星表・果実表と逆引き。`Nodes`・`Fruits`・`IdToIndex`・`UnlockToNode`（解放物 → 星、派生データ） |
| `FCivilizationProgress` | 構造体 | 文明ごとの進み：`Researched`・`CurrentResearch[]`・`Invested` |
| `EResearchResult` | 列挙 | `Ok`・`UnknownNode`・`AlreadyResearched`・`MissingPrerequisite` |
| `FUnlockLine` | 構造体 | 点灯後に解放される一項の `Name` と `Text` |

### 関数群

| 場所 | 関数 | 役割 |
| --- | --- | --- |
| `FProgressTreeSet` | `Reset`・`AddNode`・`RebuildIndex`・`FindNode`・`GetNodesOf`・`GetNodeCount`・`GetAllNodes`・`FindUnlockingNode`・`Validate`・`AddFruit`・`FindFruit`・`GetFruits` | 星表の構築と検索。`FindUnlockingNode` は O(1) の逆引き |
| `XWProgress`（`ProgressContent.cpp`） | `GetPlaceholderTrees`・`GetRootNodeId` | 星表の取得（関数名は旧来のまま）と開局で点灯する星 |
| 同上 | `AddUnlockTargetCheck`・`AddUnlockTagSource`・`IsUnlockTag`・`UsesUnlockTags`・`GetContentTags`・`GetTaggedContent`・`AddReplacedLookup`・`GetReplaced` | 各内容系統からの登録口（解放タグ、存在判定、神の特色の置き換え） |
| `XWProgress`（`CivilizationProgress.cpp`） | `CanResearch`・`SetResearch`・`InvestFuel`・`IsUnlocked`・`PickNextResearch`・`IsFruitRipe` | 研究の開始・投入・解放判定・自動選択・果実の判定 |
| `XWProgress`（`UnlockTexts.cpp`） | `DescribeUnlocks`・`DescribeUnlocksLine` | 星の点灯後に解放されるものの名前と説明。建物・改良・構築神跡・項目・装備・国策・術式等級は各表から、自前の説明がないものは `UnlockTexts.csv`、`Tag` 型はそのタグを持つ内容に展開、最後に星の効果 |
| 登録器 | `FXWUnlockTagRegistrar`・`FXWReplacedRegistrar`・`FXWUnlockTargetRegistrar` | 内容側が `.cpp` で登録。星位図は内容系統を呼び返さない |

### 処理の流れ

| 段階 | 場所 | 内容 |
| --- | --- | --- |
| 読表 | `ProgressContent.cpp` の `LoadTrees`（`FXWDataTableRegistrar` 名 `ProgressTree`） | `ProgressTree.json` の `nodes`・`fruits` を読む。名前・説明は文字表。参照の検査は `XWData::RegisterCheck`（`ProgressTree references` など） |
| 開局 | `FXWCivilizationInitRegistrar`（`LightRootOnCivilizationAdded`） | 文明が実体表に加わると `Star.Inst.Chamberlain` を点灯済みにする |
| 毎年 | `FXWWorld::TickResearch` | 幹ごとに、王が選ばない国で研究が空なら `PickNextResearch` → `SetResearch`。その幹の燃料（年の科学・文化産出）を `InvestFuel` で注ぎ、完了したら世界事件 `ResearchDone` を出し `LastResearchReport` に記録 |
| 王の選択 | `AIDecisions.cpp` の `King.Research` | 規則 AI が星に点数を付けて選ぶ |
| 解放の問い合わせ | 各系統 → `XWProgress::IsUnlocked` | 建物・改良は解放タグ、その他は Id で解放する星を引く |
| 星の効果 | `ProvideStarEffects`（`FXWModifierProviderRegistrar`） | 点灯した星の `Effects` を来源種類 `Star` として効果骨格へ |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 二本の幹 | 科学 `Technology`（科学で研究）と文化 `Civic`（文化で研究）。科学の幹は 17 星（科学 1 ～ 12：遠古 3・古典 4・蒸気 5、禁忌の学 5）、文化の幹は 15 星（文化 1 ～ 12 は 12 階の機構、内殿執事院に始まる、神々 3）。全 76 星：幹 32・果実の枝 15・葉の枝 29。星は種類 `kind`、時代 `era`（`Ancient`・`Classical`・`Steam`・`Forbidden`・`Gods`、画面と読表検査だけに使う）、費用、前提（AND）、解放、効果を持ち、Id は `Star.<英名>`。神性は研究を進めない |
| 果実 | 果実表 `fruits`：信徒（葉探しの術・布教）→ 司祭（3 枝）→ 主教（4 枝）→ 天使（6 枝）→ 準神（神鋳の法・喚葉の儀・諸国守天の盟約）。その果実の枝がすべて点灯し、前の果実も実っていれば実る（`XWProgress::IsFruitRipe`）。`IsUnlocked(SequenceRank, 階)` もこれを問う。昇格での読み方は序列と昇格のカード |
| 費用 | 星ごとの `cost`（仮の値）。各果実までに必要な星の合計は 42・966・8288・32508・87878（一つ前の果実からの増分は 42・924・7322・24220・55370）。全 76 星の合計は 156226。開局の星は 0 |
| 研究のしかた | 幹ごとに同時に一星。前提がすべて点灯した星から自由に選べ、途中で替えても投入済みの量は星ごとに残る（`SetResearch`）。毎年その幹の産出を注ぎ、完了すると世界事件 `ResearchDone`。完了時に余った燃料は消費しない |
| 誰が選ぶか | 王がいて規則 AI が有効な国（プレイヤーが操作する国を除く）は王が選ぶ（規則 AI `King.Research`：解放物の点数 ÷ 費用で二重効用の抽選。果実の枝には「序列一階の解放」の重みが別に付く。次の果実への道、機構、国策にも点数がある）。それ以外の国（王がいない、規則 AI が無効、臨世で王に渡す前のヨグの国）は、研究が空なら星表の順で最初に研究できる星を取る（`XWProgress::PickNextResearch`）ので、研究が止まることはない。プレイヤー国の自動処理（`XWAutopilot::RunChores`）は、幹が `AI.ResearchIdleYears`（1）年空いたままなら王の志向で一つ補う |
| 開局で点灯 | 文化 1「内殿執事院」`Star.Inst.Chamberlain`（費用 0）は文明が実体表に加わった時点で点灯する。開局から使えるものはこの星に付ける：玉座の間・祖先の碑（`Unlock.First`）、都市の追加建設（`FoundMoreCities`） |
| 星の説明 | 名前は何を解放するかを直接言い、味わいは説明に書く。文字表 `ProgressTree.<星 Id>.Desc` → `FProgressNode::Description`（未記入なら空）。星位図のノードに一行出る（76 条） |
| 解放はすべて星から | どの星も解放しないものは常にロック。建物・改良は解放タグで：内容表の Tags に `Unlock.<名>` を書き、星は `Tag` 型でそのタグを解放する（具体的な建物を名指ししない、`C0-12`）。それ以外は Id で：序列の階（果実）、規則・能力 `Other`、区域項目 `Project`、構築神跡 `Wonder`（主神がその途径である文明だけ建てられる）、装備図面 `Equipment`、術式研究の等級 `SkillGrade`（D 書記術・C ルーン学・B 賢者の塔・A 印刷術・S 禁断の秘典）、国策 `Policy`、機構 `Institution`。星に勅令は付けない（勅令は機構に従う）。現在の解放の内訳：`Tag` 35・`Policy` 27・`Other` 17・`Wonder` 14・`Institution` 12・`Equipment` 11・`SkillGrade` 5・`Project` 4 |
| 星の効果 | 星表の `effects`（各表の `Effects` 列と同じ書式、`C0-14`）。自国で点灯した星は提供元「星」（来源種類 `Star`）として効果骨格に渡す。現在の 10 星：築城術 城壁減傷 20。黒鉄鍛冶 鉱山の生産 +4。要塞建築学 鉱山の生産 +4・城壁減傷 25。火薬学 城壁減傷 35。騎乗術 道路 1 マス −0.25・道のある渡河 −2。集約農法 農場の食料 +4・牧場の生産 +4・伐採 +10・農園の金貨 +4。星辰の羅針盤 漁場の食料 +4。新聞 安寧 +2。輪作農法 農場・牧場の食料 各 +4。深層採掘 石炭・硝石のマスの生産 各 +4（効果骨格の条件 `Resource:<資源>`） |
| 登攀 | 登攀術が能力 `Cliffclimb` を与える（移動系統） |
| コードは能力だけを問う | 系統は星の名前を知らない。正式な宣戦・国境開放・国境封鎖は `BorderControl`（領土画定が与える）、都市の追加建設は `FoundMoreCities`（内殿執事院）、布教は `Missionary`（信徒の果実の枝「布教」）を問う |
| 神の特色 | 特色の建物・改良は、置き換えられる通常版と一緒に解放される（`FXWReplacedRegistrar`） |
| 読表検査 | 種類・時代が既定の値か。果実の枝が書く果実が果実表にあるか、果実の枝が星か、必要な果実が前に並ぶか。前提の欠落・循環・同じものを二つの星が解放していればエラー。星が建物・改良を直接名指ししてもエラー（タグを使う）。解放タグは `Unlock.` で始まり、少なくとも一行の内容が持つこと。内容表に書かれた解放タグはどれかの星が解放すること。その他の型は各系統が `FXWUnlockTargetRegistrar` で登録した判定に従う。`pending`（どのステップ待ちか）付きは飛ばす |
| 登録 | 内容側が「この Id が持つタグ」「全 Id」を `FXWUnlockTagRegistrar` で登録し、星位図はそれを呼び返さない |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 星表・果実表 | `FProgressTreeSet`（`XWProgress::GetPlaceholderTrees()`、`ProgressTree.json` から） | 入らない |
| 逆引き | `FProgressTreeSet::IdToIndex`・`UnlockToNode` | 入らない（星表から作り直す派生データ） |
| 点灯済みの星 | `FCivilizationProgress::Researched`（`TSet<FName>`） | 入る（`XWArchive::SerializeSorted`） |
| 各幹の研究中の星 | `FCivilizationProgress::CurrentResearch[EProgressTree::Num]` | 入る |
| 星ごとの投入量 | `FCivilizationProgress::Invested`（`TMap<FName, float>`） | 入る（`SerializeSorted`） |
| 置き場所 | `FCivilization::Progress` | `FCivilization` の `operator<<` 内の `Ar << Civ.Progress` |
| 今年完了した星 | `FXWWorld::LastResearchReport` | 入らない（その年の報告用） |

## 文字表

`Content/XW/Text/zh-Hans/` と `Content/XW/Text/ja/` の両方に同じキーがある。

| ファイル | キー | 内容 |
| --- | --- | --- |
| `Data.csv` | `ProgressTree.<星 Id>.Name`・`ProgressTree.<星 Id>.Desc` | 星の名前と説明（各 76 条） |
| `Data.csv` | `UnlockTexts.<Id>.Name`・`UnlockTexts.<Id>.Text` | 自前の説明がない解放項目（規則・能力など、`UnlockTexts.csv` の 17 行）の名前と一文 |
| `Enums.csv` | `Enum.EProgressTree.*`・`Enum.EUnlockType.*` | 幹と解放の種類の名前 |
| `Panels.csv` | `StarChart.*` | `DescribeUnlocks` が使う説明の型（`StarChart.UnlockBuilding`・`StarChart.UnlockSkillGrade`・`StarChart.EffectsName`・`StarChart.NoUnlocks` など） |
| `UI_StarChart.csv` | `UI.Stars.*` | C3 の星位図画面の文字 |

## 画面

| 画面 | 参照 | 星位図との関わり |
| --- | --- | --- |
| 星位図 | `DocsJA/ui.md` の「星位図（星位图）」行（コード `Source/XW/Private/UI/C3/XWC3Stars`） | 読み取り専用パネル。左に二次元の星図（二本の幹を下から上へ、時代ごとの帯、中央に果実の列）、右に選んだ星（研究の進み・点灯後・前提と後続）または果実（必要な枝・昇格にあと何が要るか・自国の各階の人数）。臨世の中だけ研究できる星に「研究に設定」（`SetResearch`） |
| 臨世の外殻 | `DocsJA/ui.md` の「臨世の外殻（临世外壳）」行 | ヘッダ右の星アイコン。研究していない幹があれば赤い点、左クリックで星位図 |
| ヘッダ・人物パネル | `DocsJA/ui.md` の「ヘッダ・警報行（顶栏）」行、「人物パネル（人物面板）」行 | ナビ「星位図」、人物パネルの「星位図 ›」から開く |
| 研究完了の知らせ | `Source/XW/Private/Game/XWDemoPlayerController.cpp` | `DescribeUnlocksLine` で解放物の一行を出す |
