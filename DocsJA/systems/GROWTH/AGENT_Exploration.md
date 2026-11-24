# 探索（探索）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `AGENT.Exploration` |
| 系統 | 成長（`GROWTH`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GROWTH/探索.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Story` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Exploration` | `Source/XWCore/Public/World/Exploration.h`<br>`Source/XWCore/Private/World/Exploration.cpp` |
| `XWCore: World/ExplorationContent` | `Source/XWCore/Public/World/ExplorationContent.h`<br>`Source/XWCore/Private/World/ExplorationContent.cpp` |

### データ表（`Content/XW/Data/`）

- `ExploreTemplates.csv`
- `FallenLeafKinds.csv`
- `LeafRings.csv`
- `AppeasementTiers.csv`
- `Params.csv#Exploration`
- `Params.csv#FallenLeaf`
- `Params.csv#MythicGift`
- `zh-Hans/Explore.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Errands` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 書き |
| `BASE.Effects` | 読み |
| `BASE.Spatial` | 読み |
<!-- AUTO:END -->

## 概要

人を地図上の特別な場所へ送り出す系統。対象は二種類ある。
一つは神跡（神が滅びた場所）で、一隊を送って守護者の堕天使と実際に戦い、勝てば構築術式の図面を得る。一緒に戦った者どうしには絆が残る。
もう一つは落ち葉の地で、理性の樹の葉が人間界に落ちた場所。宝図（道具「秘蔵の神啓」）を手にした者がそのマスに立つと、一年のうちに「入口探し」と「掘る」の二回の判定をして理性の葉を得る。理性の葉の主な出どころはここである。
落ち葉の地は毎年理性の樹の周りに落ち、樹に近いほど多く、難しく、品級が高い。

## 構成要素

### データ構造

| 名前 | 中身 | ファイル |
| --- | --- | --- |
| `EExploreSiteKind` | 探索点の種類。現在は `Wonder`（神跡）だけ | `World/Exploration.h` |
| `FExploreSite` | 探索点 1 か所：`Id`、`Kind`、`Template`、`Tile`、`Difficulty`、神跡 `Landmark`、発見した文明 `KnownBy`、`bDone` / `DoneBy`、戦っている隊の任務 `Errand`、守護者 `Guardians`、`FightSince`、一緒に戦った者 `Fought`、出発時の全隊 `Team`、隠し帯の戦場 `ArenaCenter` | 同上 |
| `FLeafSite` | 落ち葉の地 1 か所：`Tile`、種類 `Kind`、`Difficulty`、指す宝図 `Map`、探査中の人 `Explorer`、召葉の上乗せ `BonusPieces` / `BonusTier`、神話の葉の保底 `GiftFor` / `GiftPathway` | 同上 |
| `FWorldExploration` | 世界全体：`Sites`、`Leaves`（落ちた順）、`NextId`、`LastLeafYear`、`bSeeded`、`Dreamed`、道に迷った人 `Lost` | 同上 |
| `FExplorationParams` / `FFallenLeafParams` / `FMythicGiftParams` | `Params.csv` の Exploration / FallenLeaf / MythicGift 段 | 同上 |
| `FFallenLeafKindDef` | 落ち葉の地の種類 1 行：`Attributes`、`TierShift`、`FailDivinity`、`LostChance`、`bWater` | 同上 |
| `EExploreResult` | 落ち葉の地の探査の可否（`NotAMap`、`NotYourMap`、`NotOnSite`、`AlreadyExploring`） | 同上 |
| `EExploreSiteResult` | 探索点への派遣の可否（`Unknown`、`Done`、`Busy`、`NoPeople`、`InvalidPerson`、`NotSameCivilization` など） | 同上 |
| `FExploreTemplateDef` | 探索の型：`Kind`、`Match`、守護者 `Guardians` | `World/ExplorationContent.h` |

### 関数群（`XWExploration`、`XWExploreContent`）

