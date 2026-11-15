# C3 · 文案 W4a：教廷、敕令、差事、神谕的名字与说明（旧 → 新）

> 2026-11-15，系统梳理 1 写（只做设计，不改文字表）。规矩照[功能字词表](00b-功能字词表.md)，样式照 [W1](文案-W1-钮与状态.md)，步骤在[文案梳理](文案梳理.md)第一节 W4。
> 范围：`Content/XW/Text/zh-Hans/Data.csv` 的 `Edicts`（199）、`EdictKinds`（22）、`Policies`（54）、`Offices`（60）、`Institutions`（17）、`InstitutionDuties`（36）、`ErrandPlans`（58）、`ErrandKinds`（28）、`OracleItems`（87）、`OracleArcana`（44）、`PlayerEvents`（30）、`UnlockTexts`（34），共 669 键。逐键看过；**表里没列的键不改**。
> 交给写代码的会话照表机械替换；占位符一个没动，没有新加占位符。日语（`Text/ja/`）等中文定稿后照同一张表对应着改（W7）。

| 规矩 | 怎么做的 |
| --- | --- |
| 说明只写功能句 | 做什么、读什么、结果是什么；口语改书面（00b 二之二）。文案梳理第五节第 3 条用户 11-15 定甲：敕令、国策、圣职、机构、差事的说明只写功能句、不配氛围句，原有的氛围句删（这几组里只有屠城的「天下震恐」一句）；「家族会感念」「被降的人记恨」这类是关系上的效果，算功能，留着 |
| 称呼 | 说明里指主角写「吾神」（第四节第 1 条）；「王室私库」照 11-11 机构改名写圣座私库；界面上的「案卷」写「祈愿」（11-12） |
| 名字 | 术语不动（机构、圣职、牌名、国策名都不动）；口语的名字给新名；同一件事在敕令、差事、神谕项里的名字对齐 |
| 对表 | 说明里的规则照系统卡与数据表核过；发现两条说明写的是旧规则（**加粗**标出） |
| 没改的组 | `Offices`、`Institutions`、`EdictKinds` 的名字都是术语或书面两字，一键没改；`OracleArcana` 只改一个主题词 |

## 一、要改的（188 键；第五节另有改名带出的 4 键）

