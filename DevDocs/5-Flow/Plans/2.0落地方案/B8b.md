# B8b：三种新灾害（火山、地震、火灾）

> 依据：[D7-8 灾害](../方案草稿/虚无之前2.0-D7-8-灾害.md)（用户 2026-11-06 定：五种灾害、第三节损失和加成、只死凡人、小大两档约 1/5、凶兆留、第五节减灾）；[世界构造](../方案草稿/世界模拟/世界构造.md)第九节（减灾的楼和改良）、第十四节第二轮（克图格亚火山、伊格火灾、哈斯塔地震减半）；主会话 2026-11-08 定（B5 收尾时由系统梳理 2 写这份、不改代码，用户一次定了再排人）。只写方案，没改代码。代码位置都 grep 核过（2026-11-08，B5 做完以后的代码）。数值全是占位：供需账落地前统一算（用户 11-05 定）。

## 一、参考（`C0-18`）

| 参考 | 查到什么 | 借什么 | 不照搬什么 |
| --- | --- | --- | --- |
| [文明6 风云变幻 civilopedia · 环境效应](https://www.civilopedia.net/gathering-storm/concepts/environmental_effects)、[火山地貌](https://civilopedia.net/gathering-storm/features/feature_volcano) | 活跃的火山才会喷发；喷发波及周围一格（灾害强度高时两格），毁改良、可能拿掉地貌与加成资源；挨着的城心可能掉人口；受波及的格有几率之后多粮多产。森林火灾第二、三回合可能蔓延到相邻的树林、雨林 | 活跃 → 喷发两段、小一格大两格、喷后肥地、火会蔓延 | 「强度设置」：本作用小大两档掷出来；回合数：本作一回合一年 |
| [Civilization Wiki · 火山喷发（Civ6）](https://civilization.fandom.com/wiki/Volcanic_eruption_(Civ6)) | 同上，补充：喷发后的格按几率加粮、加生产 | 喷后肥地按几率 | — |
| 地震 | 文明6 没有地震（D7-8 第一节已查）；现实里伤亡集中在老旧建筑，预警能争取避险时间（[AXA 研究 · 地震预警](https://www.axa-research.org/en/videos/earthquakes)） | 测震塔给「提前一年知道」与「死的人减半」；损失落在楼上 | 现实的震级、烈度模型 |
| 张衡地动仪（一般知识，未查证） | 测远方地震的方向 | 测震塔的名字与「预警」这个作用 | — |
| 现有代码 | 洪水、旱灾、凶兆、编年史「天灾」、报灾与请赈济、`DisasterDamagePct.Flood`、`XWDisasters::IsGuarded`（B5-10） | 判定、凶兆、呈报、减灾全套沿用 | — |

## 二、这一步做完是什么样

| 能看到 | 说明 |
| --- | --- |
| 火山会冒烟、会喷 | 火山先「活跃」一年（回合报告、地图冒烟），再按几率喷发：周围的改良被毁、挨着的城死凡人；喷过的格变火山土，长期多粮多产，偶尔露出地热裂隙 |
| 板块交界的城会地震 | 突发；城里的改良和楼有几率被毁、死凡人、人心恐惧；之后几年矿场多一份生产 |
| 林地、草原会起火 | 烧掉树林或草地、上面的改良被毁，大火当年蔓延到相邻的林地；烧过的地几年里有人耕多粮 |
| 减灾起作用 | 林场：两格内火不蔓延、起火几率减半；测震塔：提前一年进回合报告、死的人减半；火山瞭望塔：活跃期提前进报告、喷发死的人减半；克图格亚 / 伊格 / 哈斯塔的国火山 / 火灾 / 地震损失减半 |
| 小大两档 | 掷中再掷一次，约五分之一是大的 |

最终效果里还没有的：灾害的地图特效（等美术升级）；「瞒灾」「运银被截留」走 B7 的事由与差事。

## 三、现状（代码，2026-11-08）

| 项 | 现在 | 位置 |
| --- | --- | --- |
| 灾害种类 | 只有洪水、旱灾（瘟疫 D4-1 删） | `World/Disasters.h` `EDisasterKind`；`Content/XW/Data/Disasters.csv` 两行 |
| 板块距离 | 地图生成里有（`FMapGenContext::BoundaryProximity`，0 ~ 1；`Convergence` 碰撞 / 张裂），生成完就丢了，地块上没有 | `MapGen/MapGenContext.h`、`Passes/PlateTectonicsPass.cpp` |
| 火山、火山土、地热裂隙 | 地貌枚举都有（`Volcano`、`VolcanicSoil`、`GeothermalFissure`） | `World/TileTypes.h` |
| `FTile` | 刻意不加宽（注释：一万多份） | `World/TileTypes.h` |
| 减灾效果词 | 已登记、没人读：`QuakeWarningTurns`、`QuakeDeathPct`、`VolcanoWarningTurns`、`VolcanoDeathPct`（城），`FireSpreadBlock`、`FireChancePct`（格，林场的 `Mitigation`），`DisasterDamagePct.Quake / Volcano / Fire`（城） | `ModifierEffects.csv`；楼表测震塔、火山瞭望塔；改良表林场 |
| 地形特色减半 | `Pathways.csv` 的 `DisasterHalf` 只认 `EDisasterKind`，哈斯塔、克图格亚、伊格那格空着 | `Entity/GodContent.cpp` |
| 死人 | `FXWWorld::KillPerson(Person, Slayer, Cause)`，死因是 `FName` | `World/XWWorld.h` |
| 编年史「天灾」 | `Count` = 种类（0 洪水 · 1 旱灾；2、3 原来是轻疫、重疫，D4 删了） | `World/Chronicle.h` |

## 四、小步

| 小步 | 做什么 | 改哪里 | 依据 |
| --- | --- | --- | --- |
| B8b-1 | **板块距离留到地图上**：地图生成把 `BoundaryProximity` 量化成 0 ~ 255 存进 `FWorldMap` 旁边一张表（不加宽 `FTile`），进存档 | `MapGen/MapGenerator.cpp`（写）、`World/WorldMap.*`（存、读 `GetPlateProximity`）、存档 +1 | D7-8 第六节「板块距离要加字段」 |
| B8b-2 | **三种灾害的条件**：枚举往后加 `Volcano`、`Quake`、`Fire`，`Disasters.csv` 加三行（几率、凶兆）。火山：领土两格内有火山格（按火山掷，不按城掷：一座火山一年一次）；地震：城心的板块距离 ≥ `Disaster.QuakeMinProximity`；火灾：领土里有树林、雨林或草原 | `World/Disasters.*`、`Disasters.csv`、`Params.csv` 的 Disaster 段 | D7-8 第二节 |
| B8b-3 | **小大两档**：掷中再掷一次，`Disaster.MajorChance`（0.2）是大的；凶兆小 −2、大 −5 | 同上；`Disasters.csv` 加 `MajorOmen` 列 | D7-8 第三节共同规则 |
| B8b-4 | **火山**：活跃一年（`FWorldDisasters` 记哪座火山活跃到哪一年，回合报告、地图冒烟）→ 下一年按几率喷发。小：周围一格改良被毁、站在上面的人受伤；挨着的城死 `VolcanoDeaths` 个凡人；大：两格、楼可能被毁（见第七节问题 1）。喷后：受波及的陆地格按几率变火山土（`VolcanicSoil`），`GeothermalFissureChance` 露出地热裂隙；地貌变了刷地图 | `World/Disasters.cpp`、`World/WorldMap`（`SetFeature` 已有）、渲染刷新 | D7-8 第三节火山行 |
| B8b-5 | **地震**：突发。小：城里改良各 `QuakePillageChance` 被毁、楼有几率被毁（同问题 1）、死几个凡人、同城人恐惧 +；大：城墙线降一级、死很多人、恐惧更多。之后 `QuakeOreYears` 年矿场生产 +（「矿藏露出」，效果来源「灾害」，同沃土的写法）；有几率露出地热裂隙 | 同上 | D7-8 第三节地震行 |
| B8b-6 | **火灾**：小：烧一格树林 / 雨林 / 草原（树林、雨林烧成空地），上面的改良被毁、死几个凡人；大：当年蔓延到相邻的林地、草原一圈（一回合一年，「几回合才灭」并成当年蔓延一次）。烧过的格 `BurntYears` 年有人耕粮食 +（同沃土）；林地不再生（第七节问题 3） | 同上 | D7-8 第三节火灾行 |
| B8b-7 | **只死凡人**：挑城里的凡人（序列凡人），按市民序从后往前，死因 `Disaster`；理性照常回流（`C0-01`）；同城的人心境恐惧 + `Disaster.TerrorPerDeath` | `World/Disasters.cpp` 调 `KillPerson` | 用户 11-06 定 |
| B8b-8 | **减灾读者**：测震塔 `QuakeWarningTurns`：地震提前一年掷、进回合报告「明年恐有地震」，`QuakeDeathPct` 死的人 × (1 + %)；火山瞭望塔 `VolcanoWarningTurns`：活跃提前一年进报告，`VolcanoDeathPct` 同；林场 `FireSpreadBlock`：两格内（数 = 护几格，走 `XWDisasters::IsGuarded` 同一套）大火不蔓延，`FireChancePct`：两格内起火几率减半；`DisasterDamagePct.Volcano / Quake / Fire`：毁改良几率、死的人一起乘；`Pathways.csv` 填 `DisasterHalf`（克图格亚 Volcano、伊格 Fire、哈斯塔 Quake），`DisasterHalf` 改成可写多种 | `World/Disasters.cpp`、`Entity/GodContent.cpp`、`Pathways.csv` | 世界构造第九节、第十四节第二轮；B5 登记的效果词 |
| B8b-9 | **呈报与编年史**：「天灾」`Count` 2 火山 · 3 地震 · 4 火灾（原轻疫、重疫的文字键换掉），`Amount` 估赈济；报灾、请赈济、异象照现在的走；城主排产与派人修照 B5-10 的 `MitigationBonus` 加：会喷的城估火山瞭望塔、会震的城估测震塔、会烧的城林场 | `World/Chronicle.h`、`World/Memorials.cpp`（读 Count 的地方）、`World/Rules.cpp`、文字表 | D7-8 第四节 |
| B8b-10 | **画面与面板需求**（只写进卡）：火山冒烟、喷发、焦土、地震裂地、火的地图特效（美术升级时）；城面板写在闹什么、前兆 | 灾害卡、美术卡 | — |

大步末长跑：按 `C0-21` 和别的步合一局，看五种灾害各发生几次、死了多少凡人、楼毁了几栋、火山土与地热裂隙多了几格；要用户点头。几率先进 `Scripts/econ/model_world.py` 算出预期（`C0-20`）。

## 五、状态流（`C0-19`）

| 动什么 | 现在谁读 | 断什么 / 改什么 | 谁接替 |
| --- | --- | --- | --- |
| 地图多一张板块距离表 | 没人 | 存档 +1；旧档读回来全是 0（不会地震） | 地图卡 |
| `EDisasterKind` 往后加三种 | 灾害、呈报（`Count`）、凶兆的年份数组（`FCivDisasterOmens::Year[Num]`） | 凶兆数组变长：存档跟着 +1；`Count` 2、3 的旧文字（轻疫、重疫）换掉 | 呈报卡 |
| 火山活跃、地震预警 | 新 | `FWorldDisasters` 加两个小表（火山 → 活跃到哪一年；城 → 预警的地震哪一年来） | 灾害卡 |
| 地貌被灾害改（火山土、地热裂隙、烧成空地） | 产出、改良能不能建、渲染、寻路（树林 2 → 空地 1） | 地图只许地图生成、地块经营改（`C0-11`）：灾害改地貌要在 `C0-11` 登记破例（同洪水把改良标成被破坏） | 开发约束、灾害卡 |
| 楼被毁（问题 1） | 产出、楼的效果、工作位、规则兜底估楼 | 甲：降一级 → 效果、工作位跟着变，在里面的人超出工作位的出来；乙：加「损坏」状态 → 楼格存档多一位、修复流程要新做 | 建筑卡 |
| 死凡人 | 人口、家族、关系网络、理性池 | 走 `KillPerson`，和饿死一样 | — |
| 随机流「灾害」 | 判定 | 掷的次数变了：长跑基线重记 | B10 |

## 六、性能（第 1000 回合、峰值约 1100 人）

每年每城每种掷一次（火山按火山）：约 100 城 × 3 + 火山数，O(领土格) 的条件判断；蔓延只在大火发生时扫一圈。和现在的洪水、旱灾同量级，远小于每年的派工。

## 七、要用户定的

| # | 问题 | 甲（推荐） | 乙 |
| --- | --- | --- | --- |
| 1 | 地震、大火山「楼被毁」怎么算 | 降一级（一级的拆掉）：不加新状态，重建就是照常升级；在里面的人超出工作位的出来 | 加「损坏」：效果停、派人修（像改良），楼格多一个状态、修楼的流程要新做 |
| 2 | 小大两档要不要也给洪水、旱灾 | 给：大洪水整条河、死几个凡人，沃土 +更多更久；大旱两倍长、农田牧场被毁（D7-8 第三节） | 不给：只新三种分两档，洪水旱灾照现在 |
| 3 | 烧掉的树林会不会长回来 | 不长（地图只在生成时定地貌，长回来要每年扫一遍） | 若干年后长回树林（文明6 的再生），每年扫一遍烧过的格 |
| 4 | 测震塔的「提前」 | 提前一年把地震掷出来、进回合报告，来年照样发生，玩家能提前把人搬走、备粮（没有别的作用） | 预警不提前，只把死的人减半 |
| 5 | 新加场景（火山、地震、火灾各一段，并进 `l7c-1-灾害`） | 加 | 不加，只看长跑 |

## 八、改动图（2026-11-08 读代码）

| 小步 | 文件 | 函数 / 段 | 改什么 |
| --- | --- | --- | --- |
| B8b-1 | `MapGen/MapGenerator.cpp`、`World/WorldMap.h/.cpp`、`World/XWWorldSave.cpp` | 生成收尾、`FWorldMap` 序列化 | 加 `PlateProximity`（`TArray<uint8>`）与读函数；存档版本 +1 |
| B8b-2 ~ 7 | `World/Disasters.h/.cpp` | `EDisasterKind`、`IsEligible`、`Strike`、`TickTurn`、`ProvideDisasters`、`FWorldDisasters` | 三种的条件、两档、效果、死人、火山活跃与地震预警；矿藏露出、焦土加粮走提供方（同沃土） |
| B8b-2 | `Content/XW/Data/Disasters.csv`、`Params.csv` | Disaster 段 | 三行；新参数（`MajorChance`、`QuakeMinProximity`、`VolcanoDeaths`、`QuakePillageChance`、`QuakeOreYears`、`BurntYears`、`TerrorPerDeath`、`GeothermalFissureChance`……） |
| B8b-8 | `Entity/GodContent.cpp`、`Entity/GodTypes.h`、`Pathways.csv` | `DisasterHalf` | 改成可写多种；填三位神 |
| B8b-9 | `World/Chronicle.h`、`World/Memorials.cpp`、`World/Rules.cpp`、文字表 zh / ja | 「天灾」的 `Count`、报灾措辞、排产估分 | 三种的措辞；城主估测震塔、火山瞭望塔、林场 |
| 卡 | 灾害、地图、建筑、地块经营、开发约束（`C0-11` 破例） | 规则、存档字段、呈现需求 | 改成现状 |

## 九、用户的答复（2026-11-08）

| # | 定了什么 |
| --- | --- |
| 1 | 甲：地震、大火山毁楼按降一级算（一级的拆掉），重建就是照常升级；超出工作位的人出来 |
| 2 | 甲：洪水、旱灾也分小大两档（大洪水整条河、死几个凡人；大旱两倍长、农田牧场被毁） |
| 3 | 甲：烧掉的树林不长回来 |
| 4 | **乙：测震塔不提前预警，只让地震死的人减半**（第二节「提前一年进回合报告」那句作废，`Quake` 预警的状态与报告不做） |
| 5 | 甲：三种灾害各加一段场景，并进 `l7c-1-灾害` |
