# B2 数据草稿：大地

> 2026-11-08 会话 5 写。依据：[B2 方案](../../B2.md)、[世界构造](../../../方案草稿/世界模拟/世界构造.md)第六节与「第 2 层优化」、第十节「安抚物怎么得到」、第十四节「神的差异第二轮」；[名词矫正 J](../../../方案草稿/名词矫正/J.md)（堕天使）。数全是占位，落地前进 `Scripts/econ/model_world.py`（`C0-20`）。没改 `Source/`、`Content/`。

## 一、每个文件替换或扩展哪张表

| 文件 | 对哪张表 | 怎么用 | 要不要改读表代码 | 小步 |
| --- | --- | --- | --- | --- |
| `Pathways.csv` | 扩展 `Content/XW/Data/Pathways.csv` | 新列接在 `Divinity` 后面，一位神一行 | **要**：`Entity/GodContent.cpp` 读途径表那段加 8 列（地形、地貌、起伏、`WalkOn` 四列都按 `|` 拆成 Id 并校验；`WalkScope` 只认 `EnterFromOwn`、`OwnTerritory`）；`FPathwayDef` 加字段；走法见第三节第 1、4 条 | B2-10 |
| `HomeBuildSites.csv` | 新表 | 各神的人能在别人建不了的地形上建什么、画面用哪套 | **要**：新读表；B5 的「一格一栋」建楼检查读它 | B2-14（规则在 B5） |
| `Monsters.csv` | 改 `Monsters.csv` | 删守卫 8 行，加堕天使 1 行（`Habitat` 用现有的 `Guardian`） | **要**：`World/Monsters.cpp` 的 `Load` 里 `Tier` 只许 1 ~ 4，放到 5；`LuxurySet` 空着行不行没核 | B2-6 |
| `ExploreTemplates.csv` | 改 `ExploreTemplates.csv` | 神迹 10 行换成 1 行通用 `Wonder.Fallen`（`Match` = `Any`） | **要**：`World/ExplorationContent.cpp` 按 `Match` 找模板那里认 `Any`；章节表、选择表里神迹那些行删 | B2-6 |
| `RewardPools.csv` | 改 `RewardPools.csv` 神迹 4 行 | 换成两行：两条 A 或一条 S | **要**：加一列 `Grade`（`World/Errands.cpp` 读奖池那段）；`World/Exploration.cpp` 的 `DrawRewards` 按 `Grade` 发图纸 | B2-8 |
| `LeafRings.csv` | 新表 | 每年落叶按离树几格分圈：权重、难度 | **要**：新读表（放 `World/Exploration.cpp` 的 `LoadLeafKinds` 旁边） | B2-5 |
| `NestTiers.csv` | 改 `NestTiers.csv` | 只改 `FromYear` | 不用 | B2-9 |
| `Params.csv` | 改 `Params.csv` | 加、删、改名几行（草稿多一列 `Op`） | **要**：`FExplorationParams`、`FFallenLeafParams`、`FMonsterParams` 字段跟着加删改名；新段 `Pathway`、`Wonder` | B2-5、B2-9、B2-7、B2-11、B2-13 |
| `MapGenParams.csv` | 不是数据表：`FMapGenParams` 的默认值和编辑器参数面板 | 改陆地比例，加树根、隐藏带子几个字段 | **要**：`MapGenTypes.h` 加字段、`MapGenParamTable.cpp` 加面板行；`XWMapRenderer.h` 的 `TargetLandRatio` 默认值同改 | B2-1、B2-3、B2-7 |
| `Text-zh.csv` | 进 `Content/XW/Text/zh-Hans/` 的 `Data.csv`、`Explore.csv` | 键,文字 | 新键要在代码里有人读；只写中文（ja 照「占位先只写中文」的例外，定稿后统一翻） | 全部 |

## 二、几处我算的数

