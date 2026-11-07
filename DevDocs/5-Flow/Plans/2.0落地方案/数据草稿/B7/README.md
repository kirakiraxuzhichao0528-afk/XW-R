# B7 数据草稿：机构、官、爵、继承、国策

> 2026-11-08，系统梳理会话1 写（主会话派的并行预备，用户 11-08 批）。只写数据草稿，没改 `Source/`、`Content/`，没编译。方案在 [B7](../../B7.md)，改哪些函数见 B7 末尾「改动图」。
> 依据：[世界构造](../../../方案草稿/世界模拟/世界构造.md)第九、十一、十二、十四节；[D7-1](../../../方案草稿/虚无之前2.0-D7-1-机构阶梯.md)、[D7-2b](../../../方案草稿/虚无之前2.0-D7-2b-官职与爵位.md)、[D7-2c](../../../方案草稿/虚无之前2.0-D7-2c-国策.md)；[名词矫正 H 批](../../../方案草稿/名词矫正/H.md)；[汇总](../../汇总.md)第四节（第 8 条乘 4、第 31 条王一级的事只在临世办、第 34 条使节是官职）。数都是占位，落地前进模型（`C0-20`）。

## 一、文件

| 文件 | 替换或扩展哪张表 | 新列、要改的读表代码 |
| --- | --- | --- |
| `Institutions.csv` | **新表**（15 行：12 阶，四部同一阶） | 新读表；`Line`、`Replaces` 给立机构和新旧交替用；`PolicySlots` 取代 `XWRegime::GetPolicySlots` 里政体给的槽；`CentralizationAdd` 取代 `XWRegime::GetCentralization` 读政体表 |
| `InstitutionDuties.csv` | **新表**（28 行，含 4 行「指派专人」） | 新读表；`Calls` 只是给写代码的人看调哪段现有结算，代码里按 `Duty` 分派，不按字符串调 |
| `Offices.csv` | **替换** `RegimeOffices.csv`（37 行退场） | `XWRegime::GetOffices`、`FRegimeOfficeDef` 换成新结构：`Grade`、`Junior`、`Seats`（数字或 `City`、`Civ`）、`Head`、`Line`；旧的 `Tier`、`Under`、`PerSuperior`、`Governs`、`Effects`、`Pick`、`Functions`、`Max`、`Unlock` 列删 |
| `OfficeGrades.csv` | **新表** | `XWRevenue::GetSalary` 改读它（现在读 Params 的 `SalaryOfficial`、`SalaryRetainer`） |
| `Peerages.csv` | **新表** | 分封、分成、听令、削爵读它 |
| `Pathways-Succession.csv` | **扩展** `Pathways.csv`，加 `Succession` 一列（B2 草稿也给这张表加列，落地时接在一起） | `ESuccessionRule` 加 5 个值（世袭、禅让、选举、神授、终身在位），现有的 `HighestIntellectPlusStrength` 留作兜底 |
| `Buildings-Bureau.csv` | **扩展** B5 草稿的 `Buildings.csv`（B5 写明衙门归 B7），列照 B5 | 新标签 `Bureau`；建成事件里立机构 |
| `Policies.csv` | **替换** `Policies.csv`（16 → 27 行） | 删 `Territory` 列；加 `Gainers`、`Losers`；`Leans` 不变；★ 的效果和条件要新加（第四节） |
| `Params.csv` | **改** `Params.csv`（Op 列照 B2 草稿） | 新段 `Offices`、`Institutions`、`Clique`；`Factions` 段改名 `Clique`；正统性的即位初值 4 行删 |
| `Text-zh.csv` | 并进 `zh-Hans/Data.csv`（表的名字）、`Core.csv`（编年史四句） | 键照 `<表>.<Id>.<字段>`；ja 先不写（AGENTS 第五节 10-24 的例外） |

文件是不带 BOM 的 UTF-8；搬进 `Content/` 时照现有表加 BOM。

## 二、人数（满员时一国的官）