| 分類 | 主な関数 |
| --- | --- |
| 探索点の参照 | `FindSite`、`FindSiteAt`、`FindWonderSite`、`IsKnownBy`、`IsAt`、`Describe`、`IsAdamPrison`、`IsGuardian` |
| 探索点の操作 | `AddSite`、`AddWonderSite`、`Reveal`、`CanStart` / `Start`、`BindErrand`、`Withdraw` |
| 見込みと守護者 | `EstimateChance`、`GetGuardianBlood`、`GetGuardianHealth`、`GetFeudDanger` |
| 神跡戦の戦場 | `PickFreeArena`、`IsInArena`、`PlaceInArena`、`ReturnFromArena` |
| 落ち葉の地 | `DropLeaves`、`GetLeafRing`、`GetLeafDifficultyAt`、`GetLeafKindAt`、`FindLeafKind`、`PickLeafTier`、`GetCheckChance`、`EstimateLeafChances`、`GetLeavesOf`、`FindLeafOfMap`、`CanStartLeaf` / `StartLeaf`、`HoldLost` |
| 宝図・召葉・保底 | `GetMapDefId`（`TreasureMap`）、`CreateMap`、`CreateMapAt`、`GetCandidateTiles`、`GetLeafCallResultId`、`CallLeaves`、`PlaceMythicGift`、`HasMythicGift` |
| 毎年 | `TickTurn` |
| 型 | `XWExploreContent::FindTemplate`、`PickTemplate` |

### 毎年の処理（`XWExploration::TickTurn`、文明の決算のうち神託の後・外交の前）

| 順 | 内容 |
| --- | --- |
| 1 | 開局時に一度だけ神跡を置く（`bSeeded`） |
| 2 | 近づいた自国の人が探索点を発見する |
| 3 | 落ち葉の地の探査（一年に二判定） |
| 4 | 新しい年なら理性の樹が一群の落ち葉の地を落とし、兆しを判定する |
| 5 | 勅令で出た探索任務を探索点に結び付ける（期限の設定、隊の移動） |
| 6 | 各隊が向かい、着いたら守護者と戦う |

任務の期限切れは、その後の任務骨格の段で判定する。

## 主なルール

### 規則 AI の自発的な探索

自国が発見済みで、まだ勝たれておらず、誰も戦っていない探索点を「勝つ見込み ÷（1 + 距離 ÷ 10）」で 1 か所選び、見込みが `ExploreSiteMinChance`（0.4、`AIRules.csv`）以上なら王が「探索」を出す。候補も宝図もなければ首都から未踏の地へ人を出す。宝図を得る項目 `HiddenOracle` を掛けるのは城主の判断（`DRIVE` の規則 AI）。探索の隊長と隊員は自国の城の中からでも出せ、毎年城から連れ出して目的地へ歩かせる（閉じた城からは出ない）。

### 探索点（神跡）

