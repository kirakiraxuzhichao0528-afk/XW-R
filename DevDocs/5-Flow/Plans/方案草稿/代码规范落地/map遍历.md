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

转 C5 的 5 处：`CityYields.cpp:91`、`:265`，`Diplomacy.cpp:914`、`:1042`，`Wonders.cpp:351`。D 档拆函数后（2026-11-23）现在的行号：`CityYields.cpp:86`（`ComputeCityYields`）、`:220`（`ComputeFoodBalance`），`Diplomacy.cpp:906`（`TickPeaceOffersAndTruces`）、`:1057`（`TickWarWeariness`），`Wonders.cpp:351` 不变；表里的行号是 B 档时的。

## 系统梳理 4（GODS、DRIVE；2026-11-23，B1 拆分后的行号）

找法：全 Source 的头与 `.cpp` 里声明成 `TMap` / `TSet` 的名字（按循环前最近的那次声明定类型），在自己名下 69 个文件里找范围 for、`CreateIterator`、`GetKeys`、`.Array()`；`TArray<TPair<…>>`、注册表 `ForEach`（槽位序）、`std::initializer_list` 不算。共 67 处：安全 / 已排 56，转 C5 11。

| 文件:行 | 遍历什么 | 安全/有序 | 做法 |
| --- | --- | --- | --- |
| `World/Rules/RulesCombat.cpp:392` | `Errands.Walks`：本国救人的计数、目标格进 `TSet` | 安全（计数、集合） | 不改 |
| `World/Rules/RulesCombat.cpp:511` | `Errands.Walks`：这座城在外的人数 | 安全（计数） | 不改 |
| `World/Rules/RulesCombat.cpp:521` | `Errands.Walks`：同一队出征的人，收集后 `Team.Sort()` | 有序·已排 | 不改 |
| `World/Rules/RulesCombat.cpp:638` | `Errands.Walks`：出征队 Id、目标格进 `TSet` | 安全（集合） | 不改 |
| `World/Rules/RulesCombat.cpp:653` | `Targeted.Array()`：同一群有没有人去打 | 安全（集合判断） | 不改 |
| `World/Rules/RulesDispatch.cpp:496` | 城的 `WorkAssignments`：在耕的格进 `TSet` | 安全（集合） | 不改 |
| `World/Rules/RulesDispatch.cpp:644` | `Errands.Walks`：这座城在外的人数 | 安全（计数） | 不改 |
| `World/Rules/RulesDispatchTree.cpp:96` | `Errands.Walks`：已经有人在探路就返回 | 安全（存在判断） | 不改 |
| `World/Rules/RulesDispatchTree.cpp:142` | `Errands.Walks`：寻访邻国在路上的人数、对象国进 `TSet` | 安全（计数、集合） | 不改 |
| `World/Rules/RulesDispatchTree.cpp:329` | `Errands.Walks`：驻军缺口 `Need -=` 在路上的人的驻军强度 | 有序（浮点累加：强度有 2.6 这种不能精确表示的数，减完和门槛比） | 转 C5：排键会动浮点末位，可能改派不派 |
| `World/Rules/RulesDispatchTree.cpp:391` | `Errands.Walks` 迭代器：人不在地图上的删掉 | 安全（按条件删，剩下的集合与顺序无关） | 不改 |
| `World/Rules/RulesExpansion.cpp:86` | `Errands.Walks`：本国在外建城的人数 | 安全（计数） | 不改 |
| `World/Rules/RulesExpansion.cpp:170` | `Errands.Walks`：这座城在外建改良的人数 | 安全（计数） | 不改 |
| `World/Rules/RulesExpansion.cpp:333` | `Errands.Walks`：本国在外探查的人数 | 安全（计数） | 不改 |
| `World/Rules/RulesExpansion.cpp:520` | `Errands.Walks`：本国在外传教的人数 | 安全（计数） | 不改 |
| `World/Rules/RulesExpansion.cpp:700` | `Errands.Walks`：闯同一处神迹的队，收集后 `Team.Sort()` | 有序·已排 | 不改 |
| `World/Rules/RulesExpansion.cpp:762` | `Errands.Walks`：在闯的神迹进 `TSet` | 安全（集合） | 不改 |
| `World/Rules/RulesGovernor.cpp:474` | `ReservedForContain` 返回的 `TSet`，库存里有的进结果 `TSet` | 安全（集合） | 不改 |
| `World/Rules/RulesPeople.cpp:413` | `Errands.Walks`：别人占了的目标格进 `TSet` | 安全（集合） | 不改 |
| `World/Rules/RulesPromotion.cpp:52` | 城的 `WorkAssignments`：在耕的格进 `TSet` | 安全（集合） | 不改 |
| `World/Rules/RulesPromotion.cpp:607` | 晋升信心临时块的 `Watch`：结掉升了、死了的，`EndedYears` 浮点累加 | 有序（浮点累加，只进诊断）；表只增不删，插入序确定 | 转 C5：排键会动诊断那一行的浮点末位 |
| `World/Rules/RulesPromotion.cpp:950` | 同上 `Watch`：还卡着的人数、`OpenYears` 浮点累加 | 有序（同上） | 转 C5（同上） |
| `World/Rules/RulesTrade.cpp:192` | 国库 `ResourceStockpile`：够数的奇珍收集后按（存量、名字）排 | 有序·已排 | 不改 |
| `World/Rules/RulesTurn.cpp:223` | `XWDiag::GetCounts()` 的一类：收集后按（次数、名字）排 | 有序·已排 | 不改 |
| `World/Rules/RulesTurn.cpp:242` | `JobEnds.GetKeys` 后 `Keys.Sort()` | 有序·已排 | 不改 |
| `World/Rules/RulesTurn.cpp:284` | `Errands.Walks` 迭代器：召回进了城的删掉 | 安全（按条件删） | 不改 |
| `World/Rules/RulesTurn.cpp:289` | `Errands.Walks`：手上没差事的逐个补开「在路上」差事 | 有序（按顺序改状态：差事编号先后） | 转 C5：排键会改差事编号 |
| `World/AICourt.cpp:1395` | 敕令组合表 `BundleMap()`：数有几组可下 | 安全（整数计数） | 不改 |
| `World/AICourt.cpp:1749` | 敕令填法表 `Fills()`：逐个登记决策选项 | 有序（登记先后）；读表一次只增，插入序确定 | 不改 |
| `World/AICourt.cpp:1932` | `PendingBargains`：这回合等答复的人，收集后 `Actors.Sort()` | 有序·已排 | 不改 |
| `World/CivilizationBirth.cpp:996` | 局部 `Pick`（神 → 带头的人），收集后按句柄排 | 有序·已排 | 不改 |
| `World/Commands.cpp:1098` | 城的 `WorkAssignments`：找耕这一格的另一个人（一格只有一人耕） | 安全（唯一匹配） | 不改 |
| `World/Gaze.cpp:674` | 注视原始量表：这位神有记录的兴趣进 `TSet` | 安全（集合） | 不改 |
| `World/Gaze.cpp:676` | 上面那个 `TSet`：每种兴趣写一段诊断 | 有序（写日志）；插入序确定 | 转 C5：排键会改诊断行先后 |
| `World/Missionary.cpp:299` | 局部 `Groups`（城 → 人）：攒信仰推力，全部收集后按（人、神）排再施加 | 有序·已排 | 不改 |
| `World/Missionary.cpp:315` | 局部 `Sum`（神 → 推力）：同上，收集后排 | 有序·已排 | 不改 |
| `World/ModelDesk.cpp:333` | 大模型回的 JSON 字段：找名字对得上的那个 | 安全（唯一匹配；只在大模型路上） | 不改 |
| `World/ModelDesk.cpp:344` | 规格里的字段：逐个从回答里取值写进结果 | 安全（按键各写各的） | 不改 |
| `World/Observation.cpp:252` | 国库 `ResourceStockpile`：奇珍与战略资源收集后按名字排 | 有序·已排 | 不改 |
| `World/ObservationActions.cpp:773` | 国库 `ResourceStockpile`：打造部件收集后按名字排 | 有序·已排 | 不改 |
| `World/Autopilot.cpp:390` | `GetKeys` 后按名字排 | 有序·已排 | 不改 |
| `World/SimStats.cpp:186` | 局部 `Blocks`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `World/SimStats.cpp:218` | `Network.Books`：关系条数整数求和 | 安全（整数求和） | 不改 |
| `World/SimStats.cpp:448` | 国库 `ResourceStockpile`：奇珍种数（整数）、战略资源存量浮点累加 | 有序（浮点累加，只进诊断） | 转 C5：排键会动诊断那一行的末位 |
| `World/SimStats.cpp:496` | 局部 `Sum`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `World/SimStats.cpp:507` | `Network.Books`：各种关系值的人数、浮点和 | 有序（浮点累加，只进诊断） | 转 C5：同上 |
| `World/SimStats.cpp:531` | 局部 `Values`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `World/SimStats.cpp:538` | 局部 `Labels`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `World/SimStats.cpp:551` | 局部 `Goals`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `World/SimStats.cpp:728` | `FCount::ByCiv`：收集后按（次数、国）排 | 有序·已排 | 不改 |
| `World/SimStats.cpp:798` | 局部 `BishopsByPath` / `FaithfulByPath`：按表里的顺序拼成一行日志 | 有序（写日志） | 转 C5：排键会改 `[XW.Chain]` 那一行 |
| `World/SimStats.cpp:831` | 局部 `Reasons`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `World/SimStats.cpp:859` | `XWDiag` 一类：按档整数累加 | 安全（整数求和） | 不改 |
| `World/SimStats.cpp:981` | `XWDiag` 各类：拼每国的「做过的事」向量（`TMap`） | 安全（按键各写各的） | 不改 |
| `World/SimStats.cpp:995` | `XWDiag` 的 `PolicyEnacted`：本国立过的国策拼成一行日志 | 有序（写日志） | 转 C5：排键会改 `[XW.Branch]` 那一行 |
| `World/SimStats.cpp:998` | `XWDiag` 各类：本国做过的事总次数 | 安全（整数求和） | 不改 |
| `World/SimStats.cpp:1010` | 上面的向量：两两余弦相似度的点积、模（double 累加） | 有序（浮点累加，只进诊断） | 转 C5：同上 |
| `World/SimStats.cpp:1011` | 同上，另一边的模 | 有序（同上） | 转 C5（同上） |
| `World/SimStats.cpp:1051`、`:1061`、`:1070` | `GetKeys` 后按名字排 | 有序·已排 | 不改 |
| `World/Ultimates.cpp:249` | 大招挪地块的 `Moves`：先拍快照（`TMap`） | 安全（按键各写各的） | 不改 |
| `World/Ultimates.cpp:250` | 同上：从快照写到目的格（目的格互不相同） | 安全（按键各写各的） | 不改 |
| `World/Ultimates.cpp:251` | 同上：跨出边界的河截断（只清，清几遍一样） | 安全（幂等） | 不改 |
| `XW/Game/XWConsoleCommands.cpp:737` | 局部 `ByReason`，先 `KeySort` 再写 | 有序·已排 | 不改 |
| `XW/Game/XWConsoleCommands.cpp:927` | 国库 `ResourceStockpile`：有没有奇珍 | 安全（存在判断） | 不改 |
| `XW/Game/XWConsoleCommands.cpp:940` | `GetKeys` 后按名字排 | 有序·已排 | 不改 |

