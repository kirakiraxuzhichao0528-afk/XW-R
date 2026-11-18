# 神跡（神迹）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Landmarks` |
| 系統 | 成長（`GROWTH`） |
| 層 | L1 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GROWTH/神迹.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/LandmarkTypes` | `Source/XWCore/Public/World/LandmarkTypes.h` |
| `XWCore: World/LandmarkContent` | `Source/XWCore/Private/World/LandmarkContent.cpp` |

### データ表（`Content/XW/Data/`）

- `NaturalWonders.csv`
- `Params.csv#Landmark`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

神跡（天然神跡）は地図上に置かれる天然の奇観で、設定上はヨグに滅ぼされた外なる神の残骸である。効果は文明6 の自然遺産の仕組みを組み替えたものだけで作られ、マスの産出・通行・回復・防御、領土に持つ都市への加算として効く。
各神跡は探索点でもあり、討伐隊を送って最初に探り終えた文明が、建図時に取り置かれた構築術式（A 級二条または S 級一条）を直接習得し、以後その神跡は閉じる。
神戦で外なる神を倒すと、その残骸が新しい神跡として地図に落ちる。

## 構成要素

### データ構造

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `FLandmarkDef` | 構造体 | 神跡表の一行：`Id`・`DisplayName`・`Prototype`（文明6 の原型、注記用）・`Class`・`TileCount`・`Site`・`bWorkable`・`TileYields`（マス自身の産出、地形・地貌・資源の産出を置き換える）・`AdjacentYields`（隣接マスへの加算）・`Reward`・`Effects`・`EffectText` |
| `FLandmarkInstance` | 構造体 | 地図上の一座：`DefId`・`Tiles`（先頭がアンカー）・`RewardSkills`（建図時に取り置いた術式） |
| `FLandmarkParams` | 構造体 | `Params.csv` の `Landmark` 段（`DefensePercentPerPoint`・`VisitRecoveryPerTurn`・`AdjacentDistrictProductionPercent`） |
| `ELandmarkClass` | 列挙 | `Bounty` 豊穣・`Afterglow` 残照・`Revelation` 啓示・`Sanctuary` 庇護・`Calamity` 災厄 |
| `ELandmarkSite` | 列挙 | 置き場所の条件（`Coast`・`Ocean`・`Lake`・`Hills`・`Volcano` など 18 種）と `Fallen`（墜落：建図では置かない） |
| `ELandmarkReward` | 列挙 | `OneS`（S 級一条）・`TwoA`（A 級二条） |
| `ELandmarkEffect` | 列挙 | 組み込んだ効果 12 種：`FreshWater`・`NoFreshWater`・`MovePlusOne`・`DefensePlus3`・`DefenseMinus2`・`DefensePlus15`・`FullHealAdjacent`・`HealAnywhereOnVisit`・`AdjacentDistrictProduction`・`DoubleAdjacentTerrain`・`NoImprovements`・`SweepAway` |

### 関数群

| 名前空間・関数 | 役割 |
| --- | --- |
| `XWLandmarks::GetAll` | 神跡表の全行（初回に読表）。添字が `FTile::Landmark` の値 |
| `XWLandmarks::Find`（`FLandmarkId` / `FName`）・`FindId` | 種類の検索 |
| `XWLandmarks::CountPlaceable` | 建図で置く種類の数（`Fallen` を除く） |
| `XWLandmarks::FindAt` | そのマスの神跡 |
| `XWLandmarks::IsNextTo` | 隣接マス（指定すれば自マスも）にその効果を持つ神跡があるか |
| `XWLandmarks::GetDefensePoints` | 「ここで防御」の点数合計（+3 / −2 / +15） |
| `GetLandmarkClassName` / `GetLandmarkClassId` ほか | 列挙の表示名（文字表）と英語 Id。Site・Reward・Effect も同じ形 |

### 処理の流れ