| ルール | 内容 |
| --- | --- |
| 種類 | 神跡のみ。落ち葉の地は別扱い |
| 開局時の配置 | 1 回目の決算で、地図生成が置いた天然神跡ごとに 1 か所。型はその神跡専用 → その類の汎用 → 神跡の汎用「堕天使」（`Wonder.Fallen`）の順に探す。シナリオの既定では置かない（`ExploreSeed` を書いたときだけ） |
| 途中で増える | `AddSite` / `AddWonderSite`：神戦で外神を倒すとそのマスに外神の残骸（神跡）が残り、探索点が 1 か所増える（`GodWar.cpp`）。アダムが囚われていて樹の根があれば、根の中心に「アダムの檻」（型 `Adam.Prison`、守護者はアダムの看守、難度 5）を補う。シナリオと開発コマンドも使う |
| 守護者 | 神跡ごとに堕天使 1 体（`Monsters.csv` 5 段）。難度 = 型に書いた 5、守護者の段 = 難度。天使 1 人と主教 3 人でおおむね勝てる強さ |
| 発見 | 最初は誰にも見えない。① 自国の人が `SeeRadius`（2）マス以内に入る ② 星「召葉術」を灯した年に首都に最も近い `DreamReveal`（2）か所 ③ 神託の `Reveal`。発見時に「探索点の発見」事件を出す |
| 誰を送るか | 1 〜 `MaxTeam`（4）人、同じ文明、地図上か自国の城の中にいて、ほかの任務についていない者。王の派遣「探索」か本人の指令「探索」で、公開の「探索」任務を開く（期限 `Deadline` 6 年） |
| 危険の表示 | 入口は常に開いている。パネルに「堕天使が守っている、全員死ぬかもしれない」（`Explore.Wonder.Danger`）と、守護者の残り血量、勝つ見込み = 全隊の神性 ÷（全隊の神性 + 守護者の血）を出す |
| 同行を拒む | 隊の二人が互いに憎悪（`Hatred`）`FeudLine`（50）以上、または同じ人を巡る競争（恋敵）が 50 以上なら、プレイヤーが派遣する際の危険度 + `FeudDanger`（30）。命令に従うかどうか（交渉・言い逃れ・拒否）は通常どおり判定し、それだけが理由で拒むときは「あの人とは行かない」と書く |
| 戦う | 隊長が神跡（の任意のマス）に乗るか隣接すると開戦。着いた隊員は地図南の隠し帯にある空き戦場（`PickFreeArena`）へ移り、守護者は中央に現れる。帯が満杯なら神跡の横で戦う。通常の戦闘で、一年 `Combat.BattleRoundsPerYear`（3）ラウンド。守護者は動かず射程内だけを攻撃する |
| 勝ち負け | 守護者が倒れれば勝ち。場に立っている者がいない、または `FightTurnsMax`（2）年戦っても倒せなければ負けで任務失敗、守護者は傷を負ったまま残り、次の隊が続きから戦う。終われば戦場の隊員（倒れた者も）を神跡の `ArenaReturnRadius`（2）マス以内の空きマスへ戻す |
| 撤退 | 指令 `ExploreChoose`（`Withdraw` のみ）または開発コマンド `XW.Explore.Withdraw`。任務放棄、守護者は残る |
| 勝ったとき | 任務成功、その場所は閉じて（`DoneBy` に記録）ほかの文明は挑めない。年代記「神跡を探り尽くした」 |
| 報酬 | 天然神跡表 `NaturalWonders.csv` の `Reward` 列で決まる：啓示・災厄・庇護の類は S 級構築術式 1 条（`OneS`）、豊穣・残照の類は A 級 2 条（`TwoA`）。地図生成がこの神跡に残した分を先に渡し、足りなければ中立の池から補う（ほかの神跡に残した分・すでに誰かが持つものは除く、A 級以上は世界で一つ）。S 級が出せなければ A 級 2 条に替える。勝った文明は図面を得た時点でその術式を使える（研究は要らない）。理性の葉・宝図・神性は出さない |
| 絆 | 勝ち・撤退・負け・期限切れのとき、出発時の全隊で生きている者どうし好感 + `BondAffection`（5）、信頼 + `BondTrust`（5）、守護者と一緒に戦った者はさらに好感 + `BondFought`（5）。死者が出れば、その人を大切に思っていた隊員（好感 `CareAffection` 40 以上）が隊長への憎悪（`Hatred`）+ `DeathHatred`（2.5） |
| 報告 | 王が出した任務は上奏の「任務報告」として届く |

### 落ち葉の地