| 数 | 怎么来的 |
| --- | --- |
| 堕天使血 5400 | 天使门槛 1500 + 三位主教各约 1300（`Sequences.csv` 主教门槛 800、凝聚天花板 1800 取中）；目标「一位天使带三位主教大概能赢」。四维 48 / 52 / 44 / 40 是拍的：人在天使阶的四维实际多大**没核** |
| 落叶五圈 | 80 × 52、陆地一半、树在正中：五圈陆地约 60 / 171 / 396 / 950 / 500 格；权重 4 / 3 / 2 / 1.5 / 1，一年 6 处约落 0.4 / 0.9 / 1.4 / 2.5 / 0.8 处，最里一圈每格的机会是最外圈的 4 倍；相邻两圈比值 1.33 ~ 1.5 |
| 巢穴 | 原来第 20 回合（5 年）放第一批、每 2.5 年补一个；改成第 15 年、每 8 年。`NestTiers` 原来 20 年到顶，改成 400 年到顶（蒸汽约第 400 年） |
| 隐藏带子 | 9 行 × 80 列；一片战场半径 3（37 格）、间隔 2 格深渊，横着一排放得下 8 片，够同时打几场神迹战和神战 |

## 三、分叉与定论

> 2026-11-08 都定了：第 1、3、4 条用户定（[汇总-数据草稿](../../汇总-数据草稿.md)第二、三节；第 1 条改了，第 3、4 条照甲），第 2、5 ~ 8 条主会话按已定的决定定（同一份第一节）。草稿已照定论改。

| # | 分叉 | 定了 | 草稿怎么写 |
| --- | --- | --- | --- |
| 1 | 克苏鲁的人能不能下深海走 | **用户定（11-08 两次答复）：本国没点亮近海航行时，克苏鲁的人只能在本国领土里的水格走（深海也算）；点亮以后和别人一样从哪段海岸都能下、走多远都行，从海上上岸不限谁的领土**。`Pathways.csv` 克苏鲁一行 `WalkOn` = `Coast \| Ocean`、`WalkScope` = `OwnUntilAbility:CoastalWading`（星「航海」`Star.ShallowsSailor` 给的能力，原名近海航行）：没点亮时，踏进的水格要在本国领土里；点亮以后不限。用户 11-08 早又定：点亮航海后所有人都能在所有水格走、每格按平地，见汇总-数据草稿第三节「航海」。海上走路按平地（`HomeTerrains` = `Ocean`，原来那列 `HomeNeedOwnCoast` 删掉） |
| 2 | 堕天使一种还是按神迹分外观 | 先一种 | 不变 |
| 3 | 落叶之地设不设上限 | 照甲：设上限 36 处，满了撤最早那处 | 不变（`Params.csv` 的 `LeafMaxOnMap`） |
| 4 | 哈斯塔的人能不能上山 | 照甲：只放开本国领土里的山（能走、能工作、能建） | `Pathways.csv` 哈斯塔一行 `WalkOn` = `Mountains`、`WalkScope` = `OwnTerritory`；`HomeBuildSites.csv` 的 `Workable` 也只限本国领土 |
| 5 | 伊塔库亚冰上、雪原的建筑 | 等 B5 楼表定了再删或留 | 不变 |
| 6 | 「起伏」条件 | 效果骨架加 `Elevation` 条件 | 不变 |
| 7 | 地图生成参数放哪 | 留在 `FMapGenParams` | 不变 |
| 8 | 每年落叶从第几年起 | 第 1 年 | 不变 |

**落地时注意（第 1、4 条）**：`MovementRules.cpp` 的 `IsPassable` 只看一格、看不到领土。「从本国领土踏进去」「只限本国领土」要按步判断（照 `IsClimbStep` 那样传起点、终点），本国领土由 `FXWWorld::GetMovementParamsFor` 按 `FCityRegistry::GetTileOwner` 填进参数，或者寻路时回调。哈斯塔的人在本国山上，别国的人追不进去；克苏鲁的人能走海路出征、从别国海岸上岸。

## 四、文字

| 键 | 说明 |
| --- | --- |
| `Monsters.Monster.FallenAngel.Name` | 堕天使（J 批已定） |
| `ExploreTemplates.Wonder.Fallen.Name` | 带占位 `{Wonder}`：现有模板名是静态的，读这个键的地方要按 `XWText::Fmt` 填神迹名 |
| `Explore.Wonder.Danger / Won / Lost` | 入口提示、打赢、打输 |
| `HomeLook.<Look>.Name` | 六套画面的名字（只给美术卡、图鉴用） |
| `Pathways.Path.<Id>.HomeText` | 一句话说明地形特色（神谱面板） |
