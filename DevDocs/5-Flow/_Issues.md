<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 挂起汇总

从各卡片的「挂起」一节汇总。取号：`py -3 Scripts/devdocs.py --next-issue`。关掉的从卡里删掉，记一行进 `Q-Closed.md`。

## BASE · 底座（21）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-002 | 美术按平顶画、游戏是尖顶：地面图要按尖顶重做或换算 | 待办 | [BASE.Hex](../2-Systems/BASE/六边形网格.md) | (旧 H-177) |
| Q-003 | 运行中切语言，内容表与存进世界的名字不跟着换 | 待定 | [BASE.Text](../2-Systems/BASE/文本.md) | (旧 H-176) |
| Q-004 | `FCivilization::UnlockedPathways` 有值但没人读（`HasPathway` 零调用方）：删掉或接上 | 待定 | [BASE.Civilization](../2-Systems/BASE/文明.md) | (旧 H-86) |
| Q-005 | 储物系统统一梳理：宝图、安抚物、特质以后还会更多，放哪、占不占格要一套规则 | 待设计 | [BASE.Items](../2-Systems/BASE/道具.md) | (旧 H-105) |
| Q-006 | 攀岩：古典时期能攀上一层断崖 | 待设计 | [BASE.Movement](../2-Systems/BASE/移动.md) | (旧 H-155) |
| Q-007 | 情报层（L1 / L2 / L3）要和星位图结合 | 待设计 | [BASE.Vision](../2-Systems/BASE/视野与认知.md) | (旧 H-156) |
| Q-008 | 日志面板加「战报」页签 | 待办 | [BASE.Chronicle](../2-Systems/BASE/编年史与世界事件.md) | (旧 H-164) |
| Q-009 | 胜利条件与结局呈现（撑住、终结莎布、犹格恢复清醒、主角登神都要后面时代的内容） | 待设计 | [BASE.Shell](../2-Systems/BASE/游戏流程.md) | (旧 H-162) |
| Q-010 | 默认镜头离得太远，人和怪物模型看不清 | 待办 | [BASE.Shell](../2-Systems/BASE/游戏流程.md) | (旧 H-165) |
| Q-011 | 日语界面观感（字形、字距、避头尾）攒到最后统一调 | 待办 | [BASE.Shell](../2-Systems/BASE/游戏流程.md) | (旧 H-178) |
| Q-012 | 日语版几个界面待用户实机看（外交、谈判桌等） | 待办 | [BASE.Shell](../2-Systems/BASE/游戏流程.md) | (旧 H-179) |
| Q-013 | 地图渲染的图层开关（`ToggleLayer` 与四个开关）零调用方 | 待定 | [BASE.Shell](../2-Systems/BASE/游戏流程.md) | (旧 H-90) |
| Q-039 | 犹格文明能建多座城后，失败条件「唯一的城没了」要改成「城全丢了」或另定 | 待定 | [BASE.Shell](../2-Systems/BASE/游戏流程.md) |  |
| Q-047 | 俘获：同一格的敌人把倒下的人俘获、送回俘获方最近的城；俘获后的身份、能不能赎回、占不占人口待定 | 待设计 | [BASE.Combat](../2-Systems/BASE/战斗.md) | (旧 H-143) |
| Q-059 | 身高与体重不相关，会出现 195cm / 48kg（体重应从身高推） | 待办 | [BASE.Person](../2-Systems/BASE/人.md) | (旧 H-22) |
| Q-060 | 角色 JSON 里空槽写成 "None" 而不是空串，外部工具会误读 | 待办 | [BASE.Person](../2-Systems/BASE/人.md) | (旧 H-73) |
| Q-061 | `Characters.json` 存成了 UTF-16（体积翻倍，外部脚本按 UTF-8 读会报错）；改编码前确认长跑出生池不受影响 | 待办 | [BASE.Person](../2-Systems/BASE/人.md) | (旧 H-74) |
| Q-071 | 关系网络落地后要接：精英会不会拒绝或拖延玩家的指令；强行献祭本国的人的后果 | 待设计 | [BASE.Network](../2-Systems/BASE/关系网络.md) | (旧 H-163) |
| Q-072 | 效果施加的十步顺序没有实测依据（改顺序会改随机序列，多半自己定一个写死） | 待定 | [BASE.Effects](../2-Systems/BASE/效果.md) | (旧 H-64) |
| Q-073 | 触发器的「生效次数」没有回报路径 | 待办 | [BASE.Effects](../2-Systems/BASE/效果.md) | (旧 H-69) |
| Q-074 | 存档文件 `XWSaveFile` 直接读写观感、美术参数（`XWLooks`、`XWRenderParams`）和布告日志（`XWNoticeLog`），是向表现层的 2 条调用；第 8 步认领表现层后才扫出来，耦合扫描因此比基线多 2 条（向上层、规则层各 +2），没有抬基线 | 待办 | [BASE.Save](../2-Systems/BASE/存档.md) |  |