| 段階 | 場所 | 内容 |
| --- | --- | --- |
| 読表 | `LandmarkContent.cpp` の `LoadLandmarks`（`FXWDataTableRegistrar` 名 `NaturalWonders`） | `NaturalWonders.csv` を読み、名前と効果文は文字表から取る。言語切り替え時は `FXWTextRefreshRegistrar` で入れ直す |
| 建図 | `MapGen/Passes/WorldContentPasses.cpp`（Pass 11） | 条件の厳しい類から順に配置（災厄 → 庇護 → 啓示 → 残照 → 豊穣）。条件に合う場所がなければ地形を作り替えて置く。配置後に術式を取り置き、`WorldMapBuilder` が `FWorldGenResult::Landmarks` に書く |
| 都市への加算 | `World/LandmarkModifiers` | 神跡表の `Modifiers` 列を効果骨格に提供元として登録 |
| 回復 | `Combat.cpp` の `TickLandmarkHealing`（`TickCombat` の先頭近く） | 隣接休養の満タン回復と回春泉の回復 |
| 防御・区域加速 | `Combat.cpp`／`CombatAction.cpp`、`ProductionQueue.cpp` | 防御点の減傷、隣接マスの区域建設の生産力加算 |
| 探索と報酬 | `Exploration.cpp`（`GiveBlueprints`） | 探り終えた文明へ術式を渡す |
| 残骸の落下 | `GodWar.cpp` の `FallAsWonder` | 倒した外なる神のマスに神跡を追加し、探索点を一つ足す |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 何か | 天然の奇観。設定上はヨグに滅ぼされた外なる神の残骸 |
| 効果の作り方 | 文明6 にもともとある仕組みの組み替えだけで作る |
| 一図に一座 | 各種類は一枚の地図に最大一座。マス（`FTile::Landmark`）には種類の添字を持つ |
| 数と配置 | 建図で置くのは 32 種（豊穣 8・残照 8・啓示 6・庇護 6・災厄 4）。現在のコードは全種を置き、陸地が「32 × `LandmarkLandPerWonder`（30）マス」に満たない小さな地図だけ比例して減らす。条件に合う場所がなければ地形を改変して置く。1 ～ 4 マス、形は固定で一塊に置く |
| 五つの類 | 豊穣：マス自体の産出が高く、働ける・通れる。残照：通れず、産出を隣接一周へ。啓示：S 級構築術式を一条。庇護：隣で回復、または上で防御。災厄：灼喉火山・雪冠火山・燼眼火山の主マスは火山マスで、災害系統の活動・噴火に従う。呑舟淵は入った者を遠い海へ流す（移動系統） |
| マスの効果 | 自身の産出、隣接産出、通行不可、移動 +1、隣接地形の産出倍増。神跡のマスには改良・区域・都市を置けない |
| ほかの効果 | ここで防御：1 点につき被ダメージ −`Landmark.DefensePercentPerPoint`（3）%。淡水（「淡水なし」の湖は与えない）。隣接休養：そのターン（1 ターン = 1 年）に移動も攻撃もしていない者は神性が満タンになり負傷がゼロになる（静止の海・眠眼湖）。訪問回復：回春泉に触れた者は以後、どの文明の都市の領土でも毎ターン神性 `Landmark.VisitRecoveryPerTurn`（40）を回復（`FPerson::bLandmarkRecovery`）。隣接区域加速：隣接マスで区域を建てると投入する生産力 +`Landmark.AdjacentDistrictProductionPercent`（50）%。二つの回復は直接回し、国庫から引かず理性の勘定にも入れない。倒れている者は対象外 |
| 都市への加算 | 神跡表の `Modifiers` 列（建物表の Effects と同じ書式）を効果骨格が読む。領土にその神跡がある都市が受け、何マスあっても一回だけ。白階泉：安寧 1、科学・金貨・文化 各 +4。神涙の湖・金骸城：他国へ向かう交易路の金貨 +4。白骸礁：科学 +8。鱗の砂海：金貨 +8。刻痕谷：文化 +8。塩骨の荒野：蒸気時代から生産 +4・科学 +8（`EraAtLeast:Steam`）。説明文は文字表 `NaturalWonders.<Id>.EffectText` |
| 術式報酬 | 神跡表の `Reward` 列：啓示・災厄・庇護の 16 座は S 一条（`OneS`）、豊穣・残照の 16 座は A 二条（`TwoA`）。建図時に中立構築池の換算済み A・S をシャッフルして神跡の順に配り、`RewardSkills` に記録する（S が足りなければ A 二条）。取り置かれた術式は研究では出ない |
| 探索と帰属 | 各神跡は一つの探索点。討伐隊を送り、章ごとに探って守り手と実戦する。最初に探り終えた文明（探索点の `DoneBy`）が報酬を直接習得し、以後は閉じる。取った文明が滅んでも閉じたまま。取り置きの術式がすでに他国のものなら同じ級の未取得分から補い、S を一条も出せなければ A 二条に替える |
| 外なる神の残骸 | 表の末尾 6 行 `NW.Remains.<名>`（`Ghroth`・`Tulzscha`・`Tsathoggua`・`Daoloth`・`UbboSathla`・`Abhoth`）。啓示・1 マス・隣接神性 4・S 一条、`Site` は `Fallen`。建図では置かず、配置数や内容の下支えにも数えない。神戦で外層より外の外なる神を倒すと、その神のいたマスに落ちる（すでに神跡がある、または都市中心なら落ちない）。神跡実例と探索点が一つずつ増え、探索・術式付与ができる。スイッチは `OuterGods.CorpseBecomesWonder`（1 = 有効） |
| 外観 | 32 座すべて `WonderLook.csv` に外観があり、全マスにまたがる一組のランドマークとして描く（そのマスには地貌の装飾を撒かない）。表にない神跡だけ類の色の六角形（豊穣 金・残照 橙・啓示 紫・庇護 青緑・災厄 赤）。規則は美術カード `ART.MapModels` |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 神跡表（38 行） | `XWLandmarks::GetAll()`（静的、`NaturalWonders.csv` から） | 入らない。ただし行順がセーブされる添字なので、行は末尾に足すだけ（`C0-10`） |
| 各マスの神跡の種類 | `FTile::Landmark`（`FLandmarkId`） | 入る（`FTile` の `operator<<`） |
| 神跡実例 | `FWorldGenResult::Landmarks`（`TArray<FLandmarkInstance>`：`DefId`・`Tiles`・`RewardSkills`） | 入る（`XWWorldSave.cpp` の `GenResult.Landmarks`） |
| 各神跡のアンカー | `FWorldGenResult::LandmarkTiles` | 入る（`GenResult.LandmarkTiles`） |
| 回春泉に触れたか | `FPerson::bLandmarkRecovery` | 入る（`FPerson` の `operator<<`） |
| 誰が探り終えたか | 探索点（探索系統） | 探索系統側で保存 |
| パラメータ | `FXWWorld::LandmarkParams`（`FLandmarkParams`） | 入らない（`Params.csv` から） |

