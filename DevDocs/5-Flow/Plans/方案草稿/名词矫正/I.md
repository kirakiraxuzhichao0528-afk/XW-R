# 名词矫正 · I 批：人的东西（状态、心境、关系种类、角色词条）

> 依据：[名词矫正](../名词矫正.md)第三节规则；[A 批](A.md)；[骨架与关系网络](../系统梳理/骨架与关系网络.md)第四节（用户定的九类、约 74 种）；[术式与装备定稿](../世界模拟/内容-术式与装备.md)第二节（流派与状态）；[D7-7 角色词条清单](../虚无之前2.0-D7-7-角色词条清单.md)。只写名单，没改文字表。
> 键是 `Content/XW/Text/zh-Hans/*.csv` 的键；写「新」的是还没有的。按骨架定的九类删掉、并掉的种类（对头、宿敌、战友、猜疑、怀念、亡配偶、政治联姻、族人、排队入城、储君、政体职位、神选……）不列，删了就没了；官职、爵位、组织的具体名字在 G、H 批。

## 一、战斗状态（26 → 25）

| 键 | 旧名 | 新名 | 流派 | 理由 |
| --- | --- | --- | --- | --- |
| `Statuses.Silence.Name` | 沉默 | 不改 | 谋略 | — |
| `Statuses.Disarm.Name` | 缴械 | 不改 | 猛攻 | — |
| `Statuses.Stun.Name` | 眩晕 | 不改 | 通用 | — |
| `Statuses.Berserk.Name` | 混乱 | 不改 | 谋略 | — |
| `Statuses.Taunt.Name` | 嘲讽 | 不改 | 坚守 | — |
| `Statuses.HealBlock.Name` | 禁疗 | 不改 | 通用 | — |
| `Statuses.Bleed.Name` | 流血 | 不改 | 猛攻 | — |
| `Statuses.Curse.Name` | 诅咒 | **删** | — | 并进燃烧（定稿第二节） |
| `Statuses.Burn.Name` | 燃烧 | 不改 | 谋略 | — |
| `Statuses.Initiative.Name` | 先手 | 不改；**定稿、术式重排里的「先攻」统一改「先手」** | 迅击 | 一物一名；游戏里已经叫先手，D 级术式也叫「抢先手」 |
| `Statuses.Combo.Name` | 连击 | 不改 | 迅击 | — |
| `Statuses.Splash.Name` | 溅射 | 不改 | 猛攻 | — |
| `Statuses.Counter.Name` | 反击 | 不改 | 坚守 | — |
| `Statuses.Guard.Name` | 护卫 | 不改 | 坚守 | — |
| `Statuses.Dodge.Name` | 闪避 | 不改；**说明、词条里的「规避」统一改「闪避」** | 迅击 | 一物一名；「闪避」更通俗 |
| `Statuses.ControlImmune.Name` | 免控 | 不改 | 坚守 | — |
| `Statuses.Untargetable.Name` | 隐身 | 不改 | 迅击 | — |
| `Statuses.Immune.Disarm.Name` | 免缴械 | 不改 | 坚守 | — |
| `Statuses.Immune.HealBlock.Name` | 免禁疗 | 不改 | 坚守 | — |
| `Statuses.SkipPrepare.Name` | 跳过准备 | 不改 | 谋略 | — |
| `Statuses.Block.Name` | 格挡 | 不改 | 坚守 | — |
| `Statuses.Regen.Name` | 再生 | 不改 | 坚守 | — |
| `Statuses.FirstAid.Name` | 急救 | 不改 | 坚守 | — |
| `Statuses.Lifesteal.Name` | 吸血 | 不改 | 通用 | — |
| `Statuses.Cleanse.Name` | 净化 | 不改 | 通用 | — |
| `Statuses.Dispel.Name` | 驱散 | 不改 | 通用 | — |

战斗状态都是业内通行的白话，只删诅咒、统一两个说法。

## 二、关系种类（九类）

### 1 情感（人对人，数）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Affection.Name` | 好感 | 不改 | — |
| `RelationKinds.Dislike.Name` | 厌恶 | 不改 | 用户定留（合不来） |
| `RelationKinds.Trust.Name` | 信任 | 不改 | — |
| `RelationKinds.Respect.Name` | 尊敬 | 不改 | — |
| `RelationKinds.Contempt.Name` | 轻蔑 | 不改 | — |
| `RelationKinds.Fear.Name` | 畏惧 | 不改 | — |
| `RelationKinds.Gratitude.Name` | 感恩 | 不改 | 骨架文档简写成「恩」，界面写全 |
| `RelationKinds.Hatred.Name` | 仇恨 | **恨意** | 怨恨并进来以后，轻的受亏和深仇都在这一个数里；「仇恨」只说重的那头。到线（70）在说明里叫「深仇」 |
| `RelationKinds.Resentment.Name` | 怨恨 | 删（并进恨意） | 用户定 |
| `RelationKinds.Love.Name` | 爱慕 | 不改 | 骨架简写成「爱」 |
| `RelationKinds.Lust.Name` | 情欲 | 不改 | — |
| `RelationKinds.Rivalry.Name` | 竞争 | 不改 | — |