| 机构 | 满员 | 说明 |
| --- | --- | --- |
| 宫务大臣府 | 2 | 不被接替 |
| 王室账房、王室礼拜堂、元老院、大法官府 | 2、2、3、2 | 被财政部、外交与宗教部、枢密院接替后归零 |
| 掌玺大臣府 | 3 | |
| 六部 | 每部 4（副司长名额 0），共 24 | D7-2b「主官 1 人、属官 1 ~ 3 人」；副司长开不开见分叉 1 |
| 审计院、密卫、枢密院 | 5、3、3 | 审计院的巡察使 2 人（出去巡察的） |
| 武官 | 4 | 大元帅 1、元帅 1、将军 2 |
| 合计 | **44 人**（首席大臣一品后满员官俸更高，账落地前算） + 每座非首都非封地的城一位总督 + 每个认识的国一位使节 | D7-2b 的模型按满员 41 人算过国库：要把金币产出约 × 2 才养得起；位子可以空着、空着不发俸 |

## 三、旧 Id 去向

| 旧 | 新 | 说明 |
| --- | --- | --- |
| `RegimeOffices.csv` 的 `King` | 不进表 | 王是 `XWGovernor::GetMonarch`，不是官 |
| 近臣 `Intimate`（御前重臣） | 宫务大臣 `Office.LordChamberlain` | 代批改成交办（C1）；`HasFunction Intimate` 的读者改读宫务大臣府的主事 |
| 监察 `Censor` | 审计长 `Office.AuditorGeneral` | `HasFunction Censor`（贪率 `GraftCensor`、巡察、密函）改读「本国立了审计院」 |
| 城主职能 `Governor` | 总督 `Office.Governor` 或封君（爵 + 封地） | 流官和封君并存（D7-2b 第五节） |
| 将领 `General`、使节 `Envoy`、谋士 `Advisor`、审议 `Council` | 将军以上武官、使节、（删）、（删） | 谋士只给学者献策用，学者献策已删；审议（过审）C1 删投票 |
| 附庸领主、家臣 | 爵 + 封地；家臣删 | |
| `Policy.Integrity` | `Policy.Office.Integrity` | |
| `Policy.Classical.Civilize`、`Policy.Classical.Covenant`、`Policy.Feudal.Grace` | `Policy.Teach.Assimilate`、`Policy.Teach.Tribute`、`Policy.Peerage.Partition` | |
| `Policy.Abdication.Siege` | `Policy.Army.MeritPeerage` | |
| `Policy.Classical.Learning`、`Policy.Classical.Trade` | `Policy.Talent.Learning`、并进 `Policy.Trade.OpenSea` | |
| `Policy.Classical.KnightPath`、`Policy.Classical.Summit` | `Policy.Ascend.Ladder`、`Policy.Ascend.Summit` | |
| `Policy.Elders.*`、`Policy.Abdication.Hunt`、`Policy.Abdication.Wonders` | 删 | D7-2c：依赖神迹或区域，等探索、构筑神迹重做再看 |
| `Policy.Tax.Light`、`Policy.Tax.Heavy` | 不变 | `XWRevenue` 按 Id 读上交比例 |

旧国策 Id 还写在 `ProgressTree.json`（星解锁）和场景里，B6 换星、B7 改场景时一起换。

## 四、要新加的效果和条件（Policies.csv 里带 ★ 的）