ターンごとの独自処理はない（回復は戦闘の毎ターン処理の中で行う）。

## 文字表

`Content/XW/Text/zh-Hans/` と `Content/XW/Text/ja/` の両方に同じキーがある。

| ファイル | キー | 内容 |
| --- | --- | --- |
| `Data.csv` | `NaturalWonders.<Id>.Name` | 神跡の名前（38 行） |
| `Data.csv` | `NaturalWonders.<Id>.EffectText` | 効果の一文（38 行） |
| `Enums.csv` | `Enum.ELandmarkClass.*` | 類の名前 |
| `Enums.csv` | `Enum.ELandmarkSite.*` | 置き場所の条件 |
| `Enums.csv` | `Enum.ELandmarkReward.*` | 報酬の形 |
| `Enums.csv` | `Enum.ELandmarkEffect.*` | 組み込んだ効果の名前 |

各座一文の周辺説明 `NaturalWonders.<Id>.Nearby` はまだない（画面側は類ごとの仮文）。

## 画面

| 画面 | 参照 | 神跡との関わり |
| --- | --- | --- |
| 探索点と神跡 | `DocsJA/ui.md` の「探索点と神跡（探索点与神迹）」行 | 自国が知る神跡の一覧、類の札、守り手の強弱、宝（攻略前は類ごとの噂だけ） |
| タイル小カード | `DocsJA/ui.md` の「タイル小カード（地块）」行 | 神跡マスに名前・類・マス数・働けない旨 |
| 大事カード | `DocsJA/ui.md` の「大事カード（大事弹卡）」行 | 神跡を攻略したときの「宝の開示」 |
| 勅令書 | `DocsJA/ui.md` の「勅令書（谕令单）」行 | 討伐隊の派遣（地図で目標を選ぶ） |
| 地図の 3D 表示 | 美術カード `ART.MapModels` | 神跡のランドマーク模型 |