### 2 羁绊（人对人，身份）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Friend.Name` | 朋友 | 不改 | — |
| `RelationKinds.BestFriend.Name` | 挚友 | 不改 | — |
| `RelationKinds.SwornSibling.Name` | 结义 | **义兄弟（义姐妹）** | 「结义」是动作；身份按性别写，西幻的血誓兄弟也是这个意思 |
| `RelationKinds.Lover.Name` | 恋人 | 不改 | — |
| `RelationKinds.Soulmate.Name` | 挚爱 | 不改 | — |
| `RelationKinds.BloodFeud.Name` | 血仇 | 不改 | — |
| `RelationKinds.Favorite.Name` | 宠臣 | 不改 | — |
| `RelationKinds.Leverage.Name` | 把柄 | 不改 | — |
| `RelationKinds.Eyes.Name` | 耳目 | **密探** | 「耳目」是中式说法；西幻里给王递密信的人叫密探 |
| `RelationKinds.Hostage.Name` | 人质 | 不改 | — |
| `RelationKinds.MarriageBanned.Name` | 禁婚 | 不改 | — |

### 3 血缘与出身（人对人，事实）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Father.Name` · `Mother` | 父亲 · 母亲 | 不改 | — |
| `RelationKinds.Adoptive.Name` | 养父母 | 不改 | — |
| `RelationKinds.Spouse.Name` | 配偶 | 不改 | — |
| `RelationKinds.ExSpouse.Name` | 前配偶 | 不改（亡配偶并进来，离还是丧写在来由里） | 用户定 |
| `RelationKinds.Mentor.Name` | 师父 | 不改 | 入门的师门（B3） |
| 新 | — | 同乡 | 出生的城相同，现算 |
| 新 | — | 同期 | 同一年第一次当官，现算 |

### 4 组织与官爵（人对组织、城、国）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.FamilyMember.Name` 等 6 种成员 | 家族成员 · 派系成员 · 教派成员 · 差事成员…… | **成员** | 用户定并成通用的，组织种类决定是什么；界面写「某某家族成员」 |
| `RelationKinds.FamilyHead.Name` 等 4 种头 | 族长 · 派系头领 · 教派一级 · 差事队长 | **首领** | 同上；界面写「某某家族首领」时，家族那一种仍可显示成「族长」（见第四节分歧 2） |
| `RelationKinds.SectAide.Name` | 教派二级 | **副手** | 同上 |
| 新 | — | 官职 | 具体哪个官在 G 批 |
| 新 | — | 爵位 | 具体哪一等在 G 批 |
| `RelationKinds.Governs.Name` | 城主 | 不改 | — |
| `RelationKinds.Rules.Name` | 君主 | **王** | A 批：玩家看到的统一叫「王」 |

### 5 立场（人对国、神、王）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Identification.Name` | 认同 | 不改 | — |
| `RelationKinds.Citizen.Name` | 国民 | 不改 | — |
| `RelationKinds.Loyalty.Name` | 忠诚 | 不改 | — |
| `RelationKinds.Faith.Name` | 信仰 | 不改 | 人对神的信仰度；「信仰」这种产出并进神性后不再撞 |
| `RelationKinds.Dread.Name` | 恐惧（对神） | **畏神** | 和心境「恐惧」同名；骨架已用「畏神」 |
| `RelationKinds.Legitimacy.Name` | 正统性 | 不改 | 骨架写成「名分」，但「名分」是 11-01 文案校正改掉的旧名；一物一名用正统性（世界构造第十一节：现算，不另存，这一行可能随 B7 删） |
| `RelationKinds.Captive.Name` | 囚 | **被囚** | 一个字太短，句子里看不出是身份 |

