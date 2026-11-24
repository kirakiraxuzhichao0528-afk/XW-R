# 神（神）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.Gods` |
| 系統 | 神々（`GODS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GODS/神.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/GodTypes` | `Source/XWCore/Public/Entity/GodTypes.h` |
| `XWCore: Entity/GodRegistry` | `Source/XWCore/Public/Entity/GodRegistry.h`<br>`Source/XWCore/Private/Entity/GodRegistry.cpp` |
| `XWCore: World/DivineState` | `Source/XWCore/Public/World/DivineState.h`<br>`Source/XWCore/Private/World/DivineState.cpp` |
| `XWCore: World/DivineStateParams` | `Source/XWCore/Public/World/DivineStateParams.h` |
| `XWCore: Entity/GodContent` | `Source/XWCore/Private/Entity/GodContent.cpp` |
| `XWCore: World/Pantheon` | `Source/XWCore/Public/World/Pantheon.h`<br>`Source/XWCore/Private/World/Pantheon.cpp` |
| `XWCore: World/PantheonParams` | `Source/XWCore/Public/World/PantheonParams.h` |
| `XWCore: World/DivinityFlow` | `Source/XWCore/Public/World/DivinityFlow.h`<br>`Source/XWCore/Private/World/DivinityFlow.cpp` |
| `XWCore: World/GodKingdom` | `Source/XWCore/Public/World/GodKingdom.h`<br>`Source/XWCore/Private/World/GodKingdom.cpp` |
| `XWCore: World/HomeTerrain` | `Source/XWCore/Public/World/HomeTerrain.h`<br>`Source/XWCore/Private/World/HomeTerrain.cpp` |

### データ表（`Content/XW/Data/`）

- `Pathways.csv`
- `PantheonRelations.csv`
- `Params.csv#DivinityFlow`
- `Params.csv#Pathway`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Effects` | 読み書き |
<!-- AUTO:END -->

## 概要

神という存在そのものを扱う系統。神は 7 柱：プレイヤーの神ヨグ＝ソトースと、6 柱の旧支配者（クトゥルフ・ハスター・ダゴン・イタクァ・クトゥグア・イグ）。神と途径は 1 対 1 で、どの文明の主神になれるのも一度に 1 柱だけ。

神は神性（兵力であり血でもある）と理性を持つ。吸収した理性が正気の線に達した旧支配者は旧神になり、特質を分化する。神性が 0 になった神は滅びる。

人の神性は上限と現在値の二層で、準神の神性は所属国の国庫そのものになる（神国）。

途径ごとの内容（四維の配分、開局の神性、好む地形、王位の継ぎ方、神谱の親疏）はデータ表にある。各国は主に信じる神の地形特色を受ける。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FGod` | `Entity/GodTypes.h` | 一柱の神：名前、途径、状態、主に信じる文明 `PrimaryBeliever`、神性 `Divinity`、出生上限 `BaseCap`、理性 `Reason`、ヨグの国の人から得た理性 `ReasonFromYog`、四維、神谱の座標 `PantheonPosition`、`bIsPlayerGod`、居場所 `Presence`、外層の外の外なる神の `OuterId` / `OuterRound`、地上での位置 `EarthTile`、旧神が縛っている旧支配者 `Binding`、`bDivinityReleased` |
| `EGodState` | 同上 | 正気の度合い：`Outer`（旧支配者）／`Elder`（旧神）／`Fallen`（滅びし神） |
| `EGodPresence` | 同上 | 居場所：`Beyond`（界外）／`Star`（天上、二層の障壁の間）／`Earth`（地上）。`EGodState` とは独立 |
| `FPathwayDef` | 同上 | `Pathways.csv` の一行：Id、四維の配分、主属性の数、`bNoGod`、`Succession`、`FounderTerrain`、好む地形（`HomeTerrains` / `HomeFeatures` / `HomeElevations`）、歩ける地形（`WalkTerrains` / `WalkElevations` / `WalkScope`）、`HomeYield`、`HomeDisaster` |
| `FPantheonRelation` | 同上 | `PantheonRelations.csv` の一行（A、B、`bNear`、理由） |
| `FGodRegistry` | `Entity/GodRegistry.h` | 神の登録簿 |
| `FDivineStateParams` | `World/DivineState.h` | 旧神になるとき分化する特質の数 `TraitsPerGod`（1） |
| `FPantheonParams` | `World/Pantheon.h` | 星空谱の配置（半径・近い対／遠い対の距離・反復回数・半狂乱の線） |
| `FDivinityFlowParams` | `World/DivinityFlow.h` | `Params.csv` の DivinityFlow 段 |
| `FWorldGodGiving` | 同上 | 各神が今年与えた神性（年・神ごとの量） |
| `FPathwayHomeParams` | `World/HomeTerrain.h` | `Params.csv` の Pathway 段 |

