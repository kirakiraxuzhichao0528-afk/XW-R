# C3 · 文案 W4b：楼、效果、资源、状态、神迹、星、怪物、兴趣（旧 → 新）

> 2026-11-15，系统梳理 2 写（只做设计，不改文字表）。规矩照[功能字词表](00b-功能字词表.md)，样式照 [W1](文案-W1-钮与状态.md)，步骤在[文案梳理](文案梳理.md) W4。
> 范围：`Content/XW/Text/zh-Hans/Data.csv` 里 `Buildings`（32）、`ModifierEffects`（131）、`ModifierConditions`（19）、`Resources`（52）、`Statuses`（25）、`Wonders`（42）、`NaturalWonders`（76）、`ProgressTree`（152）、`Monsters`（18）、`Interests`（53）十组，共 600 键，逐键看过；**表里没列的键不改**。
> 交给写代码的会话照表机械替换；占位符一个没动，没有新加占位符。日语（`Text/ja/`）等中文定稿后照同一张表对应着改（W7）。
> 和城市面板（C3 样张 21）已统一的词照同一口径：欠俸、应缴 · 实缴 · 截留 · 贪墨、倾向 · 倒戈线、信奉其他神、修复中、扩张下一格。

## 一、要改的（85 键：改 78、新加 7）

### 1.1 效果名（`ModifierEffects`，改 44、新加 1）

