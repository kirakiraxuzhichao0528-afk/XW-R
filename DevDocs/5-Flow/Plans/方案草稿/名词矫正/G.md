# 名词矫正 · G 批：操作

> 依据：[名词矫正](../名词矫正.md)第三节规则、第六节用户的答复；[A 批](A.md)（敕令、差事、献祭、国……以它为准）；[H 批](H.md)（机构名）；[D7-2 敕令](../虚无之前2.0-D7-2-敕令.md)第五节（22 种）、第七节（下放）、第八节（御批）；世界构造第十二节。只写名单，没改文字表。
> 手法的键是 `Content/XW/Text/zh-Hans/Data.csv` 的 `Edicts.<Id>.Name`；22 种和八门是新东西，键写「新」。D7-2 定删的（封城、解除封城、执行神谕、欺瞒神谕、献祭了结神谕、指派专家）和政体那几道（任命御前重臣与监察官）不列。

## 一、怎么起的

| 规矩 | 这一批怎么用 |
| --- | --- |
| 动作名就是动词 | 按钮、手法都用「做什么」两三个字；不用「京察」「宽宥」这类文言 |
| 八门跟机构 | 门名和 H 批机构管的事对得上：任官、国库、礼仪、军务、刑狱、营造、巡察，加王自己的「国策」 |
| 已经通的不改 | 宣战、议和、结盟、联姻、赏赐、处死……都看得懂，不为改而改 |

## 二、八门（敕令页的分页）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| 新 | 诏 | 国策 | 只有立、撤国策；「诏」是中国皇帝的 |
| 新 | 吏 | 任官 | 对应任官司 |
| 新 | 户 | 钱粮 | 对应国库司；直说 |
| 新 | 礼 | 礼仪与外交 | 婚事、大典、通好、盟约、施压都在这门 |
| 新 | 兵 | 军务 | 对应军务司 |
| 新 | 刑 | 刑狱 | 对应刑狱司 |
| 新 | 工 | 营造 | 对应营造司 |
| 新 | 察 | 巡察与密谋 | 查办归巡察院，密谋归影卫 |

## 三、22 种

| 门 | 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- | --- |
| 国策 | 新 | 国策 | 国策 | 不改 |
| 任官 | 新 | 任免 | 任免 | 不改 |
| 任官 | 新 | 封赏 | 封赏 | 不改 |
| 任官 | 新 | 培养 | 栽培 | 和星「栽培之道」一个说法 |
| 任官 | 新 | 京察 | 考绩 | 「京察」是明朝专名；直说考官员的政绩 |
| 钱粮 | 新 | 拨款 | 拨款 | 不改 |
| 钱粮 | 新 | 采买 | 采买 | 不改 |
| 礼仪与外交 | 新 | 大典 | 庆典 | 「大典」偏帝制；改元、宣捷、赐葬都是庆典或典礼 |
| 礼仪与外交 | 新 | 婚事 | 婚事 | 不改 |
| 礼仪与外交 | 新 | 通好 | 邦交 | 和 H 批面板「邦交」一致 |
| 礼仪与外交 | 新 | 盟约 | 盟约 | 不改 |
| 礼仪与外交 | 新 | 施压 | 施压 | 不改 |
| 军务 | 新 | 出征 | 出征 | 不改 |
| 军务 | 新 | 战和 | 宣战与议和 | 「战和」两字缩写 |
| 军务 | 新 | 挑战神迹 | 讨伐神迹 | 去打神迹里的堕天使守卫；「挑战」偏比赛 |
| 刑狱 | 新 | 下狱 | 下狱 | 不改 |
| 刑狱 | 新 | 定罪 | 判罪 | 更白话 |
| 刑狱 | 新 | 宽宥 | 赦免 | 「宽宥」是文言 |
| 营造 | 新 | 营建 | 营建 | 不改 |
| 营造 | 新 | 建城 | 建城 | 不改 |
| 巡察与密谋 | 新 | 查办 | 稽查 | 和「巡察」分开：巡察是一城，稽查是一件事；也可都叫「巡察」，见分歧 1 |
| 巡察与密谋 | 新 | 密谋 | 密谋 | 不改 |