### 関数群

| 単位 | 関数 | 役割 |
| --- | --- | --- |
| `FGodRegistry` | `AddGod`、`Find`、`GetAllGods`、`ForEachGod`、`FindGodOf`、`FindPlayerGod`、`CountLivingGods`、`GetUnclaimedGods` | 神の登録と検索 |
| `FGodRegistry` | `BindPrimaryFaith`、`RemoveFaith`、`OnCivilizationLost` | 主神としての結び付けと解除 |
| `XWPantheonContent` | `GetPathways`、`FindPathway`、`GetRelations`、`GetGodDivinity`、`GetGodAttributes`、`GetAncientCivilizationName` | 途径・神谱関係の読み込みと参照（`GodContent.cpp`） |
| （自由関数） | `GetTraitNameFor` | 特質名（2 つ目以降は `God.TraitNumbered`） |
| `XWPantheon` | `Layout`、`GetCoupling`、`GetSeparation`、`WouldMadden` | 三次元の星空谱を力指向で配置し、神同士の結合度・距離・半狂乱の判定を返す |
| `XWDivineState` | `TickGodStates`、`AscendToElder`、`TickYearSameFront` | 旧支配者 → 旧神、特質の分化、同一陣線 |
| `XWDivinityFlow` | `GetParams`、`GetGodCap`、`TickGods`、`ReleaseOnFall`、`GetGiftBudget`、`NoteGiven` | 神の神性上限・回復・滅び・年間の授与枠 |
| `XWGodKingdom` | `IsKingdomGod`、`HasKingdomGod`、`GetKingdomGod`、`SyncOne`、`SyncAll` | 神国：準神の神性を国庫に合わせる |
| `XWHomeTerrain` | `GetPathwayOf`、`FillMovement` | 主に信じる神の地形特色、移動パラメータへの反映 |

### 毎ターンの処理の順

| 順 | 処理 |
| --- | --- |
| 1 | 交戦の決算の後 `XWGodKingdom::SyncAll` |
| 2 | `XWSequence::TickCondense`（人の凝集）→ `XWDivinityFlow::TickGods`（神の回復、神性 0 の神を滅びとする）→ 注視 |
| 3 | 神戦の前後 `XWGodKingdom::SyncAll` |
| 4 | 年頭 `XWDivineState::TickYearSameFront` |
| 5 | 年の帳簿の後 `XWGodKingdom::SyncAll(World, true)`（国庫が正に戻った準神を起こし、亡国の準神を滅ぼす） |
| 6 | `XWDivineState::TickGodStates` |

## 主なルール

### 神国