按组：敕令 85 · 机构办事 20 · 国策 8 · 差事种类 7 · 差事做法 28 · 神谕项 15 · 牌 1 · 玩家事件 12 · 解锁说明 12。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Edicts | `Subsidize.Name` | 拨给城 | 拨款给城 | 口语缩写「拨给城」补全动作 |
| Edicts | `SendImprove.Name` | 修改良 | 修建改良 | 「修改良」读不通；和差事种类「修建改良」一致 |
| Edicts | `SendRescue.Name` | 救人 | 营救 | 口语「救人」 |
| Edicts | `AssignTile.Name` | 派去格上工作 | 安排到地块与建筑 | 口语「派去格上工作」；面板已写「安排首都居民到建筑与地块」 |
| Edicts | `Recall.Name` | 改令 | 召回 | 「改令」看不出做什么；敕令卡、神谕判法都叫「召回」（第四节第 2 条） |
| Edicts | `Scandal.Name` | 揭发或压下丑闻 | 揭发或掩盖丑闻 | 口语「压下」 |
| Edicts | `Reward.Desc` | 从国库拿金币赏给一个人，他会更感激王。 | 从国库拨金币赏给一个人；他对吾神的感激上升。 | 功能句；称呼 |
| Edicts | `GiftLuxury.Desc` | 把首都库里的奇珍赐给他，投其所好。 | 把首都库里的一份奇珍赐给一个人；他对这种奇珍的好恶决定好感上升多少。 | 「投其所好」改成说清读什么（爱好与需求卡：好恶） |
| Edicts | `GrantAppeasement.Desc` | 把首都库里的理性之叶或装备赐给他。 | 把首都库里的理性之叶、装备或神谕道具赐给一个人。 | 神谕新道具也走这一道（内容审核第 3 批：带 Giftable 的都能赐） |
| Edicts | `Favor.Desc` | 当众宠信此人：此人得势，旁人眼红。 | 宠信一个人，使他成为宠臣：他办差事更快，同僚对他的恨意上升。 | 把「得势、眼红」写成规则（Edicts.FavoriteProgressPct、FavorEnvy） |
| Edicts | `Unfavor.Desc` | 收回给他的宠信。 | 收回对一个人的宠信，他不再是宠臣。 | 功能句 |
| Edicts | `Demote.Desc` | 贬黜此人：降职并当众失势。 | 降低一个人的圣职；他当众失势。 | 「贬黜此人」改平白 |
| Edicts | `Execute.Desc` | 下令处死他。同僚会怕，在乎他的人会恨。 | 处死一个人；同僚对吾神的畏惧上升，在乎他的人记恨。 | 称呼；平白 |
| Edicts | `ArrangeMarriage.Desc` | 指一门婚事给他。 | 指定一个人与另一人成婚。 | 口语「指一门婚事给他」 |
| Edicts | `Appoint.Desc` | 任命或撤换一个职位上的人。 | 任命一个人担任圣职，或撤下现任的人。 | 「职位」B7 起改叫圣职；样例 |
| Edicts | `Amnesty.Desc` | 赦免一座城或全国：黯影地牢里的本国人放出，罚俸停掉，那些城几年里民心回暖。 | 赦免一座城或全国：黯影地牢里的本国人获释，罚俸停止，这些城此后几年民心回升。 | 口语「放出、停掉、回暖」 |
| Edicts | `ChangeEra.Desc` | 改换年号，开一个新的纪元。 | 改换年号，开启新的纪年。 | 口语「开一个」 |
| Edicts | `SurpriseWar.Desc` | 不打招呼就开战，名声受损。 | 不宣而战；本国名声受损。 | 口语「不打招呼」 |
| Edicts | `HolyWar.Desc` | 以神的名义开战，信徒更肯出力。 | 以神的名义宣战；本国信徒出战更积极。 | 口语「更肯出力」 |
| Edicts | `Envoy.Desc` | 派遣使节前往该国，改善关系。 | 向这一国派驻使节，改善两国关系。 | 「该国」统一成「这一国」（样例） |
| Edicts | `Trade.Desc` | 与该国谈判：金币、每年金币、城市、不传教、开放边界（货物走集市）。 | 和这一国谈一笔交换：金币、每年的金币、城、不传教、开放边界。 | 文案梳理第四节样例 |
| Edicts | `Guard.Desc` | 对该国起戒备，边境加防。 | 对这一国进入戒备，边境加强防守。 | 口语「起戒备」 |
| Edicts | `LiftGuard.Desc` | 解除对该国的戒备。 | 解除对这一国的戒备。 | 「该国」统一 |
| Edicts | `Training.Desc` | 派人出去历练，长本事。 | 派一个人外出历练，期间不耕地、不进建筑工作；办成后两项四维上升，他对吾神的感激上升。 | 「长本事」写成规则（敕令卡「历练」） |
| Edicts | `Bribe.Desc` | 派人拿钱收买他。 | 派人用金钱收买一个人。 | 平白 |
| Edicts | `SowDiscord.Desc` | 派人在他和别人之间挑拨。 | 派人在一个人与另一人之间挑拨，使两人关系恶化。 | 写出结果 |
| Edicts | `Rumor.Desc` | 派人散布对他或对一国不利的谣言。 | 派人散布对一个人或一国不利的谣言。 | 「他」改成对象 |
| Edicts | `Scandal.Desc` | 派人揭发他的丑事，或替他压下去。 | 派人揭发一个人的丑闻，或替他掩盖。 | 口语「丑事、压下去」 |
| Edicts | `Inspect.Desc` | 派人去一座城巡察，查账查人。 | 派人巡察一座城，核查账目与人员。 | 口语「查账查人」 |
| Edicts | `SendTrial.Desc` | 派一队人去闯神迹。 | 派一队人讨伐神迹里的守卫；打赢后获得构筑图纸。 | 文案梳理第四节样例；「闯」改「讨伐」，和名字一致 |
| Edicts | `SendRescue.Desc` | 派一队人去救人。 | 派一队人营救一个人。 | 口语「救人」 |
| Edicts | `SendImprove.Desc` | 派人去一块地上建改良、砍伐或清沼泽。 | 派人到一块地上修建改良、砍伐或清理沼泽。 | 平白 |
| Edicts | `SendScout.Desc` | 派人往没探过的地方一直走，没地方可探就回来。 | 派人向未探索的地方行进；没有可探索的地方时返回。 | 口语「一直走、就回来」 |
| Edicts | `Recall.Desc` | 让他放下手上的事回城：差事作罢；路上和交战里都不打，先撤 | 召回承办人：差事终止，他返回所在的城；途中不再交战，直接撤回。 | 00b「作罢」→ 不予处理类书面；口语「先撤」 |
| Edicts | `AssignTile.Desc` | 让城里的人去一块地或一栋楼里工作。 | 安排城里的人到一块地或一座建筑里工作。 | 面板口径 |
| Edicts | `Watch.Desc` | 派人盯住一位大臣。 | 派人监视一位神官。 | 「神官」B7 起叫神官；口语「盯住」 |
| Edicts | `Proxy.Desc` | 在他国扶植一个替王说话的人。 | 在别国扶植一个替吾神说话的人。 | 称呼 |
| Edicts | `GrantSecretMemorial.Desc` | 准许此人直接向王递交密函。 | 准许一个人直接向吾神递交密函；同时最多 3 人。 | 称呼；补上限（呈报卡「密函」） |
| Edicts | `Enfeoff.Desc` | 将封地分给其子孙，削弱强大的附庸。 | 封一个人为男爵，并把本国一座城（不含首都）封给他做封地。 | **原文是旧规则**（分给子孙、削弱附庸）；现在是新封给男爵、封一座非首都的城（敕令卡「分封」、官爵卡「爵与封地分成」） |
| Edicts | `GrantHereditary.Desc` | 准一位有爵的人的爵位世袭，不升爵。 | 准许一个有爵的人的爵位世袭；爵位不提升。 | 语序 |
| Edicts | `AcceptMarriage.Desc` | 答应别国来求的和亲：照对方提的那个人，配本国的王族。 | 答应别国的和亲请求：按对方提出的人选，与本国王族成婚。 | 口语「照、配」 |
| Edicts | `DockPay.Desc` | 扣减此人的薪俸。 | 扣减一个人的俸禄。 | 「此人」统一成「一个人」 |
| Edicts | `Recover.Desc` | 追回他贪掉的钱。 | 追回一个人贪污的钱款。 | 口语「贪掉的钱」 |
| Edicts | `Subsidize.Desc` | 从国库拨钱给一座分城。 | 从国库拨金币给首都以外的一座城。 | 「分城」不是术语 |
| Edicts | `PrivyGrant.Desc` | 从国库拨钱进王室私库。 | 从国库拨金币进圣座私库。 | 机构改名：王室私库 → 圣座私库（11-11） |
| Edicts | `Remission.Desc` | 减免一座城今年要上交的。 | 减免一座城今年应上交国库的部分。 | 口语「要上交的」 |
| Edicts | `AdoptPlan.Desc` | 采纳城主递上来的建城规划。 | 采纳城主呈上的建城规划。 | 口语「递上来」 |
| Edicts | `Construct.Desc` | 下令在一座城营建。 | 下令在一座城营建一项建筑或改良。 | 写出营建什么 |
| Edicts | `MarketTrade.Desc` | 与该国开展通商。 | 与这一国通商。 | 「该国」统一 |
| Edicts | `Alliance.Desc` | 和该国结盟。 | 与这一国结盟。 | 同上 |
| Edicts | `BreakAlliance.Desc` | 解除和该国的同盟。 | 解除与这一国的同盟。 | 同上 |
| Edicts | `AidAlly.Desc` | 应盟友召集，出兵相助。 | 响应盟友的召集，出兵相助。 | 口语「应」 |
| Edicts | `RefuseAlly.Desc` | 不应盟友的召集。 | 不响应盟友的召集。 | 同上 |
| Edicts | `Vassalize.Desc` | 将该国纳为附庸。 | 将这一国纳为附庸。 | 「该国」统一 |
| Edicts | `ReleaseVassal.Desc` | 允许附庸独立。 | 允许附庸国独立。 | 平白 |
| Edicts | `MarriageAlliance.Desc` | 和他国联姻。 | 与别国联姻。 | 「他国」统一成「别国」 |
| Edicts | `Embargo.Desc` | 对该国禁运。 | 对这一国禁运。 | 「该国」统一 |
| Edicts | `Loan.Desc` | 借钱给该国。 | 借金币给这一国。 | 同上 |
| Edicts | `Aid.Desc` | 援助该国。 | 援助这一国金币。 | 同上；写出援助什么 |
| Edicts | `Teach.Desc` | 把一门学问传授给该国。 | 把本国已点亮的一颗星传授给这一国。 | 「一门学问」写成星位 |
| Edicts | `ReleaseCaptive.Desc` | 放了这个俘虏。 | 释放这名俘虏。 | 口语「放了」 |
| Edicts | `RansomCaptive.Desc` | 让对方出钱赎回俘虏。 | 让对方出金币赎回这名俘虏。 | 写出拿什么赎 |
| Edicts | `RecruitCaptive.Desc` | 招降这个俘虏，为王所用。 | 招降这名俘虏，使他加入本国。 | 「为王所用」写成结果 |
| Edicts | `ExecuteCaptive.Desc` | 处死这个囚犯。 | 处死这名囚徒。 | 「囚犯」统一成「囚徒」（名字叫处死囚徒） |
| Edicts | `Imprison.Desc` | 把他关进黯影地牢。他和在乎他的人会记恨。 | 把一个人关进黯影地牢；他和在乎他的人记恨。 | 标点 |
| Edicts | `Massacre.Desc` | 屠城。人死城空，天下震恐。 | 屠杀攻下的城里的全部居民。 | 只写功能句（文案梳理第五节第 3 条，用户 11-15 定甲）：「天下震恐」是氛围句，删；「人死城空」写成做什么 |
| Edicts | `Pillage.Desc` | 劫掠攻下的城，抢走财物。 | 劫掠攻下的城，夺取财物。 | 口语「抢走」 |
| Edicts | `Summon.Desc` | 把他召来当面谈，几句话能改他对王的看法。 | 召一个人当面谈话；谈话会改变他对吾神的看法。 | 口语「几句话能改」；称呼 |
| Edicts | `ForbidMarriage.Desc` | 不准这门婚事。 | 禁止这门婚事。 | 口语「不准」 |
| Edicts | `Separate.Desc` | 硬把一对拆开，两边都会记恨。 | 强行拆散一对人；两人都会记恨。 | 口语「硬把」 |
| Edicts | `Honeytrap.Desc` | 派人用情把他套住，套住了就听话。 | 派人引诱一个人；成功后，他对吾神更听令。 | 文案梳理第四节样例；称呼 |
| Edicts | `Hostage.Desc` | 拿他在乎的人当筹码，逼他就范。 | 扣押一个人在乎的人作为人质，迫使他听令。 | 口语「拿……当筹码、就范」 |
| Edicts | `ReleaseHostage.Desc` | 把扣着的人质放回去。 | 释放扣押的人质。 | 口语「放回去」 |
| Edicts | `AssignDuty.Desc` | 把首都派工、首都营建、传教、探索中的一件交给一个人办，到换人、他死或立了接手的机构为止。 | 把首都派工、首都营建、传教、探索中的一件指派给一个人负责，直到换人、他去世或设立接手的机构。 | 口语「交给一个人办、他死、立了」 |
| Edicts | `MoveFief.Desc` | 把一位封君的封地换到本国另一座王领的城。换好了他感恩，换差了他记恨。 | 把一位领主的封地换到本国另一座王领的城；新封地更好时他感激，更差时他记恨。 | 口语「换好了、换差了」 |
| Edicts | `PosthumousPeer.Desc` | 给已故的人追授一等爵。勾了世袭，继承人袭这一爵，没有封地。家族会记这份恩。 | 给已故的人追授一等爵；选择世袭时，继承人承袭这一爵，没有封地。家族会感念这份恩典。 | 口语「勾了」 |
| Edicts | `PromoteFirst.Desc` | 点名让他晋升时先拿理性之叶。他晋升了或死了就撤。 | 指定一个人晋升时优先分得理性之叶；他晋升或去世后撤销。 | 口语「点名让他、先拿、死了就撤」 |
| Edicts | `Evaluate.Desc` | 点一批官，教区署按差事办得怎样、有没有贪、在任几年，给出升一位阶、留任、罢官，王照准或逐个改。 | 选定一批神官，由教区署按差事成效、有无贪污、在任年数给出升一位阶、留任或罢官；吾神照准或逐个修改。 | 口语「点一批、办得怎样」；称呼 |
| Edicts | `Relief.Desc` | 派一个人押运国库的钱去一座城。钱到了，那座城几年里民心安稳些；押运的人可能私吞一部分。 | 派一个人押运国库的金币到一座城；送达后，那座城此后几年民心更稳。押运的人可能私吞一部分。 | 平白；「钱」写成金币 |
| Edicts | `Purchase.Desc` | 派一个人带国库的钱去集市或拍卖会，买指定的东西，花到预算为止，剩钱带回。 | 派一个人带国库的金币去集市或拍卖会购买指定的东西，用到预算为止，余款带回。 | 口语「花到、剩钱」 |
| Edicts | `Funeral.Desc` | 给这次临世期间去世的本国人赐一场葬礼。家族和生前好友会感念。 | 为这次临世期间去世的本国人举行葬礼；家族和生前好友会感念。 | 口语 |
| Edicts | `Release.Desc` | 把黯影地牢里的本国人放出来。他仍记着这回下狱。 | 把黯影地牢里的本国人放出；他仍记得这次下狱。 | 口语「记着这回」 |
| Edicts | `Pardon.Desc` | 免他的罪：放出黯影地牢，停掉罚俸和追缴，怨恨化成感恩。 | 赦免一个人的罪：放出黯影地牢，停止罚俸与追缴；他的怨恨转为感激。 | 口语「停掉、化成」 |
| Edicts | `RestorePeer.Desc` | 把削去的爵位还给他，最多还到原来那一等；封地另行封赏。 | 恢复一个人被削去的爵位，最高恢复到原来那一等；封地另行封赏。 | 口语「还给他」 |
| Edicts | `InspectCase.Desc` | 派圣职监察院的人查一卷案里的文书是真是假；查出不实的记进案卷，下一朝交定罪。 | 派圣职监察院的人查验一份祈愿中文书的真伪；查出不实的记入这份祈愿，下次临世交付定罪。 | 「卷案」界面上改叫祈愿（11-12）；「下一朝」→ 下次临世 |
| InstitutionDuties | `Duty.PromotionOrder.Name` | 排晋升先后 | 晋升排序 | 口语「排……先后」 |
| InstitutionDuties | `Duty.RecommendGenerals.Name` | 荐将 | 推荐将领 | 「荐将」是硬缩的两字 |
| InstitutionDuties | `Duty.CapitalLabor.Desc` | 每年把首都的人排进楼里的工作位和地块。负责的人会把好位置先给自己党里的人 | 每年安排首都居民到建筑与地块工作；负责人会优先安排本派的人。 | 面板口径；「党」照 Faction.Name 改「派」 |
| InstitutionDuties | `Duty.CapitalBuild.Desc` | 每年照建城规划给首都排一项新的楼或改良；王下的营建敕令排在最前 | 每年按建城规划为首都安排一项新建筑或改良；吾神下达的营建敕令最先执行。 | 口语「排」；称呼 |
| InstitutionDuties | `Duty.Preach.Desc` | 每年从负责人身边挑信徒以上的人出去传教 | 每年从负责人身边挑选信徒以上的人外出传教。 | 平白 |
| InstitutionDuties | `Duty.Explore.Desc` | 每年派人去神迹、落叶之地；挖到的东西归国库 | 每年派人前往神迹与落叶之地；所得归入国库。 | 口语「挖到的东西」 |
| InstitutionDuties | `Duty.Accounts.Desc` | 每年把少交、截留的城列成一卷年账，呈给王知悉 | 每年把少交、截留的城整理成一份年账，呈给吾神。 | 「知悉」是设计文档词（c3-ui-lessons 第 16 条）；「一卷」改「一份」 |
| InstitutionDuties | `Duty.PaySalaries.Desc` | 国库不够发俸时由它定先发谁；本党、位阶高的先拿，被欠的人记恨 | 国库不足时决定发放次序：本派与位阶高的先领，被拖欠的人记恨。 | 面板口径 |
| InstitutionDuties | `Duty.PromotionOrder.Desc` | 首都库的理性之叶先给谁：王点名的最先，其余由它排，本党的往前 | 决定首都库理性之叶的分配次序：吾神指定的最先，其余由主事排序，本派的人靠前。 | 口语；称呼 |
| InstitutionDuties | `Duty.Evaluate.Desc` | 每年考第三位阶以下的官，升一位阶、留任或降一位阶；被降的人记恨主事 | 每年考核第三位阶以下的神官：升一位阶、留任或降一位阶；被降的人记恨主事。 | 口语「考……的官」 |
| InstitutionDuties | `Duty.FillVacancies.Desc` | 每年补第三位阶以下的空缺；第三位阶以上和总督的空缺呈给王 | 每年补第三位阶以下的空缺；第三位阶以上与总督的空缺呈给吾神。 | 称呼 |
| InstitutionDuties | `Duty.Garrison.Desc` | 照边警和各城城防的缺口派人驻守 | 按边境警报与各城城防的缺口派人驻守。 | 「边警」是缩写 |
| InstitutionDuties | `Duty.RecommendGenerals.Desc` | 将军以上的位置空着时，荐一个人呈给王定 | 将军以上的圣职空缺时，推荐一人呈给吾神决定。 | 称呼；平白 |
| InstitutionDuties | `Duty.Trials.Desc` | 审黯影地牢里的人：第三位阶以下、罚俸罢官以下的自己判；死刑和第三位阶以上的拟好罪呈给王 | 审理黯影地牢里的人：第三位阶以下、罚俸或罢官以下的自行判决；死刑与第三位阶以上的拟定罪名呈给吾神。 | 口语「自己判、拟好罪」；称呼 |
| InstitutionDuties | `Duty.Inspect.Desc` | 每年巡察几座城，查账查贪 | 每年巡察几座城，核查账目与贪污。 | 口语「查账查贪」 |
| InstitutionDuties | `Duty.Impeach.Desc` | 把查出的贪、封君多拿写成弹劾呈给王；往往冲着敌对的朋党 | 把查出的贪污与领主多拿的部分写成弹劾，呈给吾神；多针对敌对的朋党。 | 口语「往往冲着」；称呼 |
| InstitutionDuties | `Duty.Watch.Desc` | 每年派人盯住几个对王怀恨的人、朋党的核心 | 每年派人监视对吾神怀恨的人和朋党的核心人物。 | 口语「盯住」；称呼 |
| InstitutionDuties | `Duty.TreasonReport.Desc` | 朋党要发难、有人谋反时，绕过内殿执事院直接报给王 | 朋党将要发难或有人谋反时，绕过内殿执事院直接报告吾神。 | 称呼 |
| InstitutionDuties | `Duty.SeekNeighbors.Desc` | 派一个人往还没认识的邻国走；走到就认识了 | 派一个人前往尚未结识的邻国；到达即建立联系。 | 口语「走到就认识了」 |
| InstitutionDuties | `Duty.Envoys.Desc` | 给认识了、还没有使节的国补派使节 | 为已结识、尚无使节的国家补派使节。 | 口语 |
| Policies | `Policy.Tax.Heavy.Description` | 上交国库升到三成；城更不安。国库和王室得利，城主和百姓记恨。 | 上交国库升到三成；城更不安。国库和圣座私库得利，城主和百姓记恨。 | 「王室」→ 圣座私库（机构改名 11-11） |
| Policies | `Policy.Tax.SingleWhip.Description` | 赋役折成金币：有市场的城多出金币，市场里每个干活的人也多出一点；经手的人更难贪。商人和奉纳署得利，胥吏记恨。 | 赋役折成金币：有市场的城多产金币，市场里每个在岗的人多产 0.5 金币；经手神官更难贪污。商人和奉纳署得利，胥吏记恨。 | 口语「干活的人、多出一点、经手的人更难贪」；补数（Policies.csv：SpecialistYield.Gold +0.5） |
| Policies | `Policy.Army.Colony.Description` | 边境城的麦田多产粮；城防更坚固。将领得利，奉纳署记恨。 | 边城（3 格内有别国领土）的农场多产粮；城防减伤更高。将领得利，奉纳署记恨。 | 写清「边境城」是哪些（BorderCity:3）；「城防更坚固」写成效果（WallReductionBonus） |
| Policies | `Policy.Teach.Tribute.Description` | 别国对我们看法更好；援助别国给得更多。宣教署得利，奉纳署记恨。 | 别国对本国的态度更好；援助别国的金币多五成。宣教署得利，奉纳署记恨。 | 「我们」改「本国」；补数（AidGoldPct +50） |
| Policies | `Policy.Office.Merit.Description` | 差事进度更快；差事过了期限没办成，承办的人罚俸。王和教区署得利，全体官员记恨。 | 差事进度更快；差事过了期限没办成，承办的人罚俸。吾神和教区署得利，全体神官记恨。 | 称呼（第四节第 1 条） |
| Policies | `Policy.Teach.Assimilate.Description` | 传教更快；新占的城对本国的认同每年多涨一点；新占的城不许封君世袭。王和宣教署得利，有爵的人记恨。 | 传教更快；新占的城对本国的认同每年多涨一点；新占的城不许领主世袭。吾神和宣教署得利，有爵的人记恨。 | 称呼 |
| Policies | `Policy.Peerage.Partition.Description` | 有封地的人死后封地分给诸子。王得利，嫡长子记恨。 | 有封地的人死后封地分给诸子。吾神得利，嫡长子记恨。 | 称呼 |
| Policies | `Policy.Peerage.Decline.Description` | 世袭一代降一等，分成跟着降；每次袭爵，继承的人都记王一笔。奉纳署和总督得利，有爵的人记恨。 | 世袭一代降一等，分成跟着降；每次袭爵，继承的人对吾神的恨意上升。奉纳署和总督得利，有爵的人记恨。 | 口语「记王一笔」；称呼 |
| ErrandKinds | `Watch.Name` | 监视大臣 | 监视神官 | 「神官」B7 起叫神官 |
| ErrandKinds | `Hostage.Name` | 以情为质 | 以亲为质 | 和敕令名「以亲为质」对不上 |
| ErrandKinds | `Scandal.Name` | 丑闻 | 揭发或掩盖丑闻 | 和敕令名一致 |
| ErrandKinds | `Rescue.Name` | 救人 | 营救 | 口语「救人」；和敕令名一致 |
| ErrandKinds | `Farm.Name` | 去格上工作 | 地块与建筑工作 | 口语「去格上工作」 |
| ErrandKinds | `Relocate.Name` | 搬家 | 迁居 | 口语「搬家」 |
| ErrandKinds | `Trade.Name` | 跑商 | 开辟商路 | 口语「跑商」；用户 11-15 定甲（四之二第 3 问，依据 Overlord 第 11 卷） |
| ErrandPlans | `Training.Duel.Name` | 找人比斗 | 与强者交手 | 口语「找人比斗」；用户 11-15 定甲（四之二第 4 问，依据 Overlord 第 5 卷） |
| ErrandPlans | `Preach.Friends.Name` | 结交熟人 | 结交当地人 | 口语「熟人」 |
| ErrandPlans | `Inspect.Open.Name` | 大张旗鼓 | 公开巡察 | 「大张旗鼓」看不出是做法 |
| ErrandPlans | `Inspect.Audit.Name` | 查账 | 核查账目 | 口语「查账」 |
| ErrandPlans | `Inspect.Pressure.Name` | 施压问话 | 施压讯问 | 口语「问话」 |
| ErrandPlans | `Inspect.Listen.Name` | 市井打听 | 市井查访 | 口语「打听」 |
| ErrandPlans | `Inspect.Informer.Name` | 买通线人 | 收买线人 | 口语「买通」 |
| ErrandPlans | `Watch.Buy.Name` | 收买身边人 | 收买亲信 | 口语「身边人」 |
| ErrandPlans | `Watch.Meet.Name` | 当面接头 | 秘密会面 | 口语「接头」 |
| ErrandPlans | `Proxy.Debt.Name` | 替他还债 | 代偿债务 | 口语「替他还债」 |
| ErrandPlans | `Proxy.Grudge.Name` | 借他的怨 | 利用其怨恨 | 口语「借他的怨」 |
| ErrandPlans | `Proxy.Leverage.Name` | 捏住把柄 | 掌握把柄 | 口语「捏住」 |
| ErrandPlans | `Bribe.Gift.Name` | 先送厚礼 | 厚礼开路 | 口语「先送」 |
| ErrandPlans | `Bribe.Middleman.Name` | 托人牵线 | 托人引荐 | 口语「牵线」 |
| ErrandPlans | `SowDiscord.Rival.Name` | 找他的竞争对手 | 联络其对手 | 口语「找他的」 |
| ErrandPlans | `SowDiscord.Wife.Name` | 从枕边下手 | 从配偶下手 | 「枕边」和下面「枕边风」重复 |
| ErrandPlans | `SowDiscord.Slow.Name` | 慢慢挑拨 | 长期挑拨 | 口语「慢慢」 |
| ErrandPlans | `SowDiscord.Maid.Name` | 买通侍女 | 收买侍女 | 口语「买通」 |
| ErrandPlans | `Rumor.Tavern.Name` | 酒馆放话 | 酒馆散布 | 口语「放话」 |
| ErrandPlans | `Rumor.Bard.Name` | 请吟游诗人唱 | 吟游诗人传唱 | 口语「请……唱」 |
| ErrandPlans | `Rumor.Let.Name` | 任它自己传 | 任其流传 | 口语「任它自己传」 |
| ErrandPlans | `Incite.Arms.Name` | 暗中送兵器 | 暗中输送兵器 | 口语「送」 |
| ErrandPlans | `Scandal.Servants.Name` | 收买下人 | 收买仆役 | 口语「下人」 |
| ErrandPlans | `Scandal.Letters.Name` | 截他的信 | 截取书信 | 口语「截他的信」 |
| ErrandPlans | `Scandal.Witness.Name` | 找人作证 | 寻找证人 | 口语「找人作证」 |
| ErrandPlans | `Hostage.Lure.Name` | 诱他出门 | 诱其出门 | 口语「诱他」 |
| ErrandPlans | `Hostage.Hide.Name` | 藏起来 | 隐匿人质 | 口语「藏起来」 |
| ErrandPlans | `Assassinate.Direct.Name` | 直接动手 | 正面行刺 | 口语「直接动手」 |
| OracleItems | `Oracle.Magician.Cups.Name` | 托管给机构 | 交由机构接手 | 口语「托管给」；判法是「机构接手」事件 |
| OracleItems | `Oracle.HighPriestess.Wands.Name` | 下一道密令或赐密折权 | 下达密令或赐密函之权 | 「密折」和敕令名「赐密函之权」对不上；「下一道」口语 |
| OracleItems | `Oracle.HighPriestess.Cups.Name` | 看心声 | 听心声 | 权能在界面上叫「听心声」（11-13） |
| OracleItems | `Oracle.Empress.Wands.Name` | 派去历练 | 历练 | 和敕令名一致 |
| OracleItems | `Oracle.Emperor.Cups.Name` | 任官 | 任命圣职 | 口语「任官」 |
| OracleItems | `Oracle.Emperor.Swords.Name` | 设机构、定主事 | 设立机构或任命主事 | 口语「设、定」 |
| OracleItems | `Oracle.Emperor.Pentacles.Name` | 任总督 | 任命总督 | 口语「任」 |
| OracleItems | `Oracle.Hermit.Wands.Name` | 现身 | 无处不在 | 权能名（00b 二之二：用权能名） |
| OracleItems | `Oracle.Hermit.Pentacles.Name` | 另封待袭的封地 | 改立袭爵 | 和敕令名一致；原文「另封待袭的封地」读不通 |
| OracleItems | `Oracle.HangedMan.Swords.Name` | 驳回一卷案 | 驳回一份祈愿 | 界面上「案卷」改叫祈愿（11-12） |
| OracleItems | `Oracle.HangedMan.Pentacles.Name` | 搁置一卷案 | 搁置一份祈愿 | 同上 |
| OracleItems | `Oracle.Moon.Wands.Name` | 召回或改旨 | 召回 | 和敕令名一致（第四节第 2 条） |
| OracleItems | `Oracle.Moon.Swords.Name` | 揭发或压下丑闻 | 揭发或掩盖丑闻 | 和敕令名一致 |
| OracleItems | `Oracle.Sun.Pentacles.Name` | 赏封地或改封 | 封地或改封 | 口语「赏」 |
| OracleItems | `Oracle.Judgement.Cups.Name` | 准一卷案 | 批准一份祈愿 | 口语「准一卷案」；祈愿 |
| OracleArcana | `HangedMan.Theme` | 不做 | 搁置 | 「不做」口语 |
| PlayerEvents | `Idle.Name` | 有人没命令 | 人物待命 | 口语「有人没命令」 |
| PlayerEvents | `Idle.Text` | 「{Subject}」在等你下令 | 「{Subject}」等待下令 | 去掉「你」（第四节第 5 条） |
| PlayerEvents | `Memorials.Name` | 急奏 | 紧急祈愿 | 「急奏」→ 祈愿（11-12）；「急」→ 紧急（00b） |
| PlayerEvents | `Memorials.Text` | 有 {Subject} 份急报待你御批（临世时批阅，或留中） | 有 {Subject} 份紧急祈愿待处理（临世时批阅，或搁置） | 急报 → 紧急；御批 → 批阅；留中 → 搁置（00b） |
| PlayerEvents | `Production.Text` | 「{Subject}」的生产队列空了 | 「{Subject}」的生产项为空 | 口语「队列空了」 |
| PlayerEvents | `Research.Text` | {Subject}没在研究 | {Subject}未选研究 | 口语「没在研究」 |
| PlayerEvents | `Starving.Name` | 饿肚子 | 粮食耗尽 | 口语「饿肚子」 |
| PlayerEvents | `Starving.Text` | 「{Subject}」存粮见底：选一个人饿死 | 「{Subject}」存粮耗尽：选一个人饿死 | 口语「见底」；后半句是规则，保留 |
| PlayerEvents | `Preached.Name` | 他国来传教 | 别国来传教 | 「他国」统一成「别国」 |
| PlayerEvents | `Preached.Text` | {Subject}传教，已经 {Count} 年 | {Subject}正在本国传教，已 {Count} 年 | 补全主语与地点 |
| PlayerEvents | `Promote.Name` | 能晋升 | 可晋升 | 口语「能晋升」 |
| PlayerEvents | `Promote.Text` | 「{Subject}」能晋升了 | 「{Subject}」可以晋升 | 口语「能晋升了」 |
| UnlockTexts | `ClearWoods.Text` | 本国领土里站在树林格上的人可以把树砍掉，换一笔生产力，记进这一格所属城的在建项目；砍一次用掉今年全部移动力 | 本国领土内站在树林格上的人可以砍伐树林，换得一笔生产力，计入这一格所属城的在建项目；砍伐一次用掉今年全部移动力 | 口语「把树砍掉、记进」 |
| UnlockTexts | `DrainMarsh.Text` | 排干沼泽，获得一定量粮食；此后该地块按底层地形计算产出 | 排干沼泽，换得一笔粮食；此后这块地按底层地形计算产出 | 「一定量」是模糊数（缺的数先查别自定），改「一笔」与上两条一致 |
| UnlockTexts | `HarvestCopper.Text` | 把领土里的铜收掉，换一笔金币进国库；铜随之消失 | 收获领土里的铜，换得一笔金币进国库；铜随之消失 | 口语「收掉」 |
| UnlockTexts | `HarvestStone.Text` | 把石料收掉，换一笔生产力算进在建项目；石料随之消失 | 收获石料，换得一笔生产力，计入在建项目；石料随之消失 | 同上 |
| UnlockTexts | `HarvestFarmBonus.Text` | 小麦、稻米收掉换粮食，玉米收掉换金币；资源随之消失 | 收获小麦、稻米换得粮食，收获玉米换得金币；资源随之消失 | 同上 |
| UnlockTexts | `FlatlandDash.Text` | 年初站在没有树林、雨林的平地上（不是丘陵），今年移动力 +1 | 年初站在没有树林、雨林的平地上（不含丘陵），今年移动力 +1 | 括号里「不是」改「不含」 |
| UnlockTexts | `TradeRoute.Name` | 跑商 | 商路 | 口语「跑商」；用户 11-15 定甲（四之二第 3 问） |
| UnlockTexts | `TradeRoute.Text` | 可以从城里派商人去别的城开商路，沿途自动修路，商路带来产出 | 可以从城里派商人到别的城开辟商路，沿途自动修路；商路带来产出 | 口语「去……开」 |
| UnlockTexts | `Missionary.Text` | 可以派人到他国城市附近传教，让城中居民改信本国的神 | 可以派人到别国城市附近传教，使城中居民改信本国的神 | 「他国」统一；口语「让」 |
| UnlockTexts | `BorderControl.Text` | 和平时期他国人物不能随意进入本国领土，除非本国向其开放边界；可与他国签订开放边界 | 和平时期别国人物不能随意进入本国领土，除非本国对其开放边界；可与别国签订开放边界 | 「他国」统一 |
| UnlockTexts | `GiftedSkillChoice.Text` | 非凡者的第一个术式槽，可从本途径神赐的六条术式中选择一条 | 晋升主教时，从本途径神赐的九条术式里选一条装进神赐槽 | **原文是旧规则**（第一个槽、六选一）；现在是主教的神赐槽、九选一（术式卡） |
| UnlockTexts | `LeafCallingPlus.Text` | 凝固理性时，叶子多落几处 | 凝固理性时，理性之叶落下的地点增加 | 口语「叶子多落几处」 |