效果名出现在悬停的来源说明里（「城防减伤 +5 · 来源：兵舍熟手教练」），只写它改的是哪个数，用面板上同一个词。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `ModifierEffects.SpecialistYield.Food.Name` | 每个专家的粮食 | 楼内每位在岗者的粮食 | 专家岗已删，现在是楼里的岗位 |
| Data | `ModifierEffects.SpecialistYield.Production.Name` | 每个专家的生产力 | 楼内每位在岗者的生产力 | 同上 |
| Data | `ModifierEffects.SpecialistYield.Gold.Name` | 每个专家的金币 | 楼内每位在岗者的金币 | 同上 |
| Data | `ModifierEffects.SpecialistYield.Science.Name` | 每个专家的科技 | 楼内每位在岗者的科技 | 同上 |
| Data | `ModifierEffects.SpecialistYield.Culture.Name` | 每个专家的文化 | 楼内每位在岗者的文化 | 同上 |
| Data | `ModifierEffects.SpecialistYield.Divinity.Name` | 每个专家的神性 | 楼内每位在岗者的神性 | 同上 |
| Data | `ModifierEffects.SpecialistSlots.Name` | 楼里的工位 | 楼的岗位 | 城市面板写「岗位」 |
| Data | `ModifierEffects.Serenity.Name` | 安宁度 | 安宁 | 民心卡、城市面板写「安宁」 |
| Data | `ModifierEffects.IdentityPerYear.Name` | 城里的人对本国认同每年 | 本城的人对本国的认同（每年） | 名字 + 单位在括号里 |
| Data | `ModifierEffects.KingRespectPerYear.Name` | 每年本城人对王的尊敬 | 本城的人对王的尊敬（每年） | 同上 |
| Data | `ModifierEffects.BorderCulturePct.Name` | 城界扩张所需文化 | 扩张领土所需文化 | 城市面板「扩张下一格」 |
| Data | `ModifierEffects.BuildingCostPct.Name` | 建筑所需生产力 | 建楼所需生产力 | 2.0 叫楼 |
| Data | `ModifierEffects.WallReduction.Name` | 城墙减伤（百分点） | 城防减伤（百分点） | 城墙 11-11 已删，城防由星给 |
| Data | `ModifierEffects.WallReductionBonus.Name` | 城墙减伤加成（百分点） | 城防减伤加成（百分点） | 同上 |
| Data | `ModifierEffects.DivinityRecovery.Name` | 神性回补（每年回上限的百分之几） | 神性回补（每年回复上限的百分比） | 口语「百分之几」 |
| Data | `ModifierEffects.Craft.Name` | 能打造 | 可打造 | 状态写「可……」 |
| Data | `ModifierEffects.PreachPct.Name` | 布道 | 传教进度 | 写清改的是哪个数；术语是「传教」 |
| Data | `ModifierEffects.FirstBattleDamagePct.Name` | 第一场战斗造成伤害 | 首场战斗造成的伤害 | 书面 |
| Data | `ModifierEffects.CityAttackDamagePct.Name` | 打守城的人造成伤害 | 攻城造成的伤害 | 口语「打」 |
| Data | `ModifierEffects.MonsterDamagePct.Name` | 打怪物造成伤害 | 对怪物造成的伤害 | 同上 |
| Data | `ModifierEffects.YearlyFear.Name` | 每年惊惧 | 每年恐惧 | 心境的术语是「恐惧」 |
| Data | `ModifierEffects.MoodSwingPct.Name` | 心情波动 | 心境波动 | 术语是「心境」 |
| Data | `ModifierEffects.GraftPct.Name` | 城主贪的份额 | 城主贪墨的份额 | 和城市面板「贪墨」一个词 |
| Data | `ModifierEffects.FiefSkimPct.Name` | 封君多拿 | 领主额外分成 | 口语「多拿」 |
| Data | `ModifierEffects.FiefPartition.Name` | 均分继承：附庸领地传给子女时分开 | 均分继承：封地由子女分得 | 术语是「封地」；附庸是国与国 |
| Data | `ModifierEffects.EnvoyErrandPct.Name` | 从这里出发的人对外、密谕的差事进度 | 本城派出的外交与密令差事进度 | 临世段名叫「密令」 |
| Data | `ModifierEffects.FallenLeafPieces.Name` | 落叶之地多开的理性之叶 | 落叶之地多得的理性之叶 | 口语「多开」 |
| Data | `ModifierEffects.CondenseTurns.Name` | 凝固理性的年数 | 招叶所需年数 | 建筑、生产卡的项目名叫「招叶」 |
| Data | `ModifierEffects.CondensePieces.Name` | 凝固理性一次多凝的件数 | 招叶一次多得的件数 | 同上 |
| Data | `ModifierEffects.QuakeDeathPct.Name` | 地震死的人 | 地震死亡人数 | 口语 |
| Data | `ModifierEffects.VolcanoDeathPct.Name` | 火山喷发死的人 | 火山喷发死亡人数 | 同上 |
| Data | `ModifierEffects.VolcanoWarningTurns.Name` | 火山活跃提前几年进报告 | 火山喷发预报（提前年数） | 口语；这个效果现在没有读者（第三节） |
| Data | `ModifierEffects.FloodGuard.Name` | 这段河的受淹格不被毁 | 防洪：受淹格的改良不被毁 | 名字写功能，不写句子 |
| Data | `ModifierEffects.DroughtGuard.Name` | 周围几格有人耕的不因旱灾减粮 | 防旱范围（格）：耕地不因旱灾减粮 | 同上；「几」是口语 |
| Data | `ModifierEffects.FireSpreadBlock.Name` | 周围几格火不蔓延 | 防火范围（格）：大火不蔓延 | 同上 |
| Data | `ModifierEffects.GearPricePct.Name` | 个人买装备的价 | 个人购买装备的价格 | 口语 |
| Data | `ModifierEffects.CandidateHeirBonus.Name` | 有爵人家子弟补官 | 补任圣职时偏向有爵家子弟 | 写清改的是哪件事；圣职泛称改「圣职」（用户 11-15） |
| Data | `ModifierEffects.CandidateCommonerBonus.Name` | 寒门子弟补官 | 补任圣职时偏向寒门子弟 | 同上 |
| Data | `ModifierEffects.CandidateAbilityPct.Name` | 补官看能力 | 补任圣职时看重能力 | 同上 |
| Data | `ModifierEffects.PeerObedience.Name` | 有爵的人听令 | 有爵者的听令意愿 | 改的是「听令意愿」这个数 |
| Data | `ModifierEffects.PromotionAttr.Strength.Name` | 晋升时力量 | 晋升时力量加值 | 同 `Attr.*`「力量加值」 |
| Data | `ModifierEffects.PromotionAttr.Agility.Name` | 晋升时敏捷 | 晋升时敏捷加值 | 同上 |
| Data | `ModifierEffects.NoHeirOnCaptured.Name` | 新占的城不许世袭 | 新攻占的城不得世袭 | 书面 |
| Data | `ModifierEffects.ImpeachLinePct.Name` | 弹劾的门槛 | 弹劾门槛 | 读数名去「的」 |
| Data | `ModifierEffects.ForeignTradeRouteGold.Name` | （没有这个键） | 通往别国的商路金币 | **新加**：效果表有、文字表缺（神泪湖、金骸城在用） |