转 C5 的 11 处：`RulesDispatchTree.cpp:329`、`RulesTurn.cpp:289`（这两处动规则），`RulesPromotion.cpp:607`、`:950`，`Gaze.cpp:676`，`SimStats.cpp:448`、`:507`、`:798`、`:995`、`:1010`、`:1011`（只动长跑诊断行）。没有「改了不动结果」的有序处，本线 B5 没改代码。

## 系统梳理 3（GROWTH、SOCIETY、开发命令）

2026-11-23，B1 拆分后的行号。用 `RawAssets/c3draft/standby-5/code-standard/mapiter2.py` 扫全 `Source`，取归属表里 3 名下的文件，49 处；逐处看声明。遍历 `TArray<TPair>`、初始化列表、定长数组的 32 处是有序容器、1 处是整数循环（误报），不在下表；余下 16 处如下。扫描只认得出同文件里声明成 `TMap` / `TSet` 的名字和 `TPair` 循环变量，别的写法（成员集合用别的元素名遍历）可能漏。

| 文件:行 | 遍历什么 | 安全/有序 | 做法 |
| --- | --- | --- | --- |
| `World/Bonds.cpp:1238` | `World.Network.Books`（`TMap<FNetNode, FRelationBook>`），各关系值按种类累加 `ValueSum`（浮点） | 有序：浮点累加的先后随映射顺序变（读档后会变），结果只进长跑诊断行 `Network values ... (avg %.1f)` | 不改，转 C5：要按键排序遍历 `Books` 才定序，改了诊断行的平均数末位可能变 |
| `World/Bonds.cpp:1246` | `Tie.Labels` 计数进 `TMap<FName, int32> Labels` | 安全：整数计数；打印前 `LabelKeys.Sort` | 不改 |
| `World/Bonds.cpp:1255` | `World.Network.Books`，整数累加 `ArchivedCount` | 安全：整数求和 | 不改 |
| `World/Entry.cpp:52` | `City->WorkAssignments`（`TMap<FPersonHandle, int32>`）收集同耕的人 | 安全：收集后紧接着按句柄排序 | 不改 |
| `World/Loyalty.cpp:387` | 一城的票 `Votes`（`TMap`）按国加进 `Total` | 安全：按键各加各的；城按句柄排序后遍历；挑头名的 `PickTop` 先排键 | 不改 |
| `World/Loyalty.cpp:390` | `Total`（`TMap`）每项除以总人数 | 安全：按键各写各的 | 不改 |
| `World/Loyalty.cpp:446` | 外国压力 `Foreign`（`TMap`）筛出 `Pulls` | 安全：筛完紧接着按国句柄排序再写关系网络 | 不改 |
| `World/SignatureSkills.cpp:129` | 读表检查：每条途径几个流派 `PerPathway`（`TMap`） | 安全：只决定读表报错的先后；映射刚建、没删过，顺序就是表的顺序 | 不改 |
| `World/SkillEffects.cpp:94`、`:189`、`:394`、`:401` | 效果表 JSON 对象的字段（`FJsonObject::Values`） | 安全：刚读出来的对象、没删过，顺序就是文件顺序；`:394` 建表的先后因此也跟文件走 | 不改 |
| `Progress/UnlockTexts.cpp:47` | 换语言时刷新 `UnlockTexts()`（`TMap`）每条的名字 | 安全：按键各写各的 | 不改 |
| `Game/XWDevCommandsCity.cpp:147` | 已建神迹 `GetConstructedWonders()`（`TMap<int32, FName>`），打印本城的 | 安全：只决定开发命令输出的先后，不进规则、不进长跑日志 | 不改 |
| `Game/XWDevCommandsUI.cpp:445` | 地图上各区域计数 `Counts`（`TMap<FString, int32>`）打印 | 安全：同上，只是开发命令输出 | 不改 |
| `Game/XWDevCommandsUI.cpp:723` | 奏章代办 `World.Memorials.Delegates`（`TMap`）打印 | 安全：同上 | 不改 |
| `World/Network.cpp:465`、`:542`、`:686`，`World/Romance.cpp:388`，`World/Tastes.cpp:133`、`:464`，`World/Bonds.cpp:1259`、`:1265`，`World/Loyalty.cpp:346`，`Game/XWDevCommandsCity.cpp:98` | `GetKeys` 取键再遍历（关系账、追求者、口味、物资、诊断与开发命令） | 有序，已排：取键后紧接着排序 | 不改 |

