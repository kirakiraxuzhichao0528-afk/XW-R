# 名词矫正 · F 批：术式

> 依据：[名词矫正](../名词矫正.md)第三节规则；[A 批](A.md)；[术式重排](../世界模拟/内容-术式重排.md)第四、五节（新名的来处）与第十节用户答复。只写名单，没改文字表。
> 键是 `Content/XW/Text/zh-Hans/Skills.csv` 的键；从率土参照补来的 26 条还没有 Id，键写「新（参照 Id）」。**旧名是游戏里现在显示的名字**（不是率土原名）。

## 一、这一批怎么核的

术式重排已经给中立池 125 条、神赐 63 条起了新名，这里用脚本把它们再过一遍：

| 查什么 | 结果 | 处理 |
| --- | --- | --- |
| 和率土战法库 600 条重名 | 4 条：横扫、冲锋、破甲、落雷 | 换成劈扫、冲阵、裂甲、唤雷 |
| 名字里带率土原名或宝物词条原名 | 流风回雪、寒霜铁甲、重整旗鼓、宣威、陷阵、慑心 | 换掉 |
| 中式典故、中式兵法和政治词 | 天问、凌霄、讨逆、废立、归墟、焚仓、奇计、登坛、三军、天诛（日式） | 换成西幻说法 |
| 领域是场所（「古典词 + 庭、殿、渊」或「某某之某某」） | 枪林阵、诸王战旗、寒霜铁甲、梦魇降临之夜、雾谷迷踪 不像地方 | 改成枪林之庭、诸王战旗之殿、冰甲寒庭、梦魇降临之殿、迷踪雾谷；其余 31 个领域都已是场所 |
| 中立池和神赐之间重名 | 0 | — |
| 和 E 批宝物词条重名 | 0（E 批已把「破甲」词条改成「破防」，「斩愈」改成「禁疗之刃」） | — |
| 品级递进 | D、C 两字三字直说（重劈、放血、举盾）；B 起四字；A、S 和神赐更中二 | 照重排 |

## 二、神赐的打法（21 种）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Playstyles.Yog.Borrow.Name` | 借门 | **借门施术** | 两字缩写，看不出是借别人的术式 |
| `Playstyles.Yog.Barrage.Name` | 万门连发 | 不改 | — |
| `Playstyles.Yog.Court.Name` | 门庭 | **门庭裁决** | 两字缩写；这一组是策略打人、恢复友方，裁决敌我 |
| `Playstyles.Slumber.Chaos.Name` | 乱梦 | 不改 | — |
| `Playstyles.Slumber.Nightmare.Name` | 梦魇 | 不改 | — |
| `Playstyles.Slumber.Sleepless.Name` | 无醒 | **长眠不醒** | 两字缩写 |
| `Playstyles.Yellow.Echo.Name` | 回声 | 不改 | — |
| `Playstyles.Yellow.Awe.Name` | 震慑 | 不改 | — |
| `Playstyles.Yellow.Banner.Name` | 举旗 | 不改 | — |
| `Playstyles.Deep.Onslaught.Name` | 怒涛强攻 | 不改 | — |
| `Playstyles.Deep.Waves.Name` | 连潮追击 | 不改 | — |
| `Playstyles.Deep.IronHull.Name` | 铁躯不沉 | 不改 | — |
| `Playstyles.Wind.Hunt.Name` | 追猎 | 不改 | — |
| `Playstyles.Wind.Thunder.Name` | 疾雷 | 不改 | — |
| `Playstyles.Wind.Bloodlust.Name` | 噬血 | 不改 | — |
| `Playstyles.Ember.Wildfire.Name` | 燎原 | 不改 | — |
| `Playstyles.Ember.Detonate.Name` | 引爆 | 不改 | — |
| `Playstyles.Ember.Embers.Name` | 余火护持 | 不改 | — |
| `Playstyles.Scale.Rebirth.Name` | 蜕皮回生 | 不改 | — |
| `Playstyles.Scale.Unyielding.Name` | 百战不屈 | **盘鳞不屈** | 术式重排第五节：带蛇的意思 |
| `Playstyles.Scale.Venom.Name` | 蚀毒 | 不改 | 用户定蚀毒照留谋略（重排第十节） |