| 項目 | ルール |
| --- | --- |
| 対象 | 国籍のある準神。アダムは除く（アダムの神性は自分のもので、枠も使わない） |
| 神性 = 国庫 | 準神の神性上限と現在値はどちらも自国の国庫（首都の蔵）の神性と同じ。国庫に上限はない |
| 同期 | 年の帳簿の後・交戦の決算の後・神戦の前後・権能の使用後に、前回の同期から失った分（`GodSynced` の記録 − 今の値、初回は引かない）を国庫から引き、神性を国庫の値に合わせる |
| 国庫が 0 | 死なずに倒れる（触れれば倒れ、権能を使えない）。国庫が正に戻れば年末の同期で起き上がる |
| 準神に加えないもの | 凝集、神の恩寵、兵舎での補充、大技の全回復と吸い尽くし |
| 一国一柱 | 自国に生きた準神がいれば（アダムは数えない）、天使は準神に昇れない（`CanContain` が枠満杯を返す） |
| 亡国 | 最後の城を失った瞬間、その国の準神は滅びる（死因 `KingdomFell`、殺した者は城を取った国の王）。主人公も同じで、ヨグの国が城を失えば主人公が滅び、その局は負け（滅亡の結末） |
| 遷都 | 影響しない（国庫は国に属する） |

### 神の状態と神性

| 項目 | ルール |
| --- | --- |
| 7 柱 | ヨグ＝ソトースと 6 柱の旧支配者。ツァトゥグア（`Path.Torpor`）とグロース（`Path.Gaze`）の行は `Pathways.csv` に残るが `NoGod` で、神も特質も生まれない。アダムの黒山羊（`Path.Shub`）も `NoGod` |
| 主信仰 | 一柱の神は同時に一つの文明の主神にしかなれない |
| 正気の線 | 神の理性が `Reason.SanityLine`（100000）以上なら正気（`FGod::IsLucid`）。全神共通 |
| 旧支配者 → 旧神 | 毎ターン `TickGodStates`：理性が正気の線に達し、界外（`Beyond`）にいなければ旧神になり、特質を `TraitsPerGod`（1）個分化する。戻ることはない。ヨグはこの判定の対象外 |
| 同一陣線 | 旧神を主に信じる文明はヨグの国への関係値 +`Diplomacy.OpinionSameFront`（20、関係値の出どころ「同一陣線」）。毎年年頭、旧神を主に信じる人のヨグの国への帰属意識 +`Diplomacy.SameFrontIdentityPerYear`（2） |
| 支援の読み値 | ヨグの国の人が死んで理性が主に信じる神に流れたとき、または他の神に献上されたとき、その神の `ReasonFromYog` に記録する |
| 神の神性上限 | 出生上限 `BaseCap`（`Pathways.csv` の `Divinity`、6000 / 6300 / 6600）+ 理性 × `DivinityFlow.GodReasonToCap`（0.4）。ヨグは理性で上がらない（理性は理性池そのもの） |
| 神の回復 | 毎ターン（1 ターン 1 年、ヨグ以外の生きた神）：上限 × `DivinityFlow.GodRegenPct`（0.02）+ 主に信じる生者の数 × `DivinityFlow.GodOfferingPerBeliever`（0.4）。上限を超えない |
| 城の神性産出 | アザトースから直接来るもので、どの神からも引かない |
| 神が神性を使う | 神の恩寵（`GazeGiftPerYear` 20、神の注視を参照）と神託の報酬。どちらも神に 1 残す |
| 年間の授与枠 | 一年に与えられるのは一年分の回復量まで（`GetGiftBudget`、記帳 `NoteGiven`）。恩寵と神託の報酬で共用。ヨグは無制限 |
| 滅び | 神性が 0 になった神（ヨグ以外）は滅びとする。後始末は文明の誕生側の `ReapFallenGods` が行い、`ReleaseOnFall` で吸収した理性を全額理性の樹（ヨグ池）に返し、神性は消える。一度だけ（`bDivinityReleased`） |
| 保存されない | 神性に総量の帳簿はない。人が死んでも神が死んでも神性は消え、アザトースに帰る |
| 人の二層 | 神性上限（凝集で上がる、序列ごとの天井と理性容量の小さい方まで）と現在の神性（上限以下で徴兵により補充）。戦闘の体力上限は神性上限。出生時の上限は出生時に振った値（凡人 1 ～ 99） |
| 凝集は国庫から | 上限が 1 上がるごとに、その人の城の蔵（首都なら国庫）から `DivinityFlow.CondenseCost`（1）を引く。徴兵や負傷からの回復は無料 |
| 失血 | 失った神性の 92% は負傷に、8% はその場で戦死 |