## 二、缺说明的 6 道敕令（加键；用户 11-15 定甲：照三段写）

写法照四之二第 6 问甲：做什么 · 由谁承办或花什么 · 结果与代价；能不能下的条件放在点不了的原因里。规则都核过。

| 键 | 新 | 依据 |
| --- | --- | --- |
| `Edicts.Dismiss.Desc` | 撤掉一个人的全部圣职。同僚对吾神的畏惧上升，并轻视他。 | 敕令卡「新手法（C1-6）」 |
| `Edicts.Celebrate.Desc` | 举行一次庆典，花费国库 30 金币。本国人对吾神的尊敬上升；5 年内不能再举行。 | 同上（`Edicts.CelebrateRespect`，冷却 5 年） |
| `Edicts.GodWar.Desc` | 派一支编队（天使以上，最多 6 人）飞上星空层，讨伐降在地上的神。击败后，它坠落成一座新的神迹。 | 外神卡「神战」；新神迹见界面清单「树根与残骸」 |
| `Edicts.ShubExpedition.Desc` | 化身与亚当带一支编队（最多 8 人）远征莎布。 | 外神卡「远征莎布」；条件（禁制解开、亚当救出）归点不了的原因 |
| `Edicts.ReassignFief.Desc` | 世袭的领主去世后，改由另一个人承袭他的爵位与封地；占一道敕令。 | `EdictActions.cpp` 的袭爵（`InheritFief`） |
| `Edicts.ConfirmFiefHeir.Desc` | 批准袭爵祈愿：世袭领主去世后，由最年长的成年子女承袭爵位与封地；不占敕令次数。 | 同上；`Memorials.cpp` 的 `FiefVacant` 递祈愿 |