## 四、手法

### 任官、钱粮

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Edicts.Appoint.Name` | 任免 | 任命 | 手法是「任命」，种是「任免」 |
| `Edicts.Demote.Name` | 贬黜 | 降职 | 「贬黜」文言 |
| 新 | 罢免官职 | 罢官 | 短而清楚 |
| `Edicts.GrantSecretMemorial.Name` | 准许密函直呈 | 赐密函之权 | 原名太长 |
| 新 | 指派功能（首都排产、传教、探索） | 指派专人 | 世界构造第十一节：没立机构由被指派的人办 |
| `Edicts.Reward.Name` | 赏赐 | 赏赐 | 不改 |
| `Edicts.GiftLuxury.Name` | 赐奇珍 | 赐奇珍 | 不改 |
| `Edicts.GrantAppeasement.Name` | 赐安抚物 | 赐安抚物 | 不改（A 批「安抚物」待定，跟着它） |
| `Edicts.Favor.Name` · `Unfavor.Name` | 宠信 · 收回宠信 | 恩宠 · 收回恩宠 | 「宠信」偏帝制；和顶栏「恩」一套 |
| `Edicts.Enfeoff.Name` | 分封领地 | 封爵与封地 | 手法合了封爵、晋爵、封地、改封 |
| 新 | 晋爵 · 改封 · 追封 | 晋爵 · 改封 · 追授爵位 | 跟 H 批 |
| `Edicts.Training.Name` | 历练 | 历练 | 不改 |
| 新 | 点名优先晋升 | 优先晋升 | 短 |
| `Edicts.Subsidize.Name` | 拨款 | 拨给城 | 种叫拨款，手法写拨给谁 |
| 新 | 赈济 | 赈济 | 不改 |
| `Edicts.PrivyGrant.Name` | 拨款入王室私库 | 拨入私库 | 短 |

### 礼仪与外交

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Edicts.ChangeEra.Name` | 开启新纪元 | 立新纪年 | 改元的西幻说法；「开启新纪元」和时代更替撞 |
| 新 | 宣捷 · 赐葬 | 庆功 · 赐葬礼 | 「宣捷」文言 |
| `Edicts.ArrangeMarriage.Name` | 赐婚 | 赐婚 | 不改 |
| `Edicts.ForbidMarriage.Name` | 禁婚 | 禁婚 | 不改 |
| `Edicts.Separate.Name` | 拆散 | 拆散 | 不改 |
| `Edicts.Mediate.Name` | 调解 | 调解 | 不改 |
| `Edicts.PermitMarriage.Name` | 准婚 | 准许婚事 | 御批里用；「准婚」缩 |
| `Edicts.Envoy.Name` | 派遣使节 | 派驻使节 | 世界构造第十二节：使节是常驻的真人 |
| `Edicts.MarketTrade.Name` | 通商 | 通商 | 不改 |
| `Edicts.Embargo.Name` | 禁运 | 禁运 | 不改 |
| `Edicts.Loan.Name` | 借贷 | 借款 | 「借贷」两向都有，借给别国直说「借款」 |
| `Edicts.Aid.Name` | 援助 | 援助 | 不改 |
| `Edicts.Teach.Name` | 传授 | 传授星位 | 传授的是一颗星，说清楚 |
| `Edicts.Alliance.Name` · `BreakAlliance.Name` | 结盟 · 解盟 | 结盟 · 解除盟约 | 「解盟」缩 |
| `Edicts.Vassalize.Name` · `ReleaseVassal.Name` | 纳为附庸 · 解除附庸 | 不改 | — |
| `Edicts.MarriageAlliance.Name` | 联姻 | 联姻 | 不改 |
| `Edicts.Pressure.Name` | 施压 | 施压 | 不改 |
| `Edicts.PressureRecruit.Name` | 拉拢第三国 | 拉拢他国 | A 批「他国」 |
| `Edicts.PressureYield.Name` | 退让 | 退让 | 不改 |
| `Edicts.PressureCounter.Name` | 提反要求 | 反提要求 | 读着顺 |
| `Edicts.Trade.Name` | 谈判 | 答复交涉 | D7-2 归御批：只剩答复别国来提的 |