## 系统梳理 5（NATIONS、WORLD、META、基础设施；2026-11-23，B1 拆分后的行号）

找法同上：全 Source 里声明成 `TMap` / `TSet` 的名字，在自己名下的 XWCore 文件（归属表里的，加上 B1 从 `XWWorld.cpp` 拆出的 `XWWorldCities` / `XWWorldGenesis` / `XWWorldTreasury` / `XWWorldTurn`、`WorldMovement` / `WorldVision` / `WorldAppearance`、`Core/XWLog`）里找范围 for、`CreateIterator`、`GetKeys`、`GenerateKeyArray`、`.Array()`；名字同时也是 `TArray` 的逐个往回查声明（`C->People`、`Story.Roles`、`World.Holdings.Entries`、`E.Tags`、`GetPeopleAt` 等都是数组，不算；`TArray<TPair<…>>` 也不算）。`XWWorldSave.cpp` 里没有 map 遍历（另有提交在途，没动）。渲染、界面（XW 模块）不在规则代码范围；XW 里本线名下会写存档、日志的几个文件（`XWSaveFile`、`XWNewGameConfigIO`、`XWSessionSubsystem`、`XWDemoGameMode`、`XWGameLog`）没有 map 遍历。共 35 处：不改 32（安全、已排、读表只增插入序确定），已改 2（只给界面），转 C5 1。