| ルール | 内容 |
| --- | --- |
| 種類 | `FallenLeafKinds.csv` の 8 種（地形で決め、表の順に先に当てはまったもの）：火山灰の谷（力、品級行 +1）· 沼の沈み葉（耐、掘り失敗で神性 −10）· 林間の葉塚（敏）· 雪原の氷隙（耐、掘り失敗で −10）· 砂海の遺し葉（知、入口探し失敗で 30% 迷う）· 珊瑚の葉床（敏、水上、航海術が要る）· 崖巣の落ち葉（力・敏、掘り失敗で −10）· 草の海の葉輪（四維平均、品級行 −1、最も安全）。山脈・深海・湖・葉の種類に当たらないマスには落ちない |
| 毎年落ちる | 理性の樹は `LeafFirstYear`（1）年目から毎年 `LeafPerYear`（12）か所を落とす。対象は種類に当たり、樹の根・神跡・ほかの探索点や落ち葉の地がないマス。樹の投影中心からの距離で `LeafRings.csv` の圏の重みを取り、非復元で選ぶ。既存の落ち葉の地とは `LeafMinSpacing`（4）マス以上離す。誰も宝図を持っていない分が `LeafMaxOnMap`（108）か所を超えたら、最も古いものから消す。シナリオの既定では落ちない |
| 難度 | 樹からの距離の圏で決まる（下表）。近いほど難しく品級が高い |
| 宝図 | 宝図は「知らせ」で、来る道は三つ。① 葉探しの館の項目 `HiddenOracle`（星「葉の感応」で解放、神性 30、2 年）が決済時に 1 巻を首都庫へ：その城の `SearchRadius`（12）マス以内で歩いて行けて、まだ誰も図を持たない最も近い落ち葉の地を指す。なければ出ない ② 兆し：毎年新しく落ちた各所について、`OmenRadius`（6）マス以内の城の住人と、地図上を通りかかった人が知力で 1 回ずつ判定（判定成功率 × `OmenSeeShare` 0.6）。最初に見た人の国の首都庫に宝図が入る ③ 召葉（下記）。宝図と理性の葉は交易できる |
| 探査 | 宝図が自国の城にあり、人がそのマスに立って「探査」を命じると、その年のうちに二回判定する。まず知力で入口探し、通れば種類の四維で掘る。人が離れるか瀕死になれば無効 |
| 判定式 | 成功率 =（値 − `CheckAttrBase` 8 − `ThresholdPerDifficulty` 4 ×（難度 − 1））÷ `CheckAttrSpan` 10、`CheckChanceMin` 0.60 〜 `CheckChanceMax` 0.95 に収める。入口探しは知力、掘るのは種類の四維の平均 |
| 得るもの | `AppeasementsPerSite`（2）枚 + 探査した人が出発した城の効果 `FallenLeafPieces`（葉探しの館 +3）+ 召葉で来た所の `BonusPieces`。1 枚ずつ品級を振る（`AppeasementTiers.csv` の「難度 + 種類の `TierShift`」行。召葉で禁 3 を灯していれば `BonusTier` 段上げ）。1 枚目の種類はそのマスで決まり、2 枚目以降は首都庫で最も少ない種類（同数なら表の順）。凝固した理性は池から差し引き、首都庫へ（入らなければそのマスに残す） |
| 神話の葉の保底 | `GiftFor` / `GiftPathway` の付いた所は品級を振らず、選ばれた天使の容納儀式に要る分（神話、種類違い、第一属性がその途径）を出し、掘った時点で選ばれている天使に直接渡す。判定は通常どおり。規則 AI は探査先としてこれを最優先する |
| 失敗 | 入口探しの失敗：何も得ず、図は残り、来年また来られる。迷う種類は `LostChance` で迷い、その年は城へ戻れない（翌年初めに移動力 0、`HoldLost`）。掘りの失敗：何も得ず、種類によって神性を失い（負傷の池へ、最低 1 は残す）、図は使い切り、その所は消える |
| 探り尽くし | 掘れても失敗しても図は使い切り、その所は消える。同じ場所には落ち直さない |
| 召葉 | 召葉の祭壇の項目「召葉」（Id は旧名 `CondenseReason`、星「召葉術」で解放、神性 40、2 年）。司祭以上がその建物で働いて主持すること（いなければ `NoHost`）。決済時に樹が自国領に `Exploration.CondensePieces`（3）か所を落とす（禁 3「喚葉の儀」を灯していれば + `LeafCallBonusSites` 1 か所、品級 + `LeafCallBonusTier` 1 段）。マスの選び方は毎年の落葉と同じ、難度は圏どおり。各所の宝図を直接首都庫へ。城の効果 `CondensePieces`（森の修道院 +1）をその所に記録する。召葉の祭壇・森の修道院は城の効果 `CondenseTurns` で工期を 1 年縮める |
| ほかの出どころ | 理性の葉は落ち葉の地と神託の報酬からだけ。探索の報酬は術式だけ |
| シナリオの固定値 | `ExploreRoll` で 0 〜 1 の数に固定：落ち葉の地の判定と品級はそれを使い、探索のさいころ = 1 + ⌊数 × 面数⌋ |

落ち葉の圏（`LeafRings.csv`）：

| 樹からの距離 | 1 マスの重み `TileWeight` | 難度 |
| --- | --- | --- |
| 6 マス以内 | 4 | 4 |
| 12 マス以内 | 3 | 4 |
| 20 マス以内 | 2 | 3 |
| 30 マス以内 | 1.5 | 2 |
| それより遠い | 1 | 1 |