### 6 自己（人对自己）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Grief.Name` | 悲痛 | **悲伤** | 骨架定的名；悲痛偏重，平时的难过也在这个数里 |
| `RelationKinds.Anger.Name` | 愤怒 | 不改 | — |
| `RelationKinds.Terror.Name` | 恐惧 | **惊惧** | 骨架定的名；和「畏惧」（对人）、「畏神」分开 |
| `RelationKinds.Joy.Name` | 喜悦 | 不改 | — |
| `RelationKinds.Despair.Name` | 绝望 | 不改 | — |
| `RelationKinds.AimLove.Name` | 个人目标：求爱 | **求爱** | 前缀拿掉，界面上放在「目标」一栏 |
| `RelationKinds.AimRevenge.Name` | 个人目标：复仇 | **复仇** | 同上 |
| `RelationKinds.AimRise.Name` | 个人目标：往上爬 | **求晋身** | 「往上爬」是口语 |
| `RelationKinds.AimWealth.Name` | 个人目标：敛财 | **求财** | 「敛财」带贬义，目标本身不分好坏 |
| `RelationKinds.AimFamily.Name` | 个人目标：护家 | **护家** | 前缀拿掉 |
| `RelationKinds.AimFaith.Name` | 个人目标：敬神 | **敬神** | 前缀拿掉；求注视并进来（用户定） |
| `RelationKinds.AimKnowledge.Name` | 个人目标：求知 | **求知** | 前缀拿掉 |
| `RelationKinds.Fondness.Name` | 喜爱 | 不改 | 好恶只留奇珍 |
| `RelationKinds.Aversion.Name` | 嫌恶 | 不改 | — |
| `RelationKinds.Attraction.Name` | 吸引 | **性向** | 这一种存的就是性向（人 → 男性 / 女性）；「吸引」看不出 |