| 文件:行 | 遍历什么 | 安全/有序 | 做法 |
| --- | --- | --- | --- |
| `Core/XWDiag.cpp:60` | 计时表 `Times()`，收集后按耗时排 | 有序·已排（`[XW.Perf]` 本来就是墙钟） | 不改 |
| `Core/XWDiag.cpp:69` | 调用方表 `Callers()`：每个被调的写一行 `[XW.Perf] callers of` | 有序（写日志）；每次打印后清空、期间只增，插入序确定；这一行只在性能取样里 | 不改 |
| `Core/XWDiag.cpp:72` | 同上一个被调的各调用方，收集后按次数排 | 有序·已排 | 不改 |
| `Core/XWParams.cpp:1603` | 沙盘盖数 `Overrides`（参数名 → 值）：按键改读进来的那一份，对不上的写报错 | 安全（按键各写各的）；报错先后随传入的顺序 | 不改 |
| `Core/XWParams.cpp:1619` | 读参数表时的 `Rows`（参数名 → 行号）：代码里没有的参数写报错 | 有序（写报错）；读表只增，插入序 = 表里的行序 | 不改 |
| `Core/XWText.cpp:117` | 文字表 `Tables()`（语言 → 键 → 文字）：别的语言多出的键、占位符对不上的写报错 | 有序（写报错）；读表只增，插入序确定 | 不改 |
| `Core/XWText.cpp:178` | 同上：有没有哪种语言的这个键是这句话 | 安全（存在判断） | 不改 |
| `Core/XWText.cpp:213` | 中文表的键：别的语言缺的收集后 `OutKeys.Sort()` | 有序·已排 | 不改 |
| `Story/StoryEngine.cpp:444` | 选中剧情的角色表 `Binding.Roles`：角色都还在才演 | 安全（全部为真才算） | 不改 |
| `Story/StoryTable.cpp:802` | JSON 条件对象的键（先判断只有一项） | 安全（只有一项） | 不改 |
| `Story/StoryTable.cpp:1454` | 剧情覆盖层 JSON 的 `Stories`：按剧情 Id 收进覆盖表，重复的写报错 | 安全（按键各写各的）；报错先后随 JSON 原文 | 不改 |
| `Story/StoryTable.cpp:1487` | 同上 `Speakers`，按说话人收 | 安全（按键各写各的） | 不改 |
| `Story/StoryTable.cpp:1501` | 覆盖表 `O.Stories`：按 Id 盖到剧情表上，没有的写报错 | 安全（按键各写各的）；插入序 = JSON 原文 | 不改 |
| `Story/StoryTable.cpp:1524` | 覆盖表 `O.Speakers`：同上 | 安全（同上） | 不改 |
| `Vision/CivilizationKnowledge.cpp:158` | 局部 `TSet VisibleTiles`：每格标可见、照抄真相、记最后见到的人 | 安全（按格各写各的）；批量作用域里格变化的广播先后随集合，但 `OnTileChanged` 没人订阅 | 不改 |
| `World/BuildingModifiers.cpp:91` | 国级效果名 `CivEntryEffects()`：问的是不是其中之一 | 安全（存在判断） | 不改 |
| `World/Captives.cpp:558` | `Captives.Disposed` 迭代器：过期的删 | 安全（按条件删） | 不改 |
| `World/Captives.cpp:561` | `Captives.Entrants.GetKeys` 后 `Fresh.Sort()` | 有序·已排 | 不改 |
| `World/Disasters.cpp:110` | 城的 `WorkAssignments`：数有人耕、合条件的格 | 安全（整数计数） | 不改 |
| `World/Disasters.cpp:126` | 同上：数有人耕、有矿场的格 | 安全（整数计数） | 不改 |
| `World/Disasters.cpp:667` | `Disasters.Cities` 迭代器：到期的灾害结束、没了的城删 | 安全（按键各写各的、按条件删） | 不改 |
| `World/Holdings.cpp:122` | `Holdings.Balances`：要并进首都的，收集后排序 | 有序·已排 | 不改 |
| `World/Holdings.cpp:254` | 局部 `In` / `Out`（理由 → 数）`GetKeys` 后按名字排 | 有序·已排 | 不改 |
| `World/Holdings.cpp:282` | 局部 `By`（理由 → 一年的净流）：`Net` 浮点累加、按额排时同额先后 | 有序（浮点累加、同分取先）；`GetYearFlow` 只有界面读（HUD、年报、人物页） | 已改：先取键按名字排再累加，按额排改稳定排序（同额按名字）；不动规则 |
| `World/Holdings.cpp:299` | `Holdings.Balances.GetKeys` 后排序（守恒审计） | 有序·已排 | 不改 |
| `World/Morale.cpp:450`、`:454`、`:455`、`:456` | `Morale.Breaks` / `Checked` / `Inspired` / `Focus` 迭代器：过期、不在交战的删 | 安全（按条件删） | 不改 |
| `World/Morale.cpp:458` | `Morale.BattleTerror.GetKeys` 后 `Keys.Sort()` | 有序·已排 | 不改 |
| `World/Spatial.cpp:243` | 局部 `Steps`（格 → 步数），随后 `SortHits`（步数、格号全序） | 有序·已排 | 不改 |
| `World/WorldMap.cpp:283` | `ConstructedWonders`：找这座神迹在哪一格 | 安全（唯一匹配：同一座神迹只能建一次） | 不改 |
| `World/WorldMap.cpp:322` | 存档：`ConstructedWonders.GetKeys` 后排序 | 有序·已排 | 不改 |
| `World/XWWorldCities.cpp:150` | 城的 `WorkAssignments`：有人耕的格从加成拿的格产出，浮点累加进城的总产出 | 有序（浮点累加；`WorkAssignments` 进存档，读档后内存里的先后可能变） | C 档 C1 已改（先排键）（规范表里记的 `World/XWWorld.cpp:1839` 就是这一处）：排键会动城产出的浮点末位；注释「名单序，确定性」到时一起改 |
| `World/XWWorldCities.cpp:286` | 同上，`XWCityYields::Explain` 的「格加成」一行 | 有序（浮点累加）；只有城市页读 | 已改：先取键按人排再累加；不动规则 |

C 档 C1 已改 1 处（先排键）：`XWWorldCities.cpp:150`。已改 2 处：`Holdings.cpp:282`、`XWWorldCities.cpp:286`（都只给界面）。
