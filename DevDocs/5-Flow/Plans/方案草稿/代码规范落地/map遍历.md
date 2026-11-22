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
