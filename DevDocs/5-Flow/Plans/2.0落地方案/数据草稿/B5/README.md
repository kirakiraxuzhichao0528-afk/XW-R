# B5 数据草稿

> 2026-11-08，会话 2（经济与城建）写。依据：[B5 方案](../../B5.md)、[汇总](../../汇总.md)第四节（B5 四条都按推荐）、[世界构造](../../../方案草稿/世界模拟/世界构造.md)第九节、[内容-星位清单](../../../方案草稿/世界模拟/内容-星位清单.md)第六节、[D7-8](../../../方案草稿/虚无之前2.0-D7-8-灾害.md)第五节、[D7-9](../../../方案草稿/虚无之前2.0-D7-9-城建与神特色.md)第三节；名字照[名词矫正 B 批](../../../方案草稿/名词矫正/B.md)（用户 11-07 定，分歧全按推荐）。
> 只是草稿：没改 `Content/`、`Source/`。轮到 B5 那一棒时，把这里的行搬进对应的表、改读表代码。数都是占位，B10 用模型核（`C0-20`）。

## 一、文件和它替换的表

| 文件 | 对 `Content/XW/Data/` 的哪张表 | 怎么用 |
| --- | --- | --- |
| `Buildings.csv` | `Buildings.csv` | **整张替换**：35 行 = 王座 + 34 栋 |
| `Improvements.csv` | `Improvements.csv` | **整张替换**：9 种，行序重排（改良 id 是表序，存档 +1） |
| `ModifierEffects-add.csv` | `ModifierEffects.csv` | **追加** 13 个词；另把 `EnvoyErrandPct` 的 Scope 由 City 改 Civ |
| `Params-B5.csv` | `Params.csv` | 按「加」「删」两段改行 |
| `MoraleTiers.csv` | `MoraleTiers.csv` | **整张替换**：七档 → 五档 |
| `ErrandKinds-B5.csv` | `ErrandKinds.csv` | 加 3 行（`TileWork`、`Trade`、`Relocate`）、删 3 行（`TileWork1~3`）；`Specialist` 只改名字 |
| `Projects.csv` | `Projects.csv` | 只换两列（行的内容 B6 改） |
| `Text-zh.csv` | `Text/zh-Hans/Data.csv`、`Enums.csv` | 楼、线、改良、效果、差事、民心档的中文名；键只用字母数字点下划线；日语表定稿后统一补（AGENTS 第五节例外） |

## 二、表的约定

| 项 | 约定 |
| --- | --- |
| 一行一级 | `Line` 是功能线，`Level` 是第几级；一座城一条线只占一格，原地升级；**升级时整行换成下一级那一行**（每行写的是到这一级的全部效果，不和低级相加，见第五节第 1 条） |
| 要几人 | `MinPop`：二级 10、三级 20（世界构造第九节「高级楼要人数」），建和升级时现算城里人数，不另存 |
| 工作位 | `WorkerSlots` 是这一格最多几人（D3 的 `SpecialistSlots` 改名）；`WorkerYields` 是每个在楼里工作的人加的产出（D3-4 已有这一列） |
| 只在某城 | `Only`：`Capital` 首都、`FiefSeat` 封地主城 |
| 位置条件 | `Placement` 写法同改良表；船坞 `Sea \| Lake`；火山瞭望塔 `WithinFeature:Volcano`（**新条件**，半径读 `Placement.WithinFeatureRadius` = 3） |
| 神性 | 原来的信仰和神性按 1:1 相加（D4-9）；原区域的基础产出加到这条线第一级（例：先祖石碑神性 9 = 信仰 4 + 神性 4 + 圣地 1） |
| 改良 | 资源对得上就不看地形（现状），所以矿场写「丘陵 + 全部矿和石」就等于「丘陵或有矿、石」；`Tier` 删（一个价）；新列 `Mitigation`（减灾，只能用 Tile 范围的词）、`NoWorker`（堤坝、水渠：不要人、不出产、占一格） |

## 三、哪些要改读表代码

| 表 | 新列或变化 | 读表代码 |
| --- | --- | --- |
| 楼 | 加 `Line`、`Level`、`MinPop`、`WorkerSlots`、`Placement`、`Only`；删 `District`、`Prerequisite`、`Slot`、`SlotFor` | `Entity/BuildingTypes.cpp`（读表、`FBuildingDef`）；`World/BuildingModifiers.cpp`（解析 `Effects`，不变）；新加按线查级的函数（例 `XWBuildings::FindLevel(Line, Level)`） |
| 改良 | 删 `Tier`；加 `Mitigation`、`NoWorker` | `World/ImprovementContent.cpp`（`Required` 列表、`FImprovementDef`）；`World/Improving.cpp` 的 `GetGoldCost`、`GetTileWorkKind` |
| 效果 | 13 个新词；`EnvoyErrandPct` 改 Civ | `World/Modifiers.cpp` 读表照旧；新词要有读者（灾害、打造、王的尊敬、观星），没有读者的词落地时先登记 |
| 参数 | `District.ImprovementGold`、`CityCenter.BaseYields`、`Placement.WithinFeatureRadius`、`PersonMovement.Yearly*`、`Relocation.*` | `FDistrictParams`（`Entity/DistrictTypes.h`）、`FPersonMovementParams`（`Entity/SequenceTable.h`）、新的 `FRelocationParams`；`Core/XWParams.cpp` 登记字段（参数表缺行、多行都报错） |
| 民心 | 5 行 | `World/Serenity.cpp` 读表；`ESerenityLevel`（`World/Serenity.h`）删 `Serene`、`Fearful` |
| 差事 | `TileWork` 一种 | `World/Errands.cpp` 读表照旧；`World/Improving.cpp` 的 `GetTileWorkKind`、`IsTileWorkKind` |
| 项目 | `Line`、`Level` 换 `District`、`RequiredBuilding` | `World/Projects.cpp` |
| 星位 | 新的解锁标签（第四节） | `Progress/ProgressContent.cpp`；星不存在时读表报错，所以星要先建（星位那一步） |