### 神谱と途径の内容

| 項目 | ルール |
| --- | --- |
| 星空谱 | 三次元で毎局動的に配置する（神谱と「地図の外」は同じ空間）。設計済みの近い対・遠い対は `PantheonRelations.csv` で固定 |
| 親疏 | 近い：クトゥルフ―ダゴン、ハスター―イタクァ、クトゥグア―イグ。遠い：ハスター―クトゥルフ、クトゥグア―イタクァ、ダゴン―イグ |
| 途径表 | `Pathways.csv`：一柱一行。四維の配分（和は 1）、主属性の数、開局の神性。読み込み時に配分・数・文字表のキーを検証する。ヨグの行からは神を生成しない（プレイヤーは開局で別に造る） |
| 王位の継ぎ方 | `Succession`：世襲・禅譲・選挙など、国の固定の特徴（官爵と朋党の系統が読む） |
| 地形特色 | 国は主に信じる神の特色を受ける。① 好む地形は平地扱いで歩ける。② 自国の城の人が好む地形で働くと、`YieldBonus` の産出 +`Pathway.HomeYieldBonus`（1）。③ その国の城では `DisasterHalf` の災害の損害 +`Pathway.HomeDisasterDamagePct`（-50%）。④ クトゥルフの海岸と深海、ハスターの山は歩けるようになる |
| 神ごとの地形 | ダゴン 近海・湖（食糧、洪水）、クトゥルフ 深海（文化、洪水）、イタクァ ツンドラ・雪原・氷（生産力）、クトゥグア 砂漠・火山・火山土（生産力、火山）、イグ 雨林・湿地（食糧、火災）、ハスター 山（科学、地震）。ヨグとアダムには無し |

未実装（需要のみ）：旧支配者は滅びない、旧神は中立、各神の項目の統一、婚俗を主神で決める、他者が建てられない地形に建てる特色、城の「信仰」産出を神性に統合。

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 神（状態・神性・理性・居場所・神谱の座標など） | `FGodRegistry`（`FGod`） | セクション `Gods` |
| 神国の照合（各準神が前回同期したときの神性） | `FWorldYogAbilities::GodSynced` | セクション `YogAbilities`（セーブ版 196） |
| 今年与えた神性 | `FXWWorld::GodGiving`（`FWorldGodGiving`） | セクション `GodGiving`（`Given`、`Year`） |
| 人の神性上限・現在の神性・負傷 | `FPerson::DivinityCap`、`FPerson::BoundReason`、`FPerson::WoundedTroops` | 人の項目に含まれる |
| 信徒 | 保存しない。人のその神への信仰度と主に信じる神（関係網、`FPerson::MainGod`）から導く | — |
| 途径・神谱関係 | `Pathways.csv`、`PantheonRelations.csv` | セーブしない（データ表） |

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー | 用途 |
| --- | --- | --- |
| `Content.csv` | `God.<途径 Id から Path. を除いたもの>.{Name,God,Trait,AncientCiv}` | 途径名・神名・特質名（= 準神の称号）・神話の古代文明名（首都名にも使う） |
| `Content.csv` | `God.TraitNumbered` | 2 つ目以降の特質名「〇〇・其の N」 |
| `Chronicle.csv` | `ChronicleText.ElderAscended` | 年代記「旧支配者が旧神になった」 |
| `Enums.csv` | `Enum.EChronicleKind.ElderAscended`、`Enum.EOpinionSource.SameFront` | 年代記の種類、関係値の出どころ「同一陣線」 |
| `UI_Person.csv` | `UI.Person.Cause.KingdomFell` | 死因「国とともに滅ぶ」 |

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の「外交パネル（外交面板）」の行 | 各国の神と準神（`XWGodKingdom::GetKingdomGod`） |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | 人の神性上限と現在の神性、死因 |
| `DocsJA/ui.md` の「年代記（编年史）」の行 | 旧神への昇格 |
| `DocsJA/ui.md` の「神託ページ（神谕页）」の行 | 神託に出る神の言葉 |
