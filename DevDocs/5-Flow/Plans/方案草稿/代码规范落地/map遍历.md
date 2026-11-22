# 代码规范落地 B5：map 遍历分类

规则见 `DevDocs/4-Engineering/代码规范.md` CS-10-01：遍历 `TMap` / `TSet` 只做与顺序无关的事（整数计数、整数求和、集合判断、按键各写各的）；有先后影响的（挑第一个、同分取先、按顺序改状态、发事件、写日志、浮点累加）先取键排序再遍历。各线把自己名下的遍历逐处分类追加到这里；改了不动结果的当场照规范改，改了会动结果的不改、转 C5。每条线一节，表头统一为「文件:行 | 遍历什么 | 安全/有序 | 做法」。


## 系统梳理 1（COURT、STORY、外壳；2026-11-23，B1 拆分后的行号）

找法同上：全 Source 里声明成 `TMap` / `TSet` 的名字，在自己名下的 XWCore 文件（含 B1 拆出的 `Memorials*`、`Edict*`）里找范围 for、`CreateIterator`、`GetKeys`、`.Array()`、`GenerateKeyArray`，名字同时也是 `TArray` 的逐个往回查声明（`C->People`、`Def->Self`、`Officials`、`Suspects`、`A.Kinds` 等都是 `TArray`，不算）。共 8 处。界面层（XW 模块）不在规则代码范围内，没列。

| 文件:行 | 遍历什么 | 安全/有序 | 做法 |
| --- | --- | --- | --- |
| `World/Alerts.cpp:118` | `Disasters.ActiveVolcanoes`（格 → 回合），城 3 格内有活火山就记一条警报、取碰到的第一座定位 | 有序（挑第一个） | 已改：先取键按格号排；只动警报定位的格（界面），规则层没人读警报 |
| `World/YearReport.cpp:84` | 同上，年报急报栏 | 有序（挑第一个，写进年报行的格） | 已改：同上；年报只给界面 |
| `World/YogAbilities.cpp:222` | 局部 `Votes`（神 → 票），挑票最多的神 | 安全（同票取句柄小的，全序） | 不改 |
| `World/YogAbilities.cpp:586` | 局部 `Skims`（钱从哪里流走 → 数额），逐条写进心声的秘密 | 有序（追加进列表的先后） | 已改：先取键按句柄排；`GetSecrets` 只有界面读 |
| `World/PlayerEvents.cpp:67` | 玩家事件表 `Defs()`，切语言时重填显示名 | 安全（按键各写各的） | 不改 |
| `World/PlayerEvents.cpp:204` | `Errands.Walks`（人 → 外出），有没有人正去救这一格 | 安全（存在判断） | 不改 |
| `World/EdictActions.cpp:830` | `Edicts.Civs`（国 → 敕令状态），按国定年号名 | 安全（按键各写各的） | 不改 |
| `World/MemorialsEvents.cpp:382` | `Memorials.Letters`（外交来书的键），别国撤回或过期的信作废、删键 | 安全（按键各写各的：只把对上的奏章标过期） | 不改 |

## 系统梳理 2（ECON、MapGen、外交；2026-11-23，B1 拆分后的行号）

找法：全 Source 里声明成 `TMap` / `TSet` 的名字，在自己名下 92 个文件里找范围 for、`CreateIterator`、`GetKeys`、`.Array()`，名字同时也是 `TArray` 的逐个往回查声明。共 20 处；注册表 `ForEach`（`TXWRegistry`，槽位序）和 `TArray` 不算。

| 文件:行 | 遍历什么 | 安全/有序 | 做法 |
| --- | --- | --- | --- |
| `Entity/BuildingTypes.cpp:81` | 读楼表时的局部 `Levels`（线 → 级），查级号连不连 | 有序（写报错） | 已改：先取键按名字排再查；只动报错先后，不动结果 |
| `Entity/CityRegistry.cpp:360` | 地图重排后城的 `WorkAssignments`，逐条改格号或删 | 安全（按键各写各的） | 不改 |
| `Entity/CityRegistry.cpp:368` | 重建 `TileToCity`（外层是注册表 `ForEach`，往 map 里按格加） | 安全（按键各写各的） | 不改 |
| `Entity/CityRegistry.cpp:382` | 划格时旧城的 `WorkAssignments`，删耕这一格的 | 安全（按值删） | 不改 |
| `MapGen/Passes/TerracePass.cpp:386` | 局部 `Change`（格 → 新台阶），查改了之后坡度够不够 | 安全（只判断，有一处不行就整体不行） | 不改 |
| `MapGen/Passes/TerracePass.cpp:396` | 同上 `Change`，写回台阶 | 安全（按键各写各的） | 不改 |
| `World/BuildingPosts.cpp:89` | `XWAIRules::GetKeys`（里面已按名字排） | 有序·已排 | 不改 |
| `World/CityPlans.cpp:95` | `GetConstructedWonders()`，查这座神迹建没建 | 安全（集合判断） | 不改 |
| `World/CityPlans.cpp:152` | `CityPlans.Cities` 的键 | 有序·已排（按句柄下标） | 不改 |
| `World/CityYields.cpp:91` | 城的 `WorkAssignments`，各格产出累加 | 有序（浮点累加） | 转 C5：排键会动浮点末位 |
| `World/CityYields.cpp:160` | 同上，删被区域、在建占着的格 | 安全（按键删） | 不改 |
| `World/CityYields.cpp:175` | 同上，收进 `Taken` 集合 | 安全（集合成员） | 不改 |
| `World/CityYields.cpp:265` | 同上，粮食收支累加 | 有序（浮点累加） | 转 C5：排键会动浮点末位 |
| `World/Diplomacy.cpp:914` | 文明的 `Relations`（每回合外交 ①）：议和提议过期（按键写）+ 收集到点的停战对，随后按收集的先后 `SetState` 回和平 | 有序（按顺序改状态：删的先后决定 `Relations` 之后的内部排列） | 转 C5（规范表里记的 `Diplomacy.cpp:940` 就是这一处）：排键会动之后的遍历顺序 |
| `World/Diplomacy.cpp:1042` | 文明的 `Relations`（每回合外交 ⑤），自己宣的仗每回合厌战累加 | 有序（浮点累加） | 转 C5：排键会动浮点末位 |
| `World/DiplomacyDeals.cpp:145` | 局部 `Resources`（资源 → 份数），有一项超过库存就不行 | 安全（只判断） | 不改 |
| `World/Relocation.cpp:60` | 城的 `WorkAssignments`，收进 `Worked` 集合 | 安全（集合成员） | 不改 |
| `World/Serenity.cpp:310` | 局部 `TSet Have`（本国奇珍），换成下标后整份排序 | 有序·已排（收集后排序） | 不改 |
| `World/Wonders.cpp:208` | 局部 `TSet Ring`（扩边的格）`.Array()` | 有序·已排（转数组后排序） | 不改 |
| `World/Wonders.cpp:351` | `GetConstructedWonders()`，按神迹给效果骨架出条目 | 有序（条目先后进效果骨架的求和与来源列表） | 转 C5：排键会动加成求和的浮点末位与来源先后 |

转 C5 的 5 处：`CityYields.cpp:91`、`:265`，`Diplomacy.cpp:914`、`:1042`，`Wonders.cpp:351`。