## 三、发现的脱节（不是文案能定的，报主会话）

| # | 什么 | 建议 |
| --- | --- | --- |
| 1 | `PlayerEvents` 里 5 种没人发出：`AdamChild`、`AdamOffer`（亚当之子 11-05 删）、`FaithUnrest`（信仰动荡 B6-1 删）、`BattleTurn`、`BattleTurnCity`（`PlayerEvents.cpp` 不产生；搜不到别处发出），共 10 键 | 删键，交写代码会话跑 `find_unused` 核实后删；本表没给它们写新文 |
| 2 | `EdictKinds.Kind.Pressure`（施压）：`Edicts.csv` 里没有一道敕令的种是它（施压四道 B8 删了） | 删键，或留给以后的施压手法 |
| 3 | `Edicts.AppointOffice`（任命御前重臣与监察官）：`Edicts.csv` 的 `Route` 是 `Delete`（待删） | 不改文案，随敕令删 |
| 4 | `Edicts.Explore.Desc` 与 `Edicts.SendExplore.Desc` 都是「派一队人去探索。」：前者是差事、后者当场出发，玩家分不出 | 两道都是下放给机构的（`Route` = `Delegated`），玩家不直接下；要分的话说明里写「差事 · 几年」与「当场出发」 |
| 5 | 机构办事里「荐将」「密报」「补缺」「对账」等的说明写了规则，但内容审核第 4 批记的是「没接」 | 说明照写，接上之前界面上标「未开始」 |