## 四、引用了还不存在的东西

| 引用 | 在哪 | 谁建 |
| --- | --- | --- |
| `Unlock.Gunpowder`（科 8）、`Unlock.Printing`（科 9）、`Unlock.CoalAndSteam`（科 10）、`Unlock.Exchange`（科 12）、`Unlock.ForbiddenSky`（禁 4） | 炮台、火枪营、印刷馆、蒸汽锻炉、交易所、观星塔 | 星位清单第一节的新星；星 Id 是我起的占位 |
| `Unlock.LeafSeeking`（信徒 · 探查落叶之地）、`Unlock.SummonLeaf`（主教 · 招叶） | 寻叶所、招叶坛 | 星位清单第三节，B6 |
| `Unlock.TBD` | 储粮塔、蒸汽船坞、大竞技场、大剧院、火山瞭望塔 | 第五节第 2 条 |
| 火灾、地震、火山三种灾害 | 林场的 `FireSpreadBlock`、`FireChancePct`；测震塔、火山瞭望塔 | 总表还没写在哪一步建（B5 方案第五节）；词先登记，读者等灾害 |
| `KingRespectPerYear` 的读者 | 歌者舞台、大剧院 | B7（正统性 = 本国人对王尊敬的平均） |
| `MythicCraft` 的读者 | 蒸汽锻炉 | 打造那边，和禁 2 一起判 |
| `OuterGodOmenYears` 的读者 | 观星塔 | B9（外神降临） |
| 衙门 | 不在这张表 | B7 往同一张楼表加行（每机构一条线） |

## 五、还没定的分叉（大的不自己定）

| # | 分叉 | 草稿怎么写的 | 另一种 | 谁定 |
| --- | --- | --- | --- | --- |
| 1 | 升级以后低级的效果还在不在 | **整行换**：每级一行写全，代码一格只查一行 | 低级效果留着、高级只写多出来的（和现在两栋楼并存时一样） | 用户；整行换代码简单，数也好核 |
| 2 | 四条短线的蒸汽楼（储粮塔、蒸汽船坞、大竞技场、大剧院）和火山瞭望塔挂哪颗星 | `Unlock.TBD` | 储粮塔、蒸汽船坞挂科 10 · 科 11；大竞技场、大剧院挂科 12；火山瞭望塔挂 D7-9 写的「科技 · 术式」 | 星位那一步 |
| 3 | 四条短线蒸汽楼的效果 | 按同线放大写的占位（储粮塔加旱灾存粮、蒸汽船坞加金和一条商路、大竞技场加安宁、大剧院加王的尊敬） | 星位清单第六节第 4 条说「出装备清单前补」 | 用户；出装备清单时 |
| 4 | 平时一年的路程，会飞的人多不多走 | 没写（`FlyingBonus` 只留给战斗） | 天使以上平时也多走几格 | 用户；会话 5（移动） |
| 5 | 城心的基础产出（原区域表 `CityCenter` 金 2）放哪 | `Params` 加 `CityCenter.BaseYields` | 写进王座那一行（只有首都有） | 我提议参数；王座只在首都，放王座会让分城少 2 金 |
| 6 | 改良表三列死列（`PowerOutput`、`RequiresWater`、`MountainPass`，没有行在用） | 照现状留着 | B5 改读表时一起删 | 落地那一棒（`C0-10` 只管行序，不管列） |
| 7 | 理性之叶线三栋的效果 | 用现有的词占位：寻叶所 `FallenLeafPieces 1`（原「观星者」）、隐修院 `CondensePieces 1`（原「天穹之眼」） | 「林中秘语」凝固少 3 回合挪到招叶坛还是隐修院 | B6 |
| 8 | `Projects.csv` 的祭祀 | 换列后 `Sacrifice` 变成「神性换神性」，没意义 | — | 世界构造第十节已定删；B6 删（若 B6 在 B5 之后，B5 换列时可以先删这一行） |

## 六、数都是占位

| 项 | 来路 |
| --- | --- |
| 一级楼 | 现有 `Buildings.csv`（D3 改过）+ 区域基础产出，信仰 1:1 并神性 |
| 二级、三级 | 一级的数加上原来那栋楼的数（整行换，所以写的是合计） |
| 新楼（蒸汽、减灾、观星塔） | 我按同线放大写的，造价 300 ~ 400，维护 2 ~ 3 |
| 一年路程 4 ~ 20 格 | 世界构造第九节第 1 问；八档敏捷分界是我分的 |
| 民心五档分界 | B5 方案 B5-9；倍率两档取中 |