| 新效果或条件 | 作用 | 谁读 |
| --- | --- | --- |
| `WorkerYield.<产出>` | 在这栋楼里工作的每人加产出 | D3-4 的 `WorkerYields` 列是楼自己的；国策要一个效果版本 |
| `SkimPct`、`SkimExposePct`、`FiefSharePct` | 封君多抽的比例、被查出的概率、分成多几成 | `XWRevenue` 的贪与分成 |
| `MerchantIncomePct`、`EquipmentPricePct`、`ForeignTradeRouteCapacity` | 商人收入、私下买装备的价、对外商路多几条 | 商路、集市 |
| `UpkeepPct`、`MarchFoodLoss` | 维护费；出征离岗的减产 | 产出、出征 |
| `AutoFiefPetition`、`NoHereditaryConquered`、`PeerageDecay`、`KinPunish`、`DelayPenalty`、`ReportPct` | 开关类：自动请封、新占的城不准世袭、袭爵降等、株连、拖延罚、告发率 | 爵、刑、差事、密卫 |
| `CommonerCandidatePct`、`PeerChildCandidatePct`、`PeerObedience` | 候选里寒门、勋贵子弟的权重；有爵的人听令 | 内政部补缺、听令 |
| `PromotionAttr.<四维>`、`PromotionAttrAll`、`PromotionSlowPct`、`LeafDemandPct`、`AidGivenPct` | 晋升加点、晋升变慢、要的理性之叶、赐别国的钱 | 序列、安抚物、外交 |
| 条件 `Border`、`Conquered`、`RankBelow` | 边城、新占的城、序列低于 | 效果骨架的条件注册 |
| 得利、记恨的人：`CoastGovernor`、`YoungerSons`、`EldestSon`、`LowRank`、`HighRank`、`ConqueredPeople` | 见第五节 | 国策立撤时写关系 |

## 五、得利、记恨的人怎么找（Gainers、Losers）

| 记号 | 找谁（只读现有状态） |
| --- | --- |
| `King`、`Governor`、`Official` | 王；总督和封君城主；有官职的人 |
| `People`、`Farmer`、`Merchant`、`Smith`、`Scholar` | 本国成年人；今年在种地、跑商、在铁匠铺、在藏书室干活的人（一人一事那一格，B5） |
| `Peer`、`Commoner` | 有爵的人；本人和父母都没有爵的官 |
| `General`、`Warrior` | 武官；力量是最高一维、今年出征的人 |
| `Clerk` | 账房书记和各部事务官（胥吏） |
| `Inst.<机构>` | 这个机构的全部官 |
| `CoastGovernor`、`ConqueredPeople` | 挨水的城的城主；新占的城里的人 |
| `YoungerSons`、`EldestSon` | 有封地的人的非长子、长子 |
| `LowRank`、`HighRank` | 序列司祭以下、司祭以上 |

## 六、分叉的答复（2026-11-08，[汇总-数据草稿](../../汇总-数据草稿.md)第一、三节）

| # | 分叉 | 定了什么 | 谁定 | 草稿里改了哪 |
| --- | --- | --- | --- | --- |
| 1 | 六部的副司长开不开位子 | 不开：每部主官 + 3 属官 | 用户（照甲） | `Offices.csv` 副司长名额 0（原样） |
| 2 | 衙门占不占首都的格 | 不占，像王座一样不算格 | 用户（照甲） | `Buildings-Bureau.csv` 表头 |
| 3 | 宫务大臣府开局立没立 | 文 1 开局已点亮、宫务大臣府开局已立；第一次临世是教学，第二次临世才定主事；之前呈册由犹格的口吻代读 | 用户（照甲） | `Institutions.csv` 表头；C1 草稿的 `CourtSegments.csv` |
| 4 | 司法部审下狱的人 | 三品以下、罚俸罢官以下自己判；死刑和三品以上进案卷等临世 | 用户（照甲） | `InstitutionDuties.csv` 审案一行 |
| 5 | 主事空缺期间的例行事务 | 同机构品最高的属官照办（不算任命、不领主事的俸、不当案的负责人） | 用户（照甲） | `InstitutionDuties.csv` 表头 |
| 6 | 歌者舞台让人尊敬王 | 写成楼的效果 `KingRespectPerYear`（B5 草稿），Params 不加 | 主会话 | `Params.csv` 删了那一行 |
| 7 | 开海通商、海禁里「外神」两格 | 开海通商换「对外商路多一条」（新效果 `ForeignTradeRouteCapacity`），海禁换「挨水的城城墙减伤 +3」 | 主会话 | `Policies.csv`、`Text-zh.csv` |
| 8 | 首席大臣的品 | **一品**。品级照中国传统，一品最高、数字越小越高；其余各官的品核过，本来就是这个方向，不用改；枢密顾问仍是五品（品低权重留在顾问身上） | 用户 | `Offices.csv` |
| 9 | 使节的品与名额 | 五品；每个认识了、没在打仗的国一位 | 用户（照甲） | `Offices.csv` 表头 |