### 7 神对人

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Gaze.Name` | 注视度 | 不改 | A 批 |
| `RelationKinds.Gazed.Name` | 被注视 | 不改 | — |
| `RelationKinds.Displeasure.Name` | 神的不满 | **神怒** | 只剩犹格对主角；两个字一看就懂 |
| `RelationKinds.Desire.Name` | 所爱 | **神所爱** | 「所爱」两字缩写；神所爱是说明里的通行写法 |

### 8 国对国

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| 新（24 种账并进来） | 对我宣战、送过礼、援助过我…… | **恩惠** | 用户定国与国的账并成恩、怨两个数；和人对人的「感恩」分开，用国家的说法 |
| 新（同上） | 占了我的城、对我违约、劫掠…… | **积怨** | 同上；来由写在来源里 |
| `RelationKinds.Approach*.Name` 5 种 | 态度：中立 · 友好 · 戒备 · 敌对 · 畏惧 | **态度**（一种，值是中立、友好、戒备、敌对、畏惧） | 骨架定并一种 |
| `RelationKinds.Met.Name` | 认识 | 不改 | — |
| `RelationKinds.Delegation.Name` | 代表团 | **使节** | B8 定使节是真人，驻对方首都 |
| `RelationKinds.Ally.Name` | 同盟 | 不改 | — |
| `RelationKinds.VassalOf.Name` | 附庸 | 不改 | — |
| `RelationKinds.Embargo.Name` | 禁运 | 不改 | — |

### 9 组织的资产

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `RelationKinds.Controls.Name` | 控制 | **领有** | 组织控制一座城；「控制」和战斗状态「控制」撞 |
| `RelationKinds.OrganOf.Name` | 隶属 | 不改 | — |
| `RelationKinds.StateChurchOf.Name` | 国教 | 看 D2 | 骨架列着，但教会整个删了（世界构造第十节），这一种多半跟着删 |

关系上挂的计数（一起打过几仗、欠的人情……）是说明文字，不进这一批；跟政体、特色删的那几种计数（做储君的年数、被格赫罗斯像吓过……）随 D 段删。

## 三、角色词条（D7-7，97 条）

规则：西幻、书面而通俗；口语、修仙、中式官场的说法换掉；和术语撞的照 A 批改。没列出的条目**不改**。全部是新键（角色词条还没有代码）。

### 要改的

| 键 | 类 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- | --- |
| 新（出身 2） | 出身 | 公侯之后 | 大贵族之后 | 爵位名在 G 批改西幻，这里不点名哪一等 |
| 新（出身 3） | 出身 | 小爵之后 | 小贵族之后 | 同上 |
| 新（出身 4） | 出身 | 封君之子 | 领主之子 | 西幻说法 |
| 新（出身 6） | 出身 | 高官之后 | 重臣之后 | 「高官」偏现代 |
| 新（出身 7） | 出身 | 小吏之后 | 书记员之后 | 「吏」是中式官场 |
| 新（出身 8） | 出身 | 将门之后 | 骑士之家 | 西幻 |
| 新（出身 9） | 出身 | 书香门第 | 学者之家 | 中式成语 |
| 新（出身 12） | 出身 | 祭司世家 | 司祭世家 | A 批：序列叫「司祭」，一物一名 |
| 新（出身 18） | 出身 | 匠户 | 工匠之家 | 「匠户」是中式户籍 |
| 新（出身 19） | 出身 | 商贾之后 | 商人之家 | 「商贾」偏文言 |
| 新（出身 22） | 出身 | 矿工家 | 矿工之家 | 和别的「某某之家」统一 |
| 新（出身 20、21、17） | 出身 | 渔家 · 猎户 · 农家 | 渔民之家 · 猎人之家 · 农人之家 | 同上 |
| 新（随机 5） | 随机 | 灵根深厚 | 天生凝聚 | 「灵根」是修仙说法；本作叫凝聚 |
| 新（随机 7） | 随机 | 天命所归 | 神选之材 | 中式；晋升加值大，「被神选中的材料」 |
| 新（随机 9） | 随机 | 病秧子 | 体弱多病 | 口语 |
| 新（随机 13） | 随机 | 短命相 | 早夭之兆 | 「相」是相术 |
| 新（随机 14） | 随机 | 经脉淤塞 | 凝聚迟滞 | 修仙、中医说法 |
| 新（随机 16） | 随机 | 手慢 | 手脚迟缓 | 口语、太短 |
| 新（随机 19） | 随机 | 猎魔胆 | 猎魔者的胆量 | 三个字读着断 |
| 新（随机 20） | 随机 | 攻城手 | 攻城好手 | 同上 |
| 新（随机 22） | 随机 | 没心没肺 | 无忧无虑 | 口语 |
| 新（随机 25） | 随机 | 反骨 | 桀骜不驯 | 「反骨」是相术 |
| 新（随机 26） | 随机 | 拼命三郎 | 不要命的人 | 中式口语 |
| 新（后天 6） | 后天 | 宦海沉浮 | 几起几落 | 中式官场 |
| 新（后天 7） | 后天 | 坐过牢 | 曾下狱 | 口语 |
| 新（后天 9） | 后天 | 罚过俸 | 曾被扣薪 | 口语；11-01 已把罚俸改成扣减薪俸 |
| 新（后天 10） | 后天 | 贪名 | 贪腐之名 | 两字缩写 |
| 新（后天 11、12） | 后天 | 京察优等 · 京察劣等 | 考评优等 · 考评劣等 | 「京察」是明代官场；对应的敕令名在 G 批 |
| 新（后天 13） | 后天 | 抗过命 | 曾抗命 | 口语 |
| 新（后天 15） | 后天 | 办砸过 | 曾误事 | 口语 |
| 新（后天 23） | 后天 | 俘虏过 | 曾被俘 | 口语 |
| 新（后天 27） | 后天 | 丧偶 | 失去挚爱 | 条件是挚爱死了（经历 `LostSoulmate`），不一定是配偶 |
| 新（后天 31） | 后天 | 闯过神迹 | 神迹征服者 | 神迹改成打赢堕天使守卫（世界构造第二层优化） |
| 新（后天 32） | 后天 | 神迹折翼 | 败于神迹 | 「折翼」容易和天使的翅膀混 |
| 新（后天 33） | 后天 | 某神的恩赐（藏） | 某神的恩赐 | 不改名，「藏」只是说明 |
| 新（后天 34） | 后天 | 被某神注视（藏） | 被某神注视 | 同上 |
| 新（后天 35） | 后天 | 熟手某岗 | 某行熟手 | 「岗」是专家岗的旧说法，专家岗删了 |
| 新（后天 37） | 后天 | 容纳某神的特质 | 称号（门之钥、拉莱耶之主……） | 世界构造第十四节：特质名改成称号 |

### 不改的（列名字，方便核对）

| 类 | 名字 |
| --- | --- |
| 出身 | 王室之后、城主之子、天使血脉、主教之子、信徒之家、异教之家、外神信众之子、无信之家、开国始祖、亚当亲生、灭国遗民、外邦人、战俘之后、罪人之后、遗孤、私生子、屠城遗民、平民 |
| 随机 | 天生神力、铜皮铁骨、过目不忘、身轻如燕、福寿绵长、手脚麻利、跛足、愚钝、体弱、噩梦缠身、莽撞、怕见血、多愁善感、喜怒无常、忠厚、神眷者、大器晚成 |
| 后天 | 宠臣、失宠、新贵、削爵之辱、复爵感恩、劫后余生、差事圣手、败露者、百战余生、九死一生、屠魔者、刽子手、救人者、被救的人、建城者、无家可归、背井离乡、被背叛、传教士、宝藏猎人、异化 |

## 四、有分歧的（主会话只拿这几条问用户）

| # | 问题 | 甲（推荐） | 乙 |
| --- | --- | --- | --- |
| 1 | 角色词条里的中式四字成语（天生神力、铜皮铁骨、过目不忘、身轻如燕、福寿绵长、多愁善感……）算不算「不够西幻」 | 不改：意思一看就懂，是通俗中文，不是中式制度 | 都换成西幻说法（比如「巨人之力」「铁石之躯」） |
| 2 | 组织的「首领」在家族里要不要照旧叫「族长」 | 照旧叫族长：家族的首领玩家最熟这个词；数据里仍是同一种 | 一律叫首领 |
| 3 | 「仇恨」改「恨意」 | 改：怨恨并进来以后这个数轻重都包括 | 不改，还叫仇恨 |