## 四、要用户定的

### 四之一、已定的（用户 11-15）

| # | 问题 | 定了 |
| --- | --- | --- |
| 1 | 说明里指主角写什么 | **甲：吾神**（第一、五节已照写） |
| 2 | 「改令」改名 | **召回**（按已有定案；第一节已照写） |
| 5 | 玩家事件里对玩家说「你」 | **甲：去掉人称**，写「等待下令」（第一节已照写） |
| 7 | 没人用的 11 键 | **甲：删**，交写代码的会话核实后删 |
| 3 | 跑商 | **甲：差事种类「开辟商路」、解锁「商路」**（用户 11-15，四之二） |
| 6 | 6 道缺说明的敕令 | **甲：三段写**（用户 11-15；第二节已照写） |
| 4 | 「找人比斗」 | **甲：与强者交手**（用户 11-15 确认；第一节已照写） |

### 四之二、按小说再设计（Overlord 第 0 ~ 16 卷）

**读了多少（如实）：** 文本是共享笔记里的 `overlord-txt/v00 ~ v16.txt`，约 780 万字节。没有通读任何一卷。按三组词检索，数了每个词在各卷出现几次，再按词抽读上下文片段（每段前后七八十字），共抽读约 130 段：

| 组 | 检索的词（括号里是 17 卷合计次数） | 抽读 |
| --- | --- | --- |
| 买卖与运货 | 商队（1）、商人（105）、行商（9）、通商（1）、贸易（20）、商会（2）、商路（0）、交易（79）、商团（0）、走商（0）、运货（15）、货物（10） | 约 40 段 |
| 比武与训练 | 比武（23）、切磋（1）、试炼（1）、训练（257）、模拟战（9）、对练（0）、锻炼（124）、修行（34）、特训（3）、过招（11）、比试（37）、决斗（11）、御前比武（11） | 约 55 段 |
| 下令怎么交代 | 下令（119）、命令（580）、吩咐（31）、交给你（66）、任务（146）、旨意（12）、敕令（4）、命你（13）、遵命（208） | 约 35 段 |