## LAND · 横1 · 地块循环（27）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-014 | 神性升格存在地块上（`FTile` 正好 12 字节，要先腾位） | 待定 | [LAND.Tile](../2-Systems/LAND/地块.md) | (旧 H-15) |
| Q-015 | 灾害系统（洪水等）以后做 | 待设计 | [LAND.Tile](../2-Systems/LAND/地块.md) | (旧 H-141) |
| Q-016 | 战略资源要有容量上限（文明6 军营给容量） | 待设计 | [LAND.Resources](../2-Systems/LAND/资源.md) | (旧 H-111) |
| Q-017 | 电力系统（众神时代有电力，推翻了「电力没有」的旧规则） | 待设计 | [LAND.Resources](../2-Systems/LAND/资源.md) | (旧 H-102) |
| Q-018 | 神迹的剧情关卡做细（现在是闯关粗做版） | 待设计 | [LAND.Landmarks](../2-Systems/LAND/神迹.md) | (旧 H-129) |
| Q-019 | 建筑体系整套重做（已开线，计划在 `docs/基地/3-计划/建筑体系.md`） | 进行中 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-78) |
| Q-020 | 特色区域的作用整个换掉，新内容待设计 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-95) |
| Q-021 | 外交区建筑、城邦、影响力 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-113) |
| Q-022 | 剧院广场的传颂点数原本接忠诚度；忠诚度并入关系网络后要改接 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-114) |
| Q-023 | 政府广场：城主加值 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-116) |
| Q-024 | 天使居（原航空港）挂的驻留与调运两套新机制 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-117) |
| Q-025 | 工业区三栋重新分档 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-131) |
| Q-026 | 古典、中世纪密修所空出职能 | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-132) |
| Q-027 | 产出修正 `FYieldModifier`（「出身影响干活」的前置） | 待定 | [LAND.Yields](../2-Systems/LAND/产出.md) | (旧 H-14) |
| Q-028 | 文明6 有而本作没有的产出：旅游业绩、电力、外交支持 | 待定 | [LAND.Yields](../2-Systems/LAND/产出.md) | (旧 H-24) |
| Q-029 | 水域地块不可工作，等港口区域 | 待设计 | [LAND.Yields](../2-Systems/LAND/产出.md) | (旧 H-25) |
| Q-030 | 商人下水（远古近海涉水只给人走，商路寻路仍只走陆地） | 待设计 | [LAND.Trade](../2-Systems/LAND/商路.md) | (旧 H-140) |
| Q-051 | 第三方看宣战不分认不认识：所有别的文明一律扣关系值；有了「认识」之后改成只有认识的扣（`XWDiplomacy::Issue` 宣战分支） | 待办 | [LAND.Diplomacy](../2-Systems/LAND/外交.md) | (旧 H-152) |
| Q-052 | 交易里「人」这一项没做（人质、投奔），牵动途径、信仰、忠诚、继承 | 待设计 | [LAND.Diplomacy](../2-Systems/LAND/外交.md) | (旧 H-153) |
| Q-053 | 真人使者与间谍：要「人在外国城里、不算市民」的新状态 | 待设计 | [LAND.Diplomacy](../2-Systems/LAND/外交.md) | (旧 H-154) |
| Q-062 | 名字会重名（池子约 130 个）；家族落地时用姓氏解决 | 待设计 | [LAND.Family](../2-Systems/LAND/家族.md) | (旧 H-23) |
| Q-063 | 肤色与发色的关联很粗；血统关联随家族一起做 | 待设计 | [LAND.Family](../2-Systems/LAND/家族.md) | (旧 H-27) |
| Q-064 | 城主空缺期间要不要额外惩罚、城主被俘 / 城破时怎么办、玩家与 AI 的树有什么不同 | 待设计 | [LAND.Governor](../2-Systems/LAND/王与城主.md) | (旧 H-99) |
| Q-065 | 失控的人还挂着城主（失控者敌对，应算空缺、走继承） | 待办 | [LAND.Governor](../2-Systems/LAND/王与城主.md) | (旧 H-168) |
| Q-068 | 槽位系统整个待统一（公民槽位、巨作类槽位、特质槽位、储物格子） | 待设计 | [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | (旧 H-112) |
| Q-069 | 改良对改良、建筑读相邻加成、后面时代区域的规则行 | 待办 | [LAND.Adjacency](../2-Systems/LAND/区域相邻加成.md) | (旧 H-118) |
| Q-070 | 改良的科技追加产出（`FImprovementDef` 缺字段），连带魅力修正与发电量两个字段 | 待办 | [LAND.Improvements](../2-Systems/LAND/改良.md) | (旧 H-119) |

## YOG · 横2 · 犹格棋局（12）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-031 | 犹格被信奉之后的理性守恒没有验证过（审计跳过犹格） | 待办 | [YOG.Reason](../2-Systems/YOG/理性池.md) | (旧 H-32) |
| Q-032 | 理性池上限写死 100000：犹格迟早会疯，要和清醒度一起定标 | 待设计 | [YOG.Reason](../2-Systems/YOG/理性池.md) | (旧 H-81) |
| Q-033 | 三柱神里的莎布与奈亚本体在代码里不存在（亚当的途径还是占位 `Path.Shub`） | 待设计 | [YOG.Gods](../2-Systems/YOG/神.md) | (旧 H-82) |
| Q-034 | 亚当孕育时的完整 3D 捏人（现在是简化选人卡） | 待办 | [YOG.YogStart](../2-Systems/YOG/犹格开局.md) | (旧 H-169) |
| Q-040 | 星辰态的响动打折（`StarClamorRatio` 0.35）原本相对「落地全额」，落地那一档随化身删了，现在没有参照物 | 待设计 | [YOG.Clamor](../2-Systems/YOG/响动.md) | (旧 H-1) |
| Q-041 | 响动统一设计放在最后：来源、回落、压低、末日倒计时、阿撒托斯苏醒、主角复活上限一起看 | 待设计 | [YOG.Clamor](../2-Systems/YOG/响动.md) | (旧 H-174) |
| Q-042 | 谈崩（`bDefiant`）的后果没了：现在落不了地，只剩一个标记 | 待设计 | [YOG.OuterGods](../2-Systems/YOG/外神.md) | (旧 H-2) |
| Q-043 | 驱逐（`Banish`）的语义待重定：条件临时从 Walking 改判 Star，花的是犹格之力（整局九次） | 待设计 | [YOG.OuterGods](../2-Systems/YOG/外神.md) | (旧 H-3) |
| Q-044 | 打神 | 星空地图：拦截现在不开打；打神照地面战斗的准则；神陨落释放、登神汲取散落神性要不要留随它定（很后面） | [YOG.OuterGods](../2-Systems/YOG/外神.md) | 待设计 · (旧 H-142) |
| Q-045 | 神的死法：「消灭」随化身删除，状态机里没有陨落的来源（前期的怪物来自陨落的神，陨落要有来源） | 待设计 | [YOG.DivineState](../2-Systems/YOG/神的状态.md) | (旧 H-4) |
| Q-048 | 护教者「归正」：在本国城里把改信别神的人转回本国神（反向传教）；等有解锁节点的时代 | 待设计 | [YOG.Faith](../2-Systems/YOG/信仰与传教.md) | (旧 H-145) |
| Q-058 | 长期背离方向也反噬（人口一直超、放着异教徒、一直不献祭），不一定和手上的牌有关 | 待设计 | [YOG.Oracles](../2-Systems/YOG/神谕.md) | (旧 H-170) |

## AGENT · 横3 · 代行者（6）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-035 | 主角复活没有上限，「复活用完再死」这条失败不会发生 | 待设计 | [AGENT.Protagonist](../2-Systems/AGENT/主角能力.md) | (旧 H-173) |
| Q-036 | 安抚物与理性容量那几个数（基础件数、掷点效果、池子比例）的推导依据整个作废，要重新定 | 待设计 | [AGENT.Appeasement](../2-Systems/AGENT/安抚物.md) | (旧 H-59) |
| Q-049 | 「三个低一阶有机会赢一个高一阶」靠四维做不到：胜负主要看神性，神性上限相邻比越往上越平 | 待设计 | [AGENT.Sequence](../2-Systems/AGENT/序列与晋升.md) | (旧 H-147) |
| Q-050 | 准神的途径根源之力（类似核弹的战略手段）这次不做；领域在地图上的空间化随术式一起落 | 待设计 | [AGENT.Sequence](../2-Systems/AGENT/序列与晋升.md) | (旧 H-124) |
| Q-066 | 装备剩下的：完美以上的词条三层、成品在文明间交易、后期资源替代 | 待设计 | [AGENT.Equipment](../2-Systems/AGENT/装备与打造.md) | (旧 H-108) |
| Q-067 | 外观层的武器槽与模拟层的主手各存一套，会画面上拿弓、战斗里空手 | 待办 | [AGENT.Equipment](../2-Systems/AGENT/装备与打造.md) | (旧 H-50) |

## OUTER · 竖 · 外神谱系（3）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-037 | 神与途径的内容还写死在代码里，要迁进数据表 | 待办 | [OUTER.Pantheon](../2-Systems/OUTER/神谱与神的内容.md) | (旧 H-63) |
| Q-038 | 途径的「特色区域」全部待定 | 待设计 | [OUTER.Pathways](../2-Systems/OUTER/途径.md) | (旧 H-60) |
| Q-046 | 构筑池 C 级以上换算（剔除依赖率土专属机制的）；换算 C 级时加「C 级从古典开」的闸门 | 待办 | [OUTER.Skills](../2-Systems/OUTER/术式.md) | (旧 H-137) |

## DRIVE · 驱动（4）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-054 | 人设的人格模拟按荣格八维重定（等用户方案） | 待设计 | [DRIVE.LLM](../2-Systems/DRIVE/大模型.md) | (旧 H-160) |
| Q-055 | 服务器回空，重问一次后仍有约 6% 的请求失败（用户定先不管） | 待定 | [DRIVE.LLM](../2-Systems/DRIVE/大模型.md) | (旧 H-161) |
| Q-056 | 大模型部分统一优化先不做：交易答复、领袖说话、报纸复述、提示词、日语提示词（代码里剩下的 132 行中文都是提示词） | 待定 | [DRIVE.LLM](../2-Systems/DRIVE/大模型.md) | (旧 H-175) |
| Q-057 | AI 不会去提安宁度（改良奇珍、娱乐类建筑），多数城常年不安；民心并进关系网络后一起改 | 待办 | [DRIVE.RuleAI](../2-Systems/DRIVE/规则兜底.md) | (旧 H-167) |

## UI · 界面（1）

| 编号 | 标题 | 状态 | 卡片 | 备注 |
| --- | --- | --- | --- | --- |
| Q-001 | 文档工具认不出 `Move = 0,` 这种带赋值的枚举项，界面卡的 `issues` 写 `Move` 会报错（`Scripts/devdocs.py` 的 `command_verbs`）；修好后把 `Move` 补回本卡 | 待办 | [UI.PersonPanel](../3-Art/UI/人物面板.md) |  |