神話の葉の保底（`MythicGift` 段）：古神に選ばれた天使が葉だけ欠けて `WaitYears`（5）年たち、その途径のための所が地図上になければ、天使の住む城の `Radius`（3）マス以内の自国領に難度 `Difficulty`（4）の落ち葉の地を置き、宝図を首都庫へ入れる（`PlaceMythicGift`、呼び出しは序列系統の神挑み）。

## 状態とセーブ

| 置き場 | 項目 | セーブ |
| --- | --- | --- |
| `FXWWorld::Exploration`（`FWorldExploration`） | `Sites`、`Leaves`、`NextId`、`LastLeafYear`、`bSeeded`、`Dreamed`、`Lost` | `operator<<` でこの順に保存 |
| `FExploreSite` | `Id`、`Kind`、`Template`、`Tile`、`Difficulty`、`Landmark`、`KnownBy`、`bDone`、`DoneBy`、`Errand`、`Guardians`、`FightSince`、`Fought`、`Team`、`ArenaCenter` | 全項目保存（`ArenaCenter` はセーブ版 187 から） |
| `FLeafSite` | `Tile`、`Kind`、`Difficulty`、`Map`、`Explorer`、`BonusPieces`、`BonusTier`、`GiftFor`、`GiftPathway` | 全項目保存 |
| 関係ネットワーク | 探索の絆（好感・信頼・憎悪） | 関係ネットワーク側で保存 |
| 任務骨格 | 「探索」任務 | 任務骨格側で保存 |
| 道具 | 宝図（道具定義 `TreasureMap`）、得た理性の葉 | 道具系統側で保存 |

## 文字表

`Content/XW/Text/zh-Hans/` と `Content/XW/Text/ja/` の同名ファイル。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Explore.csv` | `Explore.Leaf.` | 落ち葉の地の判定記録（`Check`、`Entrance`、`Passed`、`Failed`、`Found`、`NotFound`、`Lost`、`Strayed`） |
| `Explore.csv` | `Explore.SiteName` / `Explore.AdamPrison` / `Explore.Reward.` / `Explore.Wonder.Danger` | 探索点の名前・アダムの檻・報酬・危険の表示 |
| `Explore.csv` | `FallenLeafKinds.<Id>.Name` | 落ち葉の地の種類名（8） |
| `Explore.csv` | `ExploreTemplates.<Id>.Name` | 探索の型の名前（`Wonder.Fallen`） |
| `Explore.csv` | `Enum.EExploreSiteKind.` / `Enum.EExploreSiteResult.` | 探索点の種類と派遣の結果 |
| `Enums.csv` | `Enum.EExploreResult.` | 落ち葉の地の探査の結果 |
| `Content.csv` | `Item.TreasureMap` | 宝図の道具名（秘蔵の神啓） |
| `UI_Explore.csv` | `UI.Explore.` | 探索点パネルとタイル小カードの文言（画面側のキー） |

## 画面

| 画面 | 何を見せるか |
| --- | --- |
| `DocsJA/ui.md` の「探索点と神跡（探索点与神迹）」行 | 神跡、自国に宝図のある落ち葉の地、根の下の檻と残骸（読み取り専用）。読む口は `GetGuardianHealth`、`IsAdamPrison`、`GetLeavesOf`、`GetLeafRing`、`EstimateLeafChances` |
| `DocsJA/ui.md` の「タイル小カード（地块）」行 | そのマスにある、自国が知っている探索点 |
| `DocsJA/ui.md` の「地図ラベル層（地图叠加层）」行 | 自国が発見した探索点（種類・難度・誰が戦っているか・勝てば灰色）。落ち葉の地は宝図が自国の城にあるときだけ |
| `DocsJA/ui.md` の「大事カード（大事弹卡）」行 | 宝の開示・葉が人の世に落ちたなどの開示カード（世界事件 `TrialDone` / `ExploreDone` を読む） |

まだないもの：神跡戦（隠し帯）へカメラを切り替えて観る画面、「某国第 N 年の討伐失敗」の表示。