下面的依据只转述情节，不摘原文。功能字仍守 00b：平白、书面。

#### 第 3 问：「跑商」叫什么（`ErrandKinds.Trade.Name`、`UnlockTexts.TradeRoute.Name`）

**定案（用户 11-15）：甲。** 差事种类「开辟商路」，解锁「商路」。

书里的情况：「商队」「商路」几乎不出现（各 1 次、0 次）。至高者那一方谈买卖时说的是国与国之间建立往来、定下运输的路线：第 11 卷魔导王和矮人谈通商，先由魔导国替对方运货，以后再定下固定的交易路线。个人做买卖的说法是「行商」：第 16 卷化身扮成走村串户的卖货人，用货物和森林精灵的村子换东西；第 8 卷也有带货进城卖的人在城门排队受查。

| 做法 | 差事种类（`ErrandKinds.Trade`） | 解锁（`UnlockTexts.TradeRoute`） | 依据 |
| --- | --- | --- | --- |
| **甲（推荐）** | **开辟商路** | **商路** | 第 11 卷：国家出面开路线、先运货后定路线。本作这件差事就是派商人去别的城开一条商路、沿途修路，名字直接说出结果 |
| 乙 | 商队 | 商路 | 词平白，但书里几乎不用；只说是谁在走，看不出做什么 |
| 丙 | 行商 | 行商 | 第 16 卷、第 8 卷：个人带货买卖。本作的差事会留下一条长期的商路，不只是一次买卖，叫「行商」容易读成一次性的买卖 |

