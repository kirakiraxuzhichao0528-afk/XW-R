# B2 数据草稿：大地

> 2026-11-08 会话 5 写。依据：[B2 方案](../../B2.md)、[世界构造](../../../方案草稿/世界模拟/世界构造.md)第六节与「第 2 层优化」、第十节「安抚物怎么得到」、第十四节「神的差异第二轮」；[名词矫正 J](../../../方案草稿/名词矫正/J.md)（堕天使）。数全是占位，落地前进 `Scripts/econ/model_world.py`（`C0-20`）。没改 `Source/`、`Content/`。

## 一、每个文件替换或扩展哪张表

| 文件 | 对哪张表 | 怎么用 | 要不要改读表代码 | 小步 |
| --- | --- | --- | --- | --- |
| `Pathways.csv` | 扩展 `Content/XW/Data/Pathways.csv` | 新列接在 `Divinity` 后面，一位神一行 | **要**：`Entity/GodContent.cpp` 读途径表那段加 7 列（地形、地貌、起伏三列都按 `|` 拆成 Id 并校验）；`FPathwayDef` 加字段 | B2-10 |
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

## 三、没定的分叉（大的没自己定）

| # | 分叉 | 牵动 | 我的倾向 |
| --- | --- | --- | --- |
| 1 | **克苏鲁「在深海走路不减速」**：现在深海对所有人都走不了（`bWaterPassable` 关，近海涉水只到海岸）。是让克苏鲁的人能下深海走（只限挨着本国海岸那一圈），还是只管建楼、不管走路 | `MovementRules`、寻路、出征能不能走海路 | 只限本国海岸外一圈能走，再远不行 |
| 2 | 堕天使是一种还是按神迹分外观（数值同一档） | 美术多几套模型；表多几行 | 先一种，美术升级时再分 |
| 3 | 落叶之地在地图上**留多久**：每年落 6 处、没人挖就一直堆着，还是设上限（草稿 36 处，满了撤最早那处） | 宝图（B6）指向的那处可能被撤；存档 | 设上限 |
| 4 | **哈斯塔在山上**：山脉对谁都走不了、也不可工作。给哈斯塔的人放开（能走、能工作、能建），寻路要按国分「山能不能走」 | `IsPassable` 按人；别国追击哈斯塔的人进山追不上 | 放开，只放开本国领土里的山 |
| 5 | 伊塔库亚「冰上的建筑」：冰（`Ice`）是水上的地貌，雪原现在别人能不能建楼**没核**（B5 楼表定） | `HomeBuildSites.csv` 雪原那一行可能多余 | 等 B5 楼表定了再删或留 |
| 6 | 地形特色的产出 +1 用效果骨架：条件「主信」有（`Faith`）、「地形」「地貌」有，**「起伏」没有**（哈斯塔的山要用），要新加一个条件 `Elevation` | `Modifiers.cpp` 加一个条件登记 | 加 |
| 7 | 地图生成参数放哪：照现在留在 `FMapGenParams` 结构里（编辑器能调），还是挪进数据表 | 「能数据驱动就数据驱动」 | 留结构里（地图生成有自己的参数面板） |
| 8 | 每年落叶从第几年起：草稿第 1 年；开局 5 个候选城址只亮半径 3，前几年反正没人看得到 | 前期安抚物来路 | 第 1 年 |

## 四、文字

| 键 | 说明 |
| --- | --- |
| `Monsters.Monster.FallenAngel.Name` | 堕天使（J 批已定） |
| `ExploreTemplates.Wonder.Fallen.Name` | 带占位 `{Wonder}`：现有模板名是静态的，读这个键的地方要按 `XWText::Fmt` 填神迹名 |
| `Explore.Wonder.Danger / Won / Lost` | 入口提示、打赢、打输 |
| `HomeLook.<Look>.Name` | 六套画面的名字（只给美术卡、图鉴用） |
| `Pathways.Path.<Id>.HomeText` | 一句话说明地形特色（神谱面板） |