### 1.2 效果条件名（`ModifierConditions`，改 4、新加 6）

条件名接在效果后面（「城市文化 +4 · 条件：全城无人倒戈」）。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `ModifierConditions.Within.Name` | 在某物附近 | 附近有 | 「某物」是占位的口语，后面本来就接名字 |
| Data | `ModifierConditions.NeighborCount.Name` | 周围有几格某物 | 周围的格数 | 同上，后面接名字和数 |
| Data | `ModifierConditions.AtWar.Name` | 在交战 | 交战中 | 状态词 |
| Data | `ModifierConditions.OutsideBorders.Name` | 在国境外 | 国境外 | 同上 |
| Data | `ModifierConditions.RankBelow.Name` | （没有这个键） | 序列低于 | **新加**：内容审核第 5 批加的条件（独登绝顶） |
| Data | `ModifierConditions.BorderCity.Name` | （没有这个键） | 边城 | **新加**：城中心 N 格内有别国领土（开拓骑士团） |
| Data | `ModifierConditions.CapturedWithin.Name` | （没有这个键） | 新攻占的城 | **新加**：攻下不满 N 年（异族归化令） |
| Data | `ModifierConditions.Peer.Name` | （没有这个键） | 有爵位 | **新加**：世袭荫庇制的听令 |
| Data | `ModifierConditions.Resource.Name` | （没有这个键） | 有资源 | **新加**：这一格有某种资源（深层采掘） |
| Data | `ModifierConditions.Undivided.Name` | （没有这个键） | 全城无人倒戈 | **新加**：先祖之碑的「+4 文化」；代码注释叫「不分心」，面板上写功能 |

### 1.3 构筑神迹的放置说明（`Wonders.<Id>.Placement`，改 10）

统一写「与……相邻」（原来「挨着」「与……相邻」两种写法混着）。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `Wonders.GreatLibrary.Placement` | 平地、挨着学问线的楼 | 平地，与学问线的楼相邻 | 一个意思一个词 |
| Data | `Wonders.BigBen.Placement` | 临河、挨着商路线的楼 | 临河，与商路线的楼相邻 | 同上 |
| Data | `Wonders.GreatLighthouse.Placement` | 近海、挨着造船所 | 临海，与造船所相邻 | 同上；「近海」读成海域，放置条件是临海的陆地 |
| Data | `Wonders.StatueOfLiberty.Placement` | 近海、挨着造船所 | 临海，与造船所相邻 | 同上 |
| Data | `Wonders.TerracottaArmy.Placement` | 平地草原或平原、挨着军营线的楼 | 草原或平原的平地，与兵营线的楼相邻 | 楼线叫「兵营线」（城市面板、建筑卡） |
| Data | `Wonders.RuhrValley.Placement` | 临河、挨着锻造线的楼 | 临河，与锻造线的楼相邻 | 一个意思一个词 |
| Data | `Wonders.MausoleumHalicarnassus.Placement` | 挨着造船所 | 与造船所相邻 | 同上 |
| Data | `Wonders.TempleOfArtemis.Placement` | 挨着牧猎场 | 与牧猎场相邻 | 同上 |
| Data | `Wonders.Pyramids.Placement` | 沙漠（含河滩）、不是丘陵 | 沙漠的平地（可在河滩） | 数据是「沙漠 + 平地」；「不是」口语 |
| Data | `Wonders.MachuPicchu.Placement` | 高处 | 高处：周围的陆地都不比它高 | 「高处」不说清条件；照放置模块的定义写（`XWPlacement` 的 High） |