### 军务

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Edicts.SendExpedition.Name` | 出征 | 出征 | 不改 |
| 新 | 打哪 · 打法 | 目标 · 打法 | 世界构造第十二节：宣战定目标 |
| `Edicts.AidAlly.Name` · `RefuseAlly.Name` | 出兵援盟 · 拒绝援盟 | 不改 | — |
| `Edicts.DeclareWar.Name` | 宣战 | 宣战 | 不改 |
| `Edicts.SurpriseWar.Name` | 突袭宣战 | 突袭 | 短 |
| `Edicts.HolyWar.Name` | 圣战 | 圣战 | 不改 |
| `Edicts.MakePeace.Name` | 议和 | 议和 | 不改 |
| `Edicts.SendTrial.Name` | 挑战神迹 | 讨伐神迹 | 跟种名 |
| `Edicts.Guard.Name` · `LiftGuard.Name` | 戒备 · 解除戒备 | 不改 | 下放给将领后在年报里看到 |
| `Edicts.SendGarrison.Name` · `SendScout.Name` · `SendRescue.Name` | 驻守 · 侦察 · 救人 | 不改 | — |
| `Edicts.Pillage.Name` · `Massacre.Name` | 劫掠 · 屠城 | 不改 | 下放给将领 |

### 刑狱

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Edicts.Imprison.Name` | 下狱 | 下狱 | 不改 |
| 新 | 下诏狱 | 投入影狱 | 跟 H 批 |
| `Edicts.Execute.Name` | 处死 | 处死 | 不改 |
| `Edicts.Sacrifice.Name` | 献祭 | 献祭 | A 批不改（D7-2 写的「献上」统一成献祭） |
| `Edicts.DockPay.Name` | 扣减薪俸 | 罚俸 | 短 |
| 新 | 削爵位 | 削爵 | 短，和「晋爵」对 |
| `Edicts.Recover.Name` | 追缴 | 追缴赃款 | 「追缴」单说不知道缴什么 |
| `Edicts.Amnesty.Name` | 大赦 | 大赦 | 不改 |
| 新 | 释放 · 特赦 · 复爵 | 释放 · 特赦 · 恢复爵位 | 「复爵」缩 |
| `Edicts.ReleaseCaptive.Name` | 释放 | 释放囚徒 | 和本国下狱的「释放」分开 |
| `Edicts.RansomCaptive.Name` | 赎回 | 赎回 | 不改 |
| `Edicts.RecruitCaptive.Name` | 招降 | 招降 | 不改 |
| `Edicts.ExecuteCaptive.Name` | 处死囚犯 | 处死囚徒 | 和「囚徒」一个说法 |
| `Edicts.ReleaseHostage.Name` | 释放人质 | 释放人质 | 不改 |