撒托古亚、格赫罗斯的 6 种打法连同 18 条神赐删（用户定），不列。

## 三、术式逐条（188 条）

「池」是中立池或神赐（哪位神）；流派照重排。「不改」是游戏里现在的名字就是新名。

| 键 | 池 | 级 | 种类 | 流派 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `NeutralSkills.Skill.200638.Name` | 中立 | D | 主动 | 猛攻 | 猛击 | 重劈 | 低档直说做什么 |
| `NeutralSkills.Skill.200110.Name` | 中立 | D | 追击 | 猛攻 | 浴血 | 放血 | 低档直说做什么 |
| `NeutralSkills.Skill.200225.Name` | 中立 | D | 主动 | 猛攻 | 横扫 | 劈扫 | 「横扫」是率土原名 |
| `NeutralSkills.Skill.200192.Name` | 中立 | D | 被动 | 坚守 | 坚壁 | 盾墙 | 低档直说做什么 |
| `NeutralSkills.Skill.200212.Name` | 中立 | D | 主动 | 坚守 | 诱敌 | 挑衅 | 低档直说做什么 |
| `NeutralSkills.Skill.200134.Name` | 中立 | D | 主动 | 坚守 | 休整 | 歇息 | 低档直说做什么 |
| `NeutralSkills.Skill.200199.Name` | 中立 | D | 主动 | 坚守 | 慑服 | 威吓 | 低档直说做什么 |
| `NeutralSkills.Skill.200100.Name` | 中立 | D | 主动 | 迅击 | 流矢 | 疾矢 | 低档直说做什么 |
| `NeutralSkills.Skill.200108.Name` | 中立 | D | 追击 | 迅击 | 裂创 | 补刀 | 低档直说做什么 |
| `NeutralSkills.Skill.200231.Name` | 中立 | D | 被动 | 迅击 | 先驱 | 抢先手 | 低档直说做什么 |
| `NeutralSkills.Skill.200639.Name` | 中立 | D | 主动 | 谋略 | 心击 | 念击 | 低档直说做什么 |
| `NeutralSkills.Skill.200117.Name` | 中立 | D | 主动 | 谋略 | 火焰箭 | 引火 | 低档直说做什么 |
| `NeutralSkills.Skill.200200.Name` | 中立 | D | 主动 | 谋略 | 扰念 | 不改 | 不改 |
| `NeutralSkills.Skill.200735.Name` | 中立 | D | 主动 | 通用 | 索敌 | 驱邪 | 低档直说做什么 |
| `NeutralSkills.Skill.200113.Name` | 中立 | D | 主动 | 通用 | 吸血斩 | 嗜血 | 低档直说做什么 |
| `NeutralSkills.Skill.200635.Name` | 中立 | C | 主动 | 猛攻 | 疾驰 | 冲阵 | 「冲锋」是率土原名 |
| `NeutralSkills.Skill.200698.Name` | 中立 | C | 主动 | 猛攻 | 破甲 | 裂甲 | 「破甲」是率土原名 |
| `NeutralSkills.Skill.200227.Name` | 中立 | C | 主动 | 猛攻 | 虚招 | 卸兵 | 低档直说做什么 |
| `NeutralSkills.Skill.200666.Name` | 中立 | C | 主动 | 猛攻 | 扰袭 | 血刃 | 低档直说做什么 |
| `NeutralSkills.Skill.200697.Name` | 中立 | C | 主动 | 坚守 | 后撤 | 举盾 | 低档直说做什么 |
| `NeutralSkills.Skill.200239.Name` | 中立 | C | 主动 | 坚守 | 守护誓言 | 誓卫 | 低档直说做什么 |
| `NeutralSkills.Skill.200205.Name` | 中立 | C | 主动 | 坚守 | 坚定意志 | 不屈 | 低档直说做什么 |
| `NeutralSkills.Skill.200138.Name` | 中立 | C | 主动 | 坚守 | 治疗术 | 疗伤祷文 | 低档直说做什么 |
| `NeutralSkills.Skill.200759.Name` | 中立 | C | 主动 | 迅击 | 连环射 | 连射 | 低档直说做什么 |
| `NeutralSkills.Skill.200214.Name` | 中立 | C | 主动 | 迅击 | 闪身 | 不改 | 不改 |
| `NeutralSkills.Skill.200207.Name` | 中立 | C | 追击 | 迅击 | 致命一击 | 追命 | 低档直说做什么 |
| `NeutralSkills.Skill.200665.Name` | 中立 | C | 主动 | 迅击 | 抢先 | 抢步 | 低档直说做什么 |
| `NeutralSkills.Skill.200672.Name` | 中立 | C | 主动 | 谋略 | 闪电术 | 唤雷 | 「落雷」是率土原名 |
| `NeutralSkills.Skill.200118.Name` | 中立 | C | 主动 | 谋略 | 火油罐 | 火油 | 低档直说做什么 |
| `NeutralSkills.Skill.200213.Name` | 中立 | C | 主动 | 谋略 | 禁言术 | 禁言 | 低档直说做什么 |
| `NeutralSkills.Skill.200236.Name` | 中立 | C | 主动 | 谋略 | 幻象 | 不改 | 不改 |
| `NeutralSkills.Skill.200234.Name` | 中立 | C | 主动 | 通用 | 绊索陷阱 | 绊索 | 低档直说做什么 |
| `NeutralSkills.Skill.200219.Name` | 中立 | C | 主动 | 通用 | 驱散术 | 断愈 | 低档直说做什么 |
| `NeutralSkills.Skill.200099.Name` | 中立 | B | 主动 | 猛攻 | 铁蹄践踏 | 碎骨重锤 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200106.Name` | 中立 | B | 主动 | 猛攻 | 断钢斩 | 断钢之斩 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200833.Name` | 中立 | B | 主动 | 猛攻 | 战戟风暴 | 不改 | 不改 |
| `NeutralSkills.Skill.200978.Name` | 中立 | B | 主动 | 猛攻 | 恐吓重击 | 放血重击 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200226.Name` | 中立 | B | 领域 | 猛攻 | 长枪林阵 | 枪林之庭 | 领域是场所：「阵」不是地方 |
| `NeutralSkills.Skill.200139.Name` | 中立 | B | 主动 | 坚守 | 群体治愈 | 群疗之歌 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200632.Name` | 中立 | B | 被动 | 坚守 | 反击姿态 | 还击架势 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200913.Name` | 中立 | B | 主动 | 坚守 | 挑战怒吼 | 不改 | 不改 |
| `NeutralSkills.Skill.200787.Name` | 中立 | B | 被动 | 坚守 | 幸运护符 | 格挡架势 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200222.Name` | 中立 | B | 领域 | 坚守 | 荆棘庭院 | 不改 | 不改 |
| `NeutralSkills.Skill.200819.Name` | 中立 | B | 主动 | 迅击 | 狂战之怒 | 双刃连舞 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200931.Name` | 中立 | B | 主动 | 迅击 | 隐身术 | 影遁 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200109.Name` | 中立 | B | 追击 | 迅击 | 碎甲斩 | 追身破甲 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200976.Name` | 中立 | B | 追击 | 迅击 | 趁胜追斩 | 连追 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200224.Name` | 中立 | B | 领域 | 迅击 | 穷追猎场 | 疾猎场 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200116.Name` | 中立 | B | 主动 | 谋略 | 奥术风暴 | 秘术风暴 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200758.Name` | 中立 | B | 主动 | 谋略 | 连锁闪电 | 不改 | 不改 |
| `NeutralSkills.Skill.200722.Name` | 中立 | B | 追击 | 谋略 | 烈焰爆裂 | 火种引爆 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200107.Name` | 中立 | B | 主动 | 谋略 | 碎魂击 | 迷魂击 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200754.Name` | 中立 | B | 领域 | 谋略 | 凯歌战场 | 凯歌讲坛 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200217.Name` | 中立 | B | 主动 | 通用 | 净化之光 | 不改 | 不改 |
| `NeutralSkills.Skill.200132.Name` | 中立 | B | 追击 | 通用 | 灵魂汲取 | 不改 | 不改 |
| `NeutralSkills.Skill.200676.Name` | 中立 | A | 主动 | 猛攻 | 破城重锤 | 攻城巨锤 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200658.Name` | 中立 | A | 追击 | 猛攻 | 碎刃重斩 | 缴刃重斩 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200814.Name` | 中立 | A | 主动 | 猛攻 | 血河裂伤 | 不改 | 不改 |
| `NeutralSkills.Skill.200643.Name` | 中立 | A | 被动 | 猛攻 | 狂战之血 | 不改 | 不改 |
| `NeutralSkills.Skill.200721.Name` | 中立 | A | 主动 | 猛攻 | 断刃狂袭 | 不改 | 不改 |
| `NeutralSkills.Skill.200926.Name` | 中立 | A | 主动 | 猛攻 | 威压咆哮 | 猩红咆哮 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200289.Name` | 中立 | A | 被动 | 猛攻 | 先锋怒涛 | 不改 | 不改 |
| 新（参照 200834） | 中立 | A | 主动 | 猛攻 | — | 破军之戟 | 从率土参照补来，新起名（率土原名「人中吕布」不留） |
| 新（参照 200731） | 中立 | A | 主动 | 猛攻 | — | 冲锋号令 | 从率土参照补来，新起名（率土原名「全军突击」不留） |
| `NeutralSkills.Skill.200922.Name` | 中立 | A | 领域 | 猛攻 | 猎龙竞技场 | 不改 | 不改 |
| `NeutralSkills.Skill.200259.Name` | 中立 | A | 领域 | 猛攻 | 蓄锋演武场 | 演武圣场 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200644.Name` | 中立 | A | 被动 | 坚守 | 钢铁壁垒 | 不改 | 不改 |
| `NeutralSkills.Skill.200274.Name` | 中立 | A | 被动 | 坚守 | 挑衅之盾 | 不改 | 不改 |
| `NeutralSkills.Skill.200734.Name` | 中立 | A | 被动 | 坚守 | 不竭圣泉 | 不改 | 不改 |
| `NeutralSkills.Skill.200267.Name` | 中立 | A | 主动 | 坚守 | 圣光庇佑 | 圣光祷言 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200724.Name` | 中立 | A | 被动 | 坚守 | 铁卫之躯 | 不改 | 不改 |
| `NeutralSkills.Skill.200261.Name` | 中立 | A | 被动 | 坚守 | 不灭战魂 | 不改 | 不改 |
| `NeutralSkills.Skill.200844.Name` | 中立 | A | 主动 | 坚守 | 生命圣歌 | 不改 | 不改 |
| `NeutralSkills.Skill.200941.Name` | 中立 | A | 被动 | 坚守 | 背水战意 | 背水之盾 | 西幻、按品级递进 |
| 新（参照 200918） | 中立 | A | 被动 | 坚守 | — | 坚城守望 | 从率土参照补来，新起名（率土原名「天覆」不留） |
| `NeutralSkills.Skill.200674.Name` | 中立 | A | 领域 | 坚守 | 孤守城门 | 不改 | 不改 |
| `NeutralSkills.Skill.200816.Name` | 中立 | A | 领域 | 坚守 | 磐石要塞 | 不改 | 不改 |
| `NeutralSkills.Skill.200839.Name` | 中立 | A | 追击 | 迅击 | 影袭连斩 | 不改 | 不改 |
| `NeutralSkills.Skill.200949.Name` | 中立 | A | 被动 | 迅击 | 必中追猎 | 不改 | 不改 |
| `NeutralSkills.Skill.200673.Name` | 中立 | A | 主动 | 迅击 | 魔剑双袭 | 双影突袭 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200714.Name` | 中立 | A | 主动 | 迅击 | 万箭蔽日 | 蔽日箭雨 | 西幻、按品级递进 |
| 新（参照 200920） | 中立 | A | 被动 | 迅击 | — | 疾风之翼 | 从率土参照补来，新起名（率土原名「风扬」不留） |
| 新（参照 200923） | 中立 | A | 被动 | 迅击 | — | 先锋之翼 | 从率土参照补来，新起名（率土原名「虎翼」不留） |
| `NeutralSkills.Skill.200789.Name` | 中立 | A | 主动 | 迅击 | 复仇之舞 | 回旋刃舞 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200829.Name` | 中立 | A | 主动 | 迅击 | 弱点猎杀 | 猎弱之眼 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200208.Name` | 中立 | A | 追击 | 迅击 | 斩首一击 | 夺命追击 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200233.Name` | 中立 | A | 领域 | 迅击 | 疾驰冲锋道 | 不改 | 不改 |
| `NeutralSkills.Skill.200883.Name` | 中立 | A | 领域 | 迅击 | 云雾山岭 | 迷踪雾谷 | 领域是场所：地方放在后面 |
| `NeutralSkills.Skill.200953.Name` | 中立 | A | 主动 | 谋略 | 星辰禁锢 | 不改 | 不改 |
| `NeutralSkills.Skill.200826.Name` | 中立 | A | 主动 | 谋略 | 枯萎洪流 | 不改 | 不改 |
| `NeutralSkills.Skill.200683.Name` | 中立 | A | 主动 | 谋略 | 心智崩解 | 不改 | 不改 |
| `NeutralSkills.Skill.200127.Name` | 中立 | A | 主动 | 谋略 | 狂乱迷宫 | 不改 | 不改 |
| `NeutralSkills.Skill.200119.Name` | 中立 | A | 主动 | 谋略 | 陨火天降 | 不改 | 不改 |
| `NeutralSkills.Skill.200850.Name` | 中立 | A | 主动 | 谋略 | 梦魇低语 | 不改 | 不改 |
| `NeutralSkills.Skill.200977.Name` | 中立 | A | 主动 | 谋略 | 衰弱妖咒 | 衰弱妖焰 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200280.Name` | 中立 | A | 被动 | 谋略 | 咒文蓄能 | 不改 | 不改 |
| `NeutralSkills.Skill.200645.Name` | 中立 | A | 被动 | 谋略 | 秘法冥思 | 不改 | 不改 |
| `NeutralSkills.Skill.200959.Name` | 中立 | A | 领域 | 谋略 | 秘法修练塔 | 不改 | 不改 |
| `NeutralSkills.Skill.200249.Name` | 中立 | A | 领域 | 谋略 | 洞悉镜厅 | 不改 | 不改 |
| `NeutralSkills.Skill.200126.Name` | 中立 | A | 主动 | 通用 | 裁决之雷 | 不改 | 不改 |
| `NeutralSkills.Skill.200243.Name` | 中立 | A | 主动 | 通用 | 千变诡术 | 不改 | 不改 |
| `NeutralSkills.Skill.200982.Name` | 中立 | A | 主动 | 通用 | 恐惧凝视 | 不改 | 不改 |
| `NeutralSkills.Skill.200241.Name` | 中立 | A | 被动 | 通用 | 鼓舞号角 | 不改 | 不改 |
| `NeutralSkills.Skill.200253.Name` | 中立 | A | 被动 | 通用 | 诡术大师 | 不改 | 不改 |
| 新（参照 200881） | 中立 | A | 主动 | 通用 | — | 血禁之契 | 从率土参照补来，新起名（率土原名「面和心阋」不留） |
| `NeutralSkills.Skill.200647.Name` | 中立 | S | 主动 | 猛攻 | 一骑当千 | 千军覆灭 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200863.Name` | 中立 | S | 被动 | 猛攻 | 击势 | 破军之势 | 西幻、按品级递进 |
| `NeutralSkills.Skill.300209.Name` | 中立 | S | 被动 | 猛攻 | 霜甲成锋 | 霜锋不息 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200198.Name` | 中立 | S | 领域 | 猛攻 | 大赏三军 | 诸王战旗之殿 | 领域是场所 |
| `NeutralSkills.Skill.200900.Name` | 中立 | S | 被动 | 坚守 | 垒实迎击 | 不落壁垒 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200886.Name` | 中立 | S | 主动 | 坚守 | 三军之众 | 四重圣愈 | 「三军」是中式军语；一次恢复四下，名字直说 |
| `NeutralSkills.Skill.200757.Name` | 中立 | S | 被动 | 坚守 | 重整旗鼓 | 重振之歌 | 「重整旗鼓」是率土原名，也不是西幻 |
| `NeutralSkills.Skill.300208.Name` | 中立 | S | 领域 | 坚守 | 寒霜铁甲 | 冰甲寒庭 | 「寒霜铁甲」是率土原名；领域是场所 |
| `NeutralSkills.Skill.200980.Name` | 中立 | S | 追击 | 迅击 | 乘胜追击 | 乘胜连斩 | 西幻、按品级递进 |
| `NeutralSkills.Skill.300206.Name` | 中立 | S | 追击 | 迅击 | 流风回雪 | 回旋风雪 | 「流风回雪」是率土原名 |
| `NeutralSkills.Skill.200298.Name` | 中立 | S | 被动 | 迅击 | 七擒七纵 | 七影避锋 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200276.Name` | 中立 | S | 领域 | 迅击 | 除恶务尽 | 疾风圣殿 | 西幻、按品级递进 |
| `NeutralSkills.Skill.300205.Name` | 中立 | S | 主动 | 谋略 | 寒风摧胆 | 凛冬噬魂 | 和率土原名「寒风摧胆」只差一字 |
| `NeutralSkills.Skill.200800.Name` | 中立 | S | 被动 | 谋略 | 众谋不懈 | 万谋不辍 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200263.Name` | 中立 | S | 主动 | 谋略 | 火烧连营 | 焚营烈火 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200244.Name` | 中立 | S | 领域 | 谋略 | 正始之变 | 群智回响之庭 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200888.Name` | 中立 | S | 主动 | 通用 | 当阳桥 | 三重惊惧 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200801.Name` | 中立 | S | 主动 | 通用 | 利兵谋胜 | 利刃与慈光 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200784.Name` | 中立 | S | 被动 | 通用 | 桃园结义 | 誓约之环 | 西幻、按品级递进 |
| `NeutralSkills.Skill.200204.Name` | 中立 | S | 被动 | 通用 | 神兵天降 | 神兵降罚 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200279.Name` | 神赐·犹格 | A | 主动 | 谋略 | 奇门借术 | 借门之术 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200968.Name` | 神赐·犹格 | A | 主动 | 谋略 | 三环连计 | 三环连锁 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200962.Name` | 神赐·犹格 | A | 领域 | 谋略 | 回响万门廊 | 万门回响之廊 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200987.Name` | 神赐·犹格 | S | 被动 | 猛攻 | 千军夺帅·天罚之矢 | 天罚之矢 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200290.Name` | 神赐·犹格 | A | 被动 | 猛攻 | 九征不休 | 九门不休 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200966.Name` | 神赐·犹格 | S | 领域 | 猛攻 | 千门洞开处 | 千门洞开之所 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200283.Name` | 神赐·犹格 | S | 主动 | 谋略 | 独断江天 | 孤王裁断 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200999.Name` | 神赐·犹格 | A | 主动 | 谋略 | 清浊分明 | 清浊之门 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200023.Name` | 神赐·犹格 | S | 领域 | 谋略 | 门钥支配庭 | 不改 | 不改 |
| `SignatureSkills.Skill.200692.Name` | 神赐·克苏鲁 | S | 主动 | 谋略 | 鬼算千机 | 千机乱梦 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200652.Name` | 神赐·克苏鲁 | A | 主动 | 谋略 | 双姝乱心 | 双梦乱心 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200983.Name` | 神赐·克苏鲁 | S | 领域 | 谋略 | 乱梦迷魂宫 | 不改 | 不改 |
| `SignatureSkills.Skill.200973.Name` | 神赐·克苏鲁 | A | 主动 | 谋略 | 惊魇游说 | 惊魇低吟 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200974.Name` | 神赐·克苏鲁 | A | 主动 | 谋略 | 登坛惊魂 | 惊魂之台 | 「登坛」是中式说法 |
| `SignatureSkills.Skill.200603.Name` | 神赐·克苏鲁 | S | 领域 | 谋略 | 梦魇降临夜 | 梦魇降临之殿 | 领域是场所：「夜」不是地方 |
| `SignatureSkills.Skill.200805.Name` | 神赐·克苏鲁 | S | 主动 | 谋略 | 未酬之智·天问 | 深渊之问 | 「天问」是屈原篇名，中式典故 |
| `SignatureSkills.Skill.200002.Name` | 神赐·克苏鲁 | A | 主动 | 谋略 | 乱世百厄 | 百厄降世 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200737.Name` | 神赐·克苏鲁 | S | 领域 | 谋略 | 长眠无醒殿 | 不改 | 不改 |
| `SignatureSkills.Skill.200984.Name` | 神赐·哈斯塔 | S | 主动 | 猛攻 | 恩威并施·天下归心 | 王之回声 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200273.Name` | 神赐·哈斯塔 | A | 主动 | 猛攻 | 随心搅局 | 搅局者 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200282.Name` | 神赐·哈斯塔 | S | 领域 | 猛攻 | 黄衣回音剧场 | 不改 | 不改 |
| `SignatureSkills.Skill.200986.Name` | 神赐·哈斯塔 | S | 追击 | 迅击 | 凌霄盛怒斩 | 破空怒斩 | 「凌霄」是中式说法 |
| `SignatureSkills.Skill.200623.Name` | 神赐·哈斯塔 | A | 主动 | 迅击 | 锦驹惊敌 | 惊驹 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200257.Name` | 神赐·哈斯塔 | S | 领域 | 迅击 | 定命审判庭 | 不改 | 不改 |
| `SignatureSkills.Skill.200287.Name` | 神赐·哈斯塔 | A | 主动 | 猛攻 | 举旗讨逆 | 讨伐之旗 | 「讨逆」是中式政治词 |
| `SignatureSkills.Skill.200680.Name` | 神赐·哈斯塔 | A | 主动 | 猛攻 | 扬威挑阵 | 不改 | 不改 |
| `SignatureSkills.Skill.200989.Name` | 神赐·哈斯塔 | A | 领域 | 猛攻 | 王旗不倒之城 | 不改 | 不改 |
| `SignatureSkills.Skill.200021.Name` | 神赐·达贡 | S | 主动 | 猛攻 | 银鳞苍龙破阵 | 银鳞破阵 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200070.Name` | 神赐·达贡 | S | 主动 | 猛攻 | 千刃红莲阵 | 千刃红潮 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200739.Name` | 神赐·达贡 | A | 领域 | 猛攻 | 怒潮倒灌渊 | 不改 | 不改 |
| `SignatureSkills.Skill.200065.Name` | 神赐·达贡 | A | 追击 | 猛攻 | 破阵狂澜 | 不改 | 不改 |
| `SignatureSkills.Skill.200948.Name` | 神赐·达贡 | A | 追击 | 猛攻 | 怒涛袭矢 | 不改 | 不改 |
| `SignatureSkills.Skill.200255.Name` | 神赐·达贡 | S | 领域 | 猛攻 | 千叠浪回廊 | 不改 | 不改 |
| `SignatureSkills.Skill.200297.Name` | 神赐·达贡 | A | 被动 | 坚守 | 蛮王铁躯 | 不改 | 不改 |
| `SignatureSkills.Skill.200843.Name` | 神赐·达贡 | A | 被动 | 坚守 | 千疮铁骨 | 不改 | 不改 |
| `SignatureSkills.Skill.200015.Name` | 神赐·达贡 | S | 领域 | 坚守 | 不沉渊之城 | 不改 | 不改 |
| `SignatureSkills.Skill.200292.Name` | 神赐·伊塔库亚 | S | 追击 | 迅击 | 万军取首·天诛 | 猎首天罚 | 「天诛」是日式说法 |
| `SignatureSkills.Skill.200885.Name` | 神赐·伊塔库亚 | A | 追击 | 迅击 | 宣威连斩 | 风啸连斩 | 「宣威」是率土原名里的词 |
| `SignatureSkills.Skill.200930.Name` | 神赐·伊塔库亚 | S | 领域 | 迅击 | 御风逐猎场 | 不改 | 不改 |
| `SignatureSkills.Skill.200955.Name` | 神赐·伊塔库亚 | S | 主动 | 迅击 | 疾雷破空·万钧 | 万钧疾雷 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200019.Name` | 神赐·伊塔库亚 | A | 被动 | 迅击 | 红颜连斩 | 雷影双击 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200027.Name` | 神赐·伊塔库亚 | S | 领域 | 迅击 | 疾雷无阻境 | 不改 | 不改 |
| `SignatureSkills.Skill.200927.Name` | 神赐·伊塔库亚 | A | 主动 | 迅击 | 关西连锋 | 狼群连锋 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200944.Name` | 神赐·伊塔库亚 | A | 主动 | 迅击 | 鸷狼噬击 | 不改 | 不改 |
| `SignatureSkills.Skill.200961.Name` | 神赐·伊塔库亚 | S | 领域 | 迅击 | 迅者噬血场 | 不改 | 不改 |
| `SignatureSkills.Skill.200694.Name` | 神赐·克图格亚 | S | 主动 | 谋略 | 风卷业火燎原 | 燎原之风 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200857.Name` | 神赐·克图格亚 | A | 主动 | 谋略 | 废立双咒 | 双生烈焰 | 「废立」是中式政治词 |
| `SignatureSkills.Skill.200254.Name` | 神赐·克图格亚 | S | 领域 | 谋略 | 劫火燎原野 | 不改 | 不改 |
| `SignatureSkills.Skill.200251.Name` | 神赐·克图格亚 | S | 追击 | 迅击 | 焚天业火·归墟 | 焚天终焰 | 「归墟」是中式典故 |
| `SignatureSkills.Skill.200247.Name` | 神赐·克图格亚 | A | 主动 | 迅击 | 焚仓火计 | 远焰追袭 | 「焚仓」是中式兵法说法；这条打最远的敌人 |
| `SignatureSkills.Skill.200270.Name` | 神赐·克图格亚 | S | 领域 | 迅击 | 烙罪祭火坛 | 不改 | 不改 |
| `SignatureSkills.Skill.200090.Name` | 神赐·克图格亚 | A | 主动 | 谋略 | 奇计迭火 | 连环火咒 | 「奇计」是中式兵法说法 |
| `SignatureSkills.Skill.200092.Name` | 神赐·克图格亚 | A | 主动 | 谋略 | 绯蝶愈焰 | 不改 | 不改 |
| `SignatureSkills.Skill.200264.Name` | 神赐·克图格亚 | S | 领域 | 谋略 | 不熄薪火堂 | 不改 | 不改 |
| `SignatureSkills.Skill.200030.Name` | 神赐·伊格 | S | 主动 | 坚守 | 九霄龙诏·涤尘 | 蜕鳞涤尘 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200997.Name` | 神赐·伊格 | A | 主动 | 坚守 | 绝唱回春 | 不改 | 不改 |
| `SignatureSkills.Skill.200016.Name` | 神赐·伊格 | S | 领域 | 坚守 | 万蜕重生宫 | 不改 | 不改 |
| `SignatureSkills.Skill.200288.Name` | 神赐·伊格 | S | 被动 | 坚守 | 百战不灭之躯 | 盘鳞不灭之躯 | 西幻、按品级递进 |
| `SignatureSkills.Skill.200939.Name` | 神赐·伊格 | A | 被动 | 坚守 | 陷阵不屈 | 铁鳞蛇心 | 「陷阵」是率土宝物原名 |
| `SignatureSkills.Skill.200991.Name` | 神赐·伊格 | S | 领域 | 坚守 | 千创不朽庭 | 不改 | 不改 |
| `SignatureSkills.Skill.200008.Name` | 神赐·伊格 | A | 主动 | 谋略 | 天罚咒蚀 | 蛇神毒焰 | 诅咒并进燃烧，名字跟着改 |
| `SignatureSkills.Skill.200610.Name` | 神赐·伊格 | A | 主动 | 谋略 | 逆毒慑心 | 逆鳞毒牙 | 「慑心」是率土宝物原名 |
| `SignatureSkills.Skill.200020.Name` | 神赐·伊格 | A | 领域 | 谋略 | 蚀心毒沼狱 | 不改 | 不改 |

**删掉的不列：** 中立池没排进来的 97 条、只有名字的 S 级 38 条、自带池其余 77 条、两位删掉的神 18 条（术式重排第七节）。

## 四、有分歧的（主会话只拿这几条问用户）

| # | 问题 | 甲（推荐） | 乙 |
| --- | --- | --- | --- |
| 1 | 和率土同名的常用词（横扫、冲锋、破甲、落雷）也算「率土原名」要换吗 | 换：规则是看得出来自率土的都换，这几个正好和率土同名 | 不换：这是通用词，不算率土的 |
| 2 | 神赐打法里两个字的名字（乱梦、梦魇、追猎、疾雷、噬血、燎原、引爆、回声、震慑、举旗、蚀毒）要不要都补成四个字 | 不补：这几个一看就懂；只改看不懂的借门、门庭、无醒 | 都补成四个字，和「怒涛强攻」那一组一样长 |