### 1.4 天然神迹的效果说明（`NaturalWonders.<Id>.EffectText`，改 17）

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `NaturalWonders.NW.RotMarsh.EffectText` | 移动 +1 · 在此防御 −2；淡水 | 移动消耗 +1 · 在此防御 −2 · 提供淡水 | 「移动 +1」读成移动力多 1，实际是进这格更费（`MovePlusOne`） |
| Data | `NaturalWonders.NW.WombHills.EffectText` | 移动 +1 · 在此防御 +3；挨着它的格建楼、构筑神迹 +50% 生产力 | 移动消耗 +1 · 在此防御 +3 · 相邻格建楼与构筑神迹的生产力 +50% | 同上；「挨着」 |
| Data | `NaturalWonders.NW.ScoredVale.EffectText` | 移动 +1 · 在此防御 +3；所在城文化 +8 | 移动消耗 +1 · 在此防御 +3 · 所在城文化 +8 | 同上 |
| Data | `NaturalWonders.NW.DormantBasin.EffectText` | 移动 +1；在此防御 +15 | 移动消耗 +1 · 在此防御 +15 | 同上 |
| Data | `NaturalWonders.NW.RibTower.EffectText` | 挨着它的格建楼、构筑神迹 +50% 生产力 | 相邻格建楼与构筑神迹的生产力 +50% | 「挨着」 |
| Data | `NaturalWonders.NW.TearLake.EffectText` | 不提供淡水；所在城国际商路金币 +4 | 不提供淡水 · 所在城通往别国的商路金币 +4 | 「国际商路」不是本作的词 |
| Data | `NaturalWonders.NW.GoldHusk.EffectText` | 所在城国际商路金币 +4 | 所在城通往别国的商路金币 +4 | 同上 |
| Data | `NaturalWonders.NW.StillSea.EffectText` | 不提供淡水；挨着它休整的人一年满血 | 不提供淡水 · 在相邻格休整的人一年回满神性 | 「满血」口语；本作的血就是神性 |
| Data | `NaturalWonders.NW.SleepEyeLake.EffectText` | 淡水；挨着它休整的人一年满血 | 提供淡水 · 在相邻格休整的人一年回满神性 | 同上 |
| Data | `NaturalWonders.NW.SpringOfReturn.EffectText` | 淡水；到过的人在任意领土 +10 回复 | 提供淡水 · 到过的人此后在任一城的领土里每年回复神性 +10 | 写清回复的是什么、多久一次（神迹卡「到过就能回复」） |
| Data | `NaturalWonders.NW.CrownVale.EffectText` | 淡水 | 提供淡水 | 和「不提供淡水」成对 |
| Data | `NaturalWonders.NW.WhiteTerrace.EffectText` | 淡水；所在城安宁 +1、科技 +4、金币 +4、文化 +4 | 提供淡水 · 所在城安宁 +1、科技 +4、金币 +4、文化 +4 | 同上 |
| Data | `NaturalWonders.NW.RiftCliff.EffectText` | — | 格上不能修改良 | 数据有效果 `NoImprovements`，说明漏了 |
| Data | `NaturalWonders.NW.BurningThroat.EffectText` | 活火山：会活跃、喷发（照灾害） | 活火山：照火山灾害的规则活跃、喷发 | 括号里的「照灾害」不完整；另两座同 |
| Data | `NaturalWonders.NW.SnowCrown.EffectText` | 活火山：会活跃、喷发（照灾害） | 活火山：照火山灾害的规则活跃、喷发 | 同上 |
| Data | `NaturalWonders.NW.EmberEye.EffectText` | 活火山：会活跃、喷发（照灾害） | 活火山：照火山灾害的规则活跃、喷发 | 同上 |
| Data | `NaturalWonders.NW.MawAbyss.EffectText` | 巨渊：走进去的人被卷到远处的海上 | 进入的人被卷到 15 格外的随机远海；不会航海的人在海上漂流，每年向陆地漂 3 格 | 写全规则（移动卡「吞舟渊」「漂流」）；数随参数改时一起改 |