#### 第 4 问：历练的做法「找人比斗」叫什么（`ErrandPlans.Training.Duel.Name`）

**定案（用户 11-15）：甲。** 「与强者交手」；第一节已照写。

书里的情况：「切磋」只出现 1 次，「对练」0 次。常见的是三种：
- 和比自己强的人交手、借此变强：第 5 卷克莱姆一次次和战士长交手，想下次逼对方多拿出真本事。
- 竞技场上的公开比试：第 10 卷帝国斗技场为武王临时加了一场比试，满座观众。
- 自己人之间的模拟战：第 13 卷化身回想当年和同伴一起训练、拟战术；第 4、9、12 卷有模拟战。

同组的另三种做法叫「苦练筋骨」「钻研技法」「远行磨砺」，都是四字、写做法。

| 做法 | 新名 | 依据 | 注意 |
| --- | --- | --- | --- |
| **甲（推荐）** | **与强者交手** | 第 5 卷：跟更强的人过手来变强，正是这个做法要做的事 | 平白、写做法，和同组三个对得上 |
| 乙 | 斗技场比试 | 第 10 卷：竞技场上的公开比试 | 本作有「斗技场」「大斗技场」两种楼，但这个做法不读楼；名字会让玩家以为要先有斗技场 |
| 丙 | 模拟对战 | 第 13 卷：同伴之间的模拟战 | 偏「练战术」，和「找人比斗」原意（一对一打一场）有出入 |

#### 第 6 问：6 道缺说明的敕令怎么写

**定案（用户 11-15）：甲。** 三段写；定稿在第二节。

书里的情况：至高者下令时，交代的东西很稳定：
- 第 2 卷让马雷筑防：说要做什么、做到什么程度（准备周全、受攻时不能轻易失守）。
- 第 4 卷把赚来的钱袋交给雅儿贝德：说钱从哪来、拿去试什么。
- 第 6 卷派迪米乌哥斯：说派谁去、谁负责。
- 第 9 卷人类国王下令：点名谁当指挥、要做到什么。

都是「做什么 · 交给谁或花什么 · 要得到什么」，不讲条件，也不讲道理。这和 00b「说明第一句只写功能」一致。

| 做法 | 写法 | 依据 |
| --- | --- | --- |
| **甲（推荐）** | 三段：**做什么 · 由谁承办或花什么 · 结果与代价**；能不能下的条件不写进说明，放在点不了的原因（W2 的「需要：某某」） | 第 2、4、6、9 卷下令的交代方式 |
| 乙 | 两段：只写做什么与结果；承办人与花费留给谕令单 | 更短；但「花国库 30 金币」「编队最多几人」这类数玩家下令前就想知道 |
| 丙 | 甲的三段，再把条件写进说明末尾（「要禁制已解开」） | 一处看全；但和点不了的原因重复，条件一改要改两处 |

照甲写的 6 道（代码核过：`EdictActions.cpp`、`Memorials.cpp` 的袭爵祈愿；外神卡的神战、远征莎布；敕令卡的罢官、庆功）：