### 营造、巡察与密谋

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Edicts.Construct.Name` | 营建 | 营建 | 不改 |
| `Edicts.SendFoundCity.Name` | 建城 | 建城 | 不改 |
| `Edicts.AdoptPlan.Name` | 采纳建城规划 | 采纳营建方案 | 御批；规划是营建的 |
| `Edicts.Remission.Name` | 减免上交 | 减免上交 | 不改 |
| `Edicts.Inspect.Name` | 巡查 | 巡察一城 | 和巡察院对上 |
| 新 | 令查 | 稽查一事 | 跟种名 |
| `Edicts.Bribe.Name` | 收买 | 收买 | 不改 |
| `Edicts.SowDiscord.Name` | 离间 | 离间 | 不改 |
| `Edicts.Rumor.Name` | 散布谣言 | 散布谣言 | 不改 |
| `Edicts.Incite.Name` | 煽动民变 | 煽动暴乱 | 「民变」偏中国史 |
| `Edicts.Scandal.Name` | 处置丑闻 | 揭发或压下丑闻 | 原名看不出两个方向 |
| `Edicts.Watch.Name` | 监视大臣 | 监视 | 对象不只是大臣 |
| `Edicts.Proxy.Name` | 扶植代理人 | 扶植傀儡 | 「代理人」偏现代 |
| `Edicts.Assassinate.Name` | 刺杀 | 刺杀 | 不改 |
| `Edicts.Honeytrap.Name` | 色诱 | 美人计 | 不论男女都用得上；也不粗 |
| `Edicts.Hostage.Name` | 以情为质 | 以亲为质 | 扣住他最在乎的人；「以情」说不清 |

### 其他入口

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Edicts.Summon.Name` | 召见 | 召见 | 不改 |
| `Edicts.Recall.Name` | 召回 | 改令 | D7-2：召回变成改旨；「改令」跟 H 批「谕令单」一套 |
| `Edicts.Shelter.Name` | 收留 | 收留 | 不改（只剩灭国的人） |
| `Edicts.Preach.Name` · `SendExplore.Name` · `SendImprove.Name` · `AssignTile.Name` | 传教 · 探索 · 地块改良 · 指派劳作 | 传教 · 探索 · 修改良 · 派去耕作 | 后两个下放城主后在年报里看到 |

## 五、地图右键菜单

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `MapMenu.Title` | 地块 | 这一格 | 菜单开在一格上，直说 |
| `MapMenu.Look` | 查看地块 | 查看这一格 | 跟标题 |
| `MapMenu.Send` · `MapMenu.SendNote` | 派人前往 · 派遣 | 派人前往 · 差事 | 「派遣」并进「差事」（H 批） |
| `MapMenu.SendExploreSite` | 前往探索 | 前往探索 | 不改 |
| `MapMenu.SendEnemy` · `SendDowned` · `SendLand` · `SendUnknown` · `SendNothing` | 此处的敌人 · 此处濒死的本国人物 · 此处空地 · 未探明区域 · 该地块没有可派人执行的事 | 不改 | 说明句，不是名词 |
| `MapMenu.TileName` | 第 {Col} 列 第 {Row} 行 | 不改 | — |
| 新 | 无所不知（看这里） | 看看这里 | C2：权能点哪看哪；按钮写动作 |
| 新 | 无处不在（现身） | 现身于此 | C2：真身去那一格 |

亲临（`MapMenu.Presence` 等）删了（D6），不列。

## 六、按钮上的动作

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Web.Btn.ApproveEn` · `RejectEn` · `HoldEn` · `ReadEn` | APPROVE · REJECT · HOLD · READ | 不改 | 英文装饰字（用户定界面待定第 7 问），中文按钮跟 H 批「准、驳、改、搁置」 |
| `Web.Turn.En` | END TURN · ENTER | END YEAR · ENTER | 回合改年（A 批）；英文装饰字跟着改 |
| 新 | 结束回合 | 过完这一年 | 一回合一年；中文按钮直说 |
| 新 | 签发（确认页） | 用印颁行 | 跟 H 批「用印」 |
| `Web.Story.Skip` · `Web.Era.Continue` | 跳过 · 继续 | 不改 | — |

## 七、有分歧的

| # | 问题 | 甲（推荐） | 乙 |
| --- | --- | --- | --- |
| 1 | 查办改「稽查」，和「巡察」分两个 | 分开：巡察一城、稽查一事 | 都叫「巡察」，一个种两种手法 |
| 2 | 色诱改「美人计」 | 美人计 | 不改 |
| 3 | 结束回合的按钮写「过完这一年」 | 过完这一年 | 「结束这一年」：更像按钮 |
| 4 | 挑战神迹改「讨伐神迹」 | 讨伐神迹 | 不改 |