### 1.5 兴趣（`Interests`，改 1）

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `Interests.Activity.Learning.Name` | 学问 | 研读 | 和技艺 `Craft.Scholarship`「学问」重名，人物面板上分不出是爱好还是技艺 |

### 1.6 星的氛围句里的旧称（`ProgressTree.<Id>.Desc`，改 2）

用户 11-15 改名：朝廷 → 教廷、官员 → 神官、官位与泛指的官职 → 圣职、臣子 → 神仆（具体职名不动）。星的氛围句照规矩不动，只换这两句里的旧称，别的字不改。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `ProgressTree.Star.Selection.Desc` | 用什么法子挑人做官，由王定下。 | 用什么法子挑人担任圣职，由王定下。 | 泛指的官职 → 圣职 |
| Data | `ProgressTree.Star.CleanOath.Desc` | 官要清，事要办，犯了还要连坐。 | 神官要清，事要办，犯了还要连坐。 | 官员 → 神官 |

## 二、不改、但要说一声的

| 组 | 为什么不改 |
| --- | --- |
| `Buildings.*.Name`（32） | 楼名是术语（11-11 已按西幻改过）；楼的效果说明不在文字表，由效果名拼出来，上面 1.1 改了效果名就跟着变 |
| `ProgressTree.*.Name`（76） | 星名是术语 |
| `ProgressTree.*.Desc`（74，1.6 那 2 句之外） | 全是氛围句（`Star.Inst.Chapel.Desc` 的「臣民」不在改名之列，照旧）（如「农闲才拿矛的日子过去了，有人以打仗为业」），照规矩不动；星的功能（点亮多什么）由星表的解锁与 `effects` 拼，不靠这句。氛围句只配给神、神迹、外神、终极权能、星（文案梳理第五节第 3 条，用户 11-15 定甲）；神迹、星的氛围句新配或改写留给 W6，这次不加、原有的不动。要不要另补功能句见第四节第 1 条 |
| `Resources.*.Name`（52）、`Statuses.*.Name`（25）、`Monsters.*.Name`（18）、`Wonders.*.Name`（21）、`NaturalWonders.*.Name`（38） | 名字是术语；状态名是率土原名（D 级用户定改回） |
| `Interests.*.Name` 其余 52 | 名字是术语；奇珍类兴趣直接用资源名（代码 `InterestName`），文字表本来就没有这 34 个键 |
| `ModifierEffects` 的产出名「城市生产力」等 | 和枚举 `Enum.EYieldType.Production`「生产力」一致；城市面板样张写的「生产」是样张简写，以枚举为准 |
| `ModifierEffects.OpinionOfUs.Name`「他国对本国的关系值」 | 查了代码（`Diplomacy.cpp` 现算关系值）：它是现算关系值里「方略」那一项（`EOpinionSource::Covenant`），不进恩、怨两本账；外交卡仍叫「关系值」，名字照旧 |
| `ModifierEffects.TileYield.*`「地块……（有人劳作）」 | 已经平白 |
| `NaturalWonders` 写「—」的 15 处 | 这些神迹只有产出、相邻产出与术式奖励，面板另有栏显示；「—」就是没有特别的效果 |

## 三、没有读者或没有对应的键（用户 11-15 定第 17 问甲：交写代码的会话核实没人用后删除）