| 键 | 说明 |
| --- | --- |
| `Edicts.Dismiss.Desc` | 撤掉一个人的全部圣职。同僚对吾神的畏惧上升，并轻视他。 |
| `Edicts.Celebrate.Desc` | 举行一次庆典，花费国库 30 金币。本国人对吾神的尊敬上升；5 年内不能再举行。 |
| `Edicts.GodWar.Desc` | 派一支编队（天使以上，最多 6 人）飞上星空层，讨伐降在地上的神。击败后，它坠落成一座新的神迹。 |
| `Edicts.ShubExpedition.Desc` | 化身与亚当带一支编队（最多 8 人）远征莎布。 |
| `Edicts.ReassignFief.Desc` | 世袭的领主去世后，改由另一个人承袭他的爵位与封地；占一道敕令。 |
| `Edicts.ConfirmFiefHeir.Desc` | 批准袭爵祈愿：世袭领主去世后，由最年长的成年子女承袭爵位与封地；不占敕令次数。 |

第二节已换成这张表。

## 五、改名带出的键（用户 11-15 定 18 甲、19 甲：朝廷 → 教廷、官员 → 神官、官位与泛指的官职 → 圣职、臣子 → 神仆；泛指的大臣一并改神官）

zh-Hans 里这几个词共 10 处（官员 3、官职 2、臣子 2、大臣 3）。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `Policies.Policy.Office.Integrity.Description` | 官俸多三成；贪的少三成。官员得利，奉纳署记恨。 | 官俸多三成；贪污少三成。神官得利，奉纳署记恨。 | 改名；口语「贪的」 |
| Data | `Policies.Policy.Office.Collective.Description` | 贪的少三成；城更不安；告发的人多了；有人被判罪，家里的成年人一起罚俸。圣职监察院和戒律署得利，百姓和官员记恨。 | 贪污少三成；城更不安；告发的人增多；有人被判罪，家中成年人一起罚俸。圣职监察院和戒律署得利，百姓和神官记恨。 | 改名；口语「贪的、多了、家里的」 |
| Core | `Command.TalkBadLine` | 这一场没有这一句，或这句不是在场臣子说的 | 这一场没有这一句，或这句不是在场神仆说的 | 改名（点不了的原因归 W2，这里只改称呼） |
| YogAbilities | `Yog.NoSubject` | 那里没有本国的臣子 | 那里没有本国的神仆 | 改名 |

| 其余 6 处 | 去向 |
| --- | --- |
| `ErrandKinds.Watch.Name`「监视大臣」、`Edicts.Watch.Desc`「派人盯住一位大臣。」、`Policies.Policy.Office.Merit.Description`「全体官员」 | 已在第一节，新值跟着改成「监视神官」「派人监视一位神官。」「全体神官」 |
| `Enum.EAppointOfficeResult.NoOffice`「本国没有这个官职」 | 在 [W3](文案-W3-状态词与关系.md) 的表里，归那边 |
| `Prompt.Memo.Role`「替一个大臣……」 | 给大模型的提示词，玩家看不到，按文案梳理第二节不动 |
| `Data.csv` 第 1655 行「# 机构与官职」 | 注释行，玩家看不到，不用改 |

## 六、「封君」改「领主」带出的键（用户 11-15 定第 35 问甲：全游戏一律叫「领主」，「封地」「爵位」不改）

zh-Hans 里「封君」共 12 处。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Data | `Edicts.PromotePeer.Desc` | 给一位封君晋一等爵（男 → 子 → 伯 → 侯 → 公），封地分成跟着涨。 | 给一位领主晋一等爵（男 → 子 → 伯 → 侯 → 公），封地分成跟着涨。 | 第 35 问甲 |
| Data | `Edicts.DemotePeer.Desc` | 削一位封君一等爵；男爵再削就除爵，封地撤掉。 | 削一位领主一等爵；男爵再削就除爵，封地撤掉。 | 第 35 问甲 |
| Data | `PersonaTags.Origin.Lord.Name` | 封君之子 | 领主之子 | 第 35 问甲 |
| Data | `Policies.Policy.Tax.LandPoll.Description` | 人口增长要的粮少一些；巡察先查封地，封君多拿的更容易被查出。百姓得利，有爵的人记恨。 | 人口增长要的粮少一些；巡察先查封地，领主多拿的更容易被查出。百姓得利，有爵的人记恨。 | 第 35 问甲 |
| Data | `Policies.Policy.Land.Equal.Description` | 麦田多产粮、住房多一格；封君能多拿的少一半。百姓得利，有爵的人记恨。 | 麦田多产粮、住房多一格；领主能多拿的少一半。百姓得利，有爵的人记恨。 | 第 35 问甲 |
| Data | `Policies.Policy.Land.Laissez.Description` | 封地分成多一些，封君多拿得更多；城更不安。有爵的人得利，百姓和圣职监察院记恨。 | 封地分成多一些，领主多拿得更多；城更不安。有爵的人得利，百姓和圣职监察院记恨。 | 第 35 问甲 |

| 其余 6 处 | 去向 |
| --- | --- |
| `Edicts.MoveFief.Desc`、`Policies.Policy.Teach.Assimilate.Description`、`InstitutionDuties.Duty.Impeach.Desc` | 已在第一节，新值跟着改成「领主」 |
| `Command.EdictNoPeerage`、`Command.EdictCannotMoveFief` | 在 [W2](文案-W2-点不了的原因.md) 的表里，新值跟着改成「领主」 |
| `ModifierEffects.FiefSkimPct.Name`「封君多拿」 | 在 [W4b](文案-W4b-楼效果资源神迹星.md) 的表里，新值跟着改成「领主额外分成」 |

## 七、写百科查出的 5 处（主会话 11-15 转定）

写百科 1 时对文字表查出的叫法不一，主会话 11-15 定。「薪俸」统一成「俸禄」，和发俸、欠俸、罚俸对得上（术语表已是「俸禄」）。

| 表 | 键 | 旧 | 新 | 依据 |
| --- | --- | --- | --- | --- |
| Web | `Web.Report.Orders` | 谕令进展 | 敕令进展 | 「谕令」是旧叫法，现行术语是敕令 |
| Data | `CaseKinds.Case.Court.Name` | 朝局 | 教廷 | 朝廷已改教廷（第五节） |
| Core | `Obedience.Reason.Unpaid` | 欠我的薪俸迟迟未发 | 欠我的俸禄迟迟未发 | 薪俸 → 俸禄 |
| Data | `ModifierEffects.SalaryPct.Name` | 薪俸 | 俸禄 | 薪俸 → 俸禄 |
| Web | `Web.Edict.Pressure` | （缺键，谕令单的施压钮没有字） | 施压 | 新加键；`edicts.mjs` 已在读 |

| 其余 2 处 | 去向 |
| --- | --- |
| `Command.EdictNoSalary` | 在 [W2](文案-W2-点不了的原因.md) 2.3 的表里，新值的「薪俸」跟着改成「俸禄」 |
| `Demo.SaveBeforeStart` | 在 [W1](文案-W1-钮与状态.md) 的表里，新值改成「需要：选好首都并建城」（建首都时亚当当场生下第一人，不另等） |