| 键 | 为什么 |
| --- | --- |
| `ModifierEffects.BuyCostPct`、`ExperiencePct`、`MissionTurns`、`OutputWastePct`、`OwnGodPassivePct`、`PassiveRadius`、`PassiveWeight`、`PersonVision`、`PreachKeepProgress`、`UpkeepFree`、`YieldMult.Food / Production / Gold / Science / Culture / Faith / Divinity`（17 个 `.Name`） | 效果表 `ModifierEffects.csv` 没有这些行，代码也不读（`MissionTurns` 只在场景测试的旧名单里）；`YieldMult.Faith` 是 D4 删掉的信仰产出 |
| `ModifierConditions.HasDistrict`、`Mood`、`Role`（3 个 `.Name`） | 代码里没登记这三种条件（区域 D3 删了；心境、身份条件没做） |
| 效果 `StorageSlots`（效果表有、文字表有，代码不读） | 不是文字的事，报给对应系统卡 |
| 效果 `VolcanoWarningTurns` | 火山监视塔挂着、代码不读（灾害卡、城市面板方案都记了）；名字照上表改，读者等灾害卡 |
| `Monsters.Monster.FallenAngel` | 文字表 `Data.csv` 没有，名字在 `Explore.csv`；不缺，只是不在这一组 |
| `Statuses` 的 `Mark.*`（20）、`ControlGroup.*`、`DotGroup.*`、`NegativeGroup.*` | 内部标记，不上画面，不用名字 |

## 四、星的说明怎么写（用户 11-15 答第 1 问：「按照小说再设计」，小说是 Overlord）

### 4.1 读了多少

| 项 | 实际 |
| --- | --- |
| 文本 | 共享笔记 `overlord-txt/` 的第 0 ~ 16 卷（约 790 万字节）。**没有通读**，按关键词检索、抽读 |
| 检索的词 | 位阶魔法 · 位阶 · 超位魔法 · 〈 · 神器级 · 传说级 · 世界级道具 · 道具 · 效果 · 效果是 / 的效果 / 效果为 · 技能 · 特殊技能 · 武技 · 职业 · 职业等级 · 种族等级 · 说明 · 角色介绍 · 人物介绍 · 角色资料 · 个人资料 · 能力表 · 住所 · Lv · 这件道具 / 这把剑 / 这个魔法 / 这种魔法 / 这招武技 |
| 抽读 | 细读 10 段（第 1 卷 3 段、第 2、3 卷各 1 段、第 5 卷 2 段、第 6 卷 2 段、第 7 卷 1 段），每段 5 ~ 15 行；另扫读命中行约 40 行 |
| 没读到的 | 书末的人物与魔法资料页：文本里只剩「角色介绍」的标题（第 0 ~ 12 卷各 3 处），表格是图片，没转成字；外传没有 |

### 4.2 书里怎么同时交代「功能」和「味道」（只转述）

| # | 写法 | 在哪（大概） | 怎么放 |
| --- | --- | --- | --- |
| 1 | 叙述先功能、后补充 | 第 1 卷，主角在村外第一次对骑士出手，用一道即死魔法；第 5 卷，女仆展开一张高阶治疗卷轴 | 第一句平白说这道魔法做什么、属第几位阶；第二句补追加效果、代价或使用条件；味道放在动作与后果里，不放在说明句里 |
| 2 | 店员式讲解 | 第 5 卷，管家在魔法师工会挑卷轴，店员讲一道第一位阶的漂浮魔法 | 世界里的人开口讲，但讲的全是功能：位阶、能做什么、受什么影响、上限；口吻平静 |
| 3 | 来历先行 | 第 6 卷，吸血鬼魔法师讲她自创的杀虫魔法是为两百年前的虫魔神开发的，再说对谁有效；第 7 卷，一把八欲王留下的剑，先讲它从哪来，再讲它锋利到什么程度 | 来历在前，功能跟在后面一句；读起来有传说感，但要先读完一句故事才知道它管什么 |
| 4 | 持有者的评价 | 第 3 卷，主角拿出一枚付费抽来的戒指：先说能做什么、用几次，再说当年怎么得来、有多不值；第 2 卷，女仆对敌人的宝珠嗤之以鼻 | 功能一句，再由持有者或旁观者给一句带情绪的评价 |

共同点：**功能永远是完整的一句，不和味道搅在一句里**；味道靠「来历」「代价」「谁怎么看它」三种材料。

### 4.3 星的说明，三种写法

星本来就有 76 条味道句（`ProgressTree.<Id>.Desc`）。下面的「功能行」都由星表的解锁与 `effects` 自动拼出（详情页本来就要列「点亮了多什么」），不进文字表；三种写法的差别只在味道句放哪、要不要改写。示例的功能行照星表核过。

| 写法 | 结构 | 依据 | 和 00b | 工作量 |
| --- | --- | --- | --- | --- |
| **甲（推荐）功能在前、原句在后** | 第一行功能（平白、带数）；第二行原有味道句，淡一档、斜体 | 4.2 第 1 种（叙述先功能后补充） | 完全守：功能字平白，氛围字放第二句不挡操作 | 76 条原句不动，只做排版 |
| 乙 功能在前、讲解人在后 | 第一行功能；第二行把味道句改写成世界里某个人的一句话，带出这颗星的来历（谁先摸索出来、为什么） | 4.2 第 2、3 种（店员讲解、来历） | 守：讲解句只是氛围字，不带数 | 76 条要重写，归 W6 |
| 丙 来历在前、功能在后 | 先一句来历，再功能行 | 4.2 第 3 种（来历先行） | **不守**：第一句不是功能，玩家要先读完故事才知道星管什么 | 76 条要重写，且要改 00b |

示例（新写，不照抄书）：

| 写法 | 筑城术（`Star.StoneWall`） | 骑乘术（`Star.WheelAndRein`） |
| --- | --- | --- |
| 甲 | 本国每座城城防减伤 20%；攻城时忽视敌城城防 20 个百分点；可收获石料；可建火山监视塔、地动观测塔，构筑神迹沉眠石冢。<br>*垒石成墙，城里的人能睡得安稳些。*（原句） | 城外的人年初站在平地上（不含树林、雨林），今年移动力 +1；本国的路每格消耗 −0.25，沿路过河 −2。<br>*车轮和缰绳，让人在平地上走得更快。*（原句） |
| 乙 | （功能行同甲）<br>*石匠说，头一道墙是给野兽垒的；后来人才明白，墙外最该防的是人。* | （功能行同甲）<br>*驯马的人最先学会的不是骑，是怎么让马不怕车轮的响声。* |
| 丙 | *头一道墙是给野兽垒的；后来人才明白，墙外最该防的是人。*<br>本国每座城城防减伤 20%；…… | *驯马的人最先学会的，是让马不怕车轮的响声。*<br>城外的人年初站在平地上，今年移动力 +1；…… |

### 4.4 用户的答复（11-15）

| # | 问题 | 定 |
| --- | --- | --- |
| 1 | 星的说明照哪种写法 | **甲**：功能在前、原句在后。第一行功能，由星表的解锁与效果自动拼出；第二行原有味道句，淡一档、斜体；76 条原句不动 |

## 五、给写代码的会话

| 项 | 说明 |
| --- | --- |
| 怎么用 | 第一节照「键 → 新」替换值；标「新加」的 7 键是新键，照 `ModifierEffects.<Id>.Name` / `ModifierConditions.<种类>.Name` 加；第二节不动；第三节删之前再核一次读者 |
| 键的字符 | 新键只用字母、数字、点（文字表键的规矩）；改完让读表检查跑过 |
| 日语 | `Text/ja/Data.csv` 同名键照日语术语表对应着改、新加的 7 键一并补，等中文这张表用户过了再做 |
| 星的说明排版（第四节，用户 11-15 定甲） | 星的详情里说明分两行：**第一行功能**，由星表 `ProgressTree.json` 的 `unlocks` 与 `effects` 自动拼（解锁的楼、改良、构筑神迹、装备、机构、敕令的种、国策、能力，效果照效果名 + 数），平白、带数，用功能字的正常字号与颜色，不进文字表；**第二行**是原有的 `ProgressTree.<Id>.Desc` 味道句，淡一档（次要文字色）、斜体，和第一行之间留半行空。76 条原句一字不改；没有味道句的星只显示第一行 |
| 功能行的写法 | 照第四节 4.3 甲的示例：每样解锁或效果一小句，用「；」隔开；用第一节改好的效果名（如「城防减伤」），能力名照 `UnlockTexts.<Id>.Name`（如「收获石料」「平地疾行」） |
