// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"

/**
 * ============================================================================
 * ⚠️⚠️ 占位内容表 —— 科技 22 / 市政 10 / 神学 9，共 41 个
 * ============================================================================
 *
 * ⭐ 节点表是**纯数据**，后期扩到文明6 的 70 个不改一行代码。
 *
 * 【⚠️ 一个容易照搬错的文明6 细节】
 *   **剧院广场和娱乐中心是「市政树」解锁的，不是科技树。**
 *   文明6 里区域的解锁分散在两棵树上，不是全在科技树。
 *
 * 【⭐ 神学节点池】
 *   本作独有。这一份是**共享池** —— 每个神取不同的子集与排列。
 *   ⏳ "哪个神取哪些"要等 M6 有了神的内容才配得了，
 *      现在先让所有文明共用同一条链。
 * ============================================================================
 */

namespace XWProgress
{

const FProgressTreeSet& GetPlaceholderTrees()
{
	static const FProgressTreeSet Trees = []()
	{
		FProgressTreeSet Set;

		auto Make = [](EProgressTree Tree, const TCHAR* Id, const TCHAR* Name,
			float Cost, int32 Era, std::initializer_list<const TCHAR*> Prereqs)
		{
			FProgressNode Node;
			Node.Id = Id;
			Node.DisplayName = Name;
			Node.Tree = Tree;
			Node.Cost = Cost;
			Node.Era = Era;
			for (const TCHAR* Prereq : Prereqs)
			{
				Node.Prerequisites.Add(FName(Prereq));
			}
			return Node;
		};

		auto Boost = [](EBoostConditionType Type, const TCHAR* Target, int32 Count)
		{
			FBoostTrigger Trigger;
			Trigger.Type = Type;
			Trigger.TargetId = Target ? FName(Target) : NAME_None;
			Trigger.Count = Count;
			return Trigger;
		};

		using ET = EProgressTree;
		using EU = EUnlockType;
		using EB = EBoostConditionType;

		// ==================================================================
		// 科技树（燃料：科技）
		// ==================================================================
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Pottery"), TEXT("陶艺"), 25.0f, 0, {});
			N.Unlocks.Add({ EU::Building, TEXT("Granary") });
			Set.AddNode(N);
		}
		{
			// ⭐⭐ 占星术 —— 文明6 真数据：古典之前的科技，**无前置**，解锁圣地。
			//
			// ⚠️⚠️ 这一条是**解死锁**（2026-09-01）：
			//      早先圣地挂在神学树的「初次聆听」上，而神学树烧的是信仰，
			//      全游戏唯一的信仰来源又是圣地里的神龛 ——
			//      **圣地 ← 神学树 ← 信仰 ← 圣地**，第一点信仰永远拿不到。
			//
			//      死锁一直都在，只是 CanEnqueue 不查解锁时被掩盖了：
			//      AI 直接把没解锁的圣地建了出来。
			//
			// ⭐ 文明6 没有这个问题，正是因为**信仰的入口挂在科技树上**。
			//    一条产出线的入口不能由这条产出线自己驱动的树来解锁。
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Astrology"), TEXT("占星术"),
				25.0f, 0, {});
			N.Unlocks.Add({ EU::District, TEXT("HolySite") });
			// ⏳ 文明6 的尤里卡是「发现一个自然奇观」—— 我们还没有自然奇观，先空着
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Mining"), TEXT("采矿"), 25.0f, 0, {});
			N.Unlocks.Add({ EU::Improvement, TEXT("Mine") });
			N.Unlocks.Add({ EU::Improvement, TEXT("Quarry") });   // 文明6：采石场也是采矿
			// ⭐ 文明6：**砍伐森林**也要采矿（2026-09-11 查证）
			N.Unlocks.Add({ EU::Other, TEXT("ClearWoods") });
			N.Boost = Boost(EB::ImproveTiles, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Irrigation"), TEXT("灌溉"), 50.0f, 0,
				{ TEXT("Tech.Pottery") });
			// ⚠️⚠️ 这里原本写的是解锁**农场**，那是错的（2026-09-01 查证）。
			//    文明6 里**农场开局就能建，不需要任何科技**；
			//    灌溉解锁的是**种植园**。
			// ⭐ 于是农场在表里**不挂任何节点** ——
			//    "没有节点解锁它 = 不需要解锁"，正好就是文明6 的行为。
			N.Unlocks.Add({ EU::Improvement, TEXT("Plantation") });
			// ⭐ 文明6：**排干沼泽**要灌溉（2026-09-11 查证）
			N.Unlocks.Add({ EU::Other, TEXT("DrainMarsh") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Writing"), TEXT("书写"), 50.0f, 0,
				{ TEXT("Tech.Pottery") });
			N.Unlocks.Add({ EU::District, TEXT("Campus") });
			N.Unlocks.Add({ EU::Building, TEXT("Library") });
			N.Boost = Boost(EB::MeetCivilizations, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.AnimalHusbandry"), TEXT("畜牧"), 25.0f, 0, {});
			N.Unlocks.Add({ EU::Improvement, TEXT("Pasture") });
			N.Unlocks.Add({ EU::Improvement, TEXT("Camp") });     // 文明6：营地也是畜牧
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.BronzeWorking"), TEXT("青铜铸造"), 80.0f, 0,
				{ TEXT("Tech.Mining") });
			N.Unlocks.Add({ EU::District, TEXT("Encampment") });
			// ⭐ M8.7-3：文明6 里兵营也是青铜铸造 —— ⚠️ 而它是军营**唯一**的专家位来源
			N.Unlocks.Add({ EU::Building, TEXT("Barracks") });
			// ⭐ 文明6 真规则：斯巴达教育由青铜铸造（科技）解锁，不是市政
			// ⭐ 文明6：**砍伐雨林**要青铜铸造（2026-09-11 查证）
			N.Unlocks.Add({ EU::Other, TEXT("ClearRainforest") });
			Set.AddNode(N);
		}
		// --- ⭐⭐ M8.7-3：补两个**文明6 本来就有、本作树里缺**的科技 ---
		//
		//   ⚠️⚠️ 查出来的事实：⭐ **港口 / 自然保护区 / 邻里 在本作里
		//      没有任何节点解锁它们** —— 而港口却在建造表里。
		//   ⭐⭐ 于是「深潜」那条途径的特色区域是**靠缺省放行**建起来的，
		//      ⚠️ 而它一栋楼都盖不了（灯塔以前不存在）。
		{
			// ⭐ 文明6：航海是古典之前的一层，⚠️ 天体导航从它出。
			//    ⏳ 本作还没有船只单位。
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Sailing"),
				TEXT("航海"), 50.0f, 0, { TEXT("Tech.Pottery") });
			N.Unlocks.Add({ EU::Improvement, TEXT("FishingBoats") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6：港口与灯塔都由**天体导航**解锁（已核实）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.CelestialNavigation"),
				TEXT("天体导航"), 120.0f, 1, { TEXT("Tech.Sailing") });
			N.Unlocks.Add({ EU::District, TEXT("Harbor") });
			N.Unlocks.Add({ EU::Building, TEXT("Lighthouse") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6：伐木场由**机械学**解锁（2026-09-11 核实）。
			// ⚠️ 真前置是「工程学 + 铁器加工」，我们的树里没有铁器加工，
			//    所以只挂工程学 —— ⭐ 差的那一支是缺口，不是简化。
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Machinery"),
				TEXT("机械学"), 200.0f, 2, { TEXT("Tech.Engineering") });
			N.Unlocks.Add({ EU::Improvement, TEXT("LumberMill") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6：军械库由**军事工程**解锁（已核实）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.MilitaryEngineering"),
				TEXT("军事工程"), 200.0f, 2, { TEXT("Tech.Construction") });
			N.Unlocks.Add({ EU::Building, TEXT("Armory") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Currency"), TEXT("货币"), 80.0f, 1,
				{ TEXT("Tech.Writing") });
			N.Unlocks.Add({ EU::District, TEXT("CommercialHub") });
			N.Unlocks.Add({ EU::Building, TEXT("Market") });
			N.Boost = Boost(EB::EstablishTradeRoutes, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Engineering"), TEXT("工程学"), 100.0f, 1,
				{ TEXT("Tech.Irrigation") });
			N.Unlocks.Add({ EU::District, TEXT("Aqueduct") });
			N.Unlocks.Add({ EU::District, TEXT("IndustrialZone") });
			N.Unlocks.Add({ EU::Building, TEXT("Workshop") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Mathematics"), TEXT("数学"), 120.0f, 1,
				{ TEXT("Tech.Currency") });
			N.Unlocks.Add({ EU::Building, TEXT("University") });
			N.Boost = Boost(EB::BuildDistricts, TEXT("Campus"), 1);
			Set.AddNode(N);
		}

		// ==================================================================
		// ⭐⭐ 防御链（M7.4）—— ⚠️ 时代、名字、科技成本**全是文明6 真数据**
		// ==================================================================
		//
		// 【⚠️⚠️ 为什么现在非补不可】
		//
		//   ⭐ 用户定「城墙看科技树」，⚠️ 而科技树在此之前**只有 10 个节点、
		//      全在时代 0–1** —— ⭐ 城墙链要跨到未来时代，
		//      那条链**根本没有地方可挂**。
		//
		// 【⚠️⚠️ 前置被我拉直了 —— 这是一个已知的偏离】
		//
		//   ⭐ 文明6 的真前置是**网状**的，会牵进一大堆我们还没有的科技：
		//
		//       建筑学 ← 骑马 + 砌砖          弹道学 ← 铸铁
		//       钢铁   ← 来复枪 + 内燃机      核裂变 ← 高级弹道学 + 联合兵种
		//       机器人 ← 电脑 + 制导系统 + 激光 + 卫星
		//
		//   ⚠️ 把它们全补上 = **把整棵科技树做完**，那是另一件事。
		//   ⭐ 所以这里**每个节点自身都是真的**（名字 / 时代 / 科技成本），
		//      ⚠️ 但前置串成了一条直链：
		//
		//       采矿 → 砌砖 → 建筑学 → 城堡 → 攻城战术
		//            → 弹道学 → 钢铁 → 核裂变 → 机器人技术 → 未来科技
		//
		//   🔗 完整科技树补齐时，把这里的前置换回真值即可 ——
		//      ⭐ 节点本身不用动。
		{
			// ⭐ 文明6 真：远古，80 科技，前置 采矿
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Masonry"), TEXT("砌砖"), 80.0f, 0,
				{ TEXT("Tech.Mining") });
			N.Unlocks.Add({ EU::Building, TEXT("AncientWalls") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：古典，200 科技（⚠️ 真前置还有「骑马」，我们没有）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Construction"), TEXT("建筑学"),
				200.0f, 1, { TEXT("Tech.Masonry") });
			N.Unlocks.Add({ EU::Building, TEXT("StoneRampart") });
			N.Unlocks.Add({ EU::Building, TEXT("ArrowTower") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：中世纪，390 科技，前置 建筑学 —— ⭐ 解锁中世纪城墙
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Castles"), TEXT("城堡"), 390.0f, 2,
				{ TEXT("Tech.Construction") });
			N.Unlocks.Add({ EU::Building, TEXT("MedievalWalls") });
			N.Unlocks.Add({ EU::Building, TEXT("TrebuchetTower") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：文艺复兴，730 科技，前置 城堡 —— ⭐ 解锁文艺复兴城墙
			FProgressNode N = Make(ET::Technology, TEXT("Tech.SiegeTactics"), TEXT("攻城战术"),
				730.0f, 3, { TEXT("Tech.Castles") });
			N.Unlocks.Add({ EU::Building, TEXT("StarFort") });
			N.Unlocks.Add({ EU::Building, TEXT("BastionCannon") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：工业，930 科技（⚠️ 真前置是「铸铁」）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Ballistics"), TEXT("弹道学"),
				930.0f, 4, { TEXT("Tech.SiegeTactics") });
			N.Unlocks.Add({ EU::Building, TEXT("BastionBattery") });
			N.Unlocks.Add({ EU::Building, TEXT("CoastalHeavyGun") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6：运河由**蒸汽动力**解锁（2026-09-11 核实）。
			// ⚠️ 真前置是「工业化 + 弹道学」，我们的树里没有工业化，只挂弹道学。
			// ⚠️⚠️ 补这个节点是因为运河**原先没有任何解锁**，也就是开局白送 ——
			//    与改良设施踩过的是同一个坑：「没节点」= 不需要解锁，不是锁着。
			FProgressNode N = Make(ET::Technology, TEXT("Tech.SteamPower"),
				TEXT("蒸汽动力"), 930.0f, 4, { TEXT("Tech.Ballistics") });
			N.Unlocks.Add({ EU::District, TEXT("Canal") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：现代，1250 科技（⚠️ 真前置是「来复枪 + 内燃机」）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Steel"), TEXT("钢铁"),
				1250.0f, 5, { TEXT("Tech.Ballistics") });
			N.Unlocks.Add({ EU::Building, TEXT("ReinforcedWorks") });
			N.Unlocks.Add({ EU::Building, TEXT("FortressGuns") });
			N.Unlocks.Add({ EU::Improvement, TEXT("OilWell") });   // 文明6：油井也是钢铁
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：原子，1660 科技（⚠️ 真前置是「高级弹道学 + 联合兵种」）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.NuclearFission"), TEXT("核裂变"),
				1660.0f, 6, { TEXT("Tech.Steel") });
			N.Unlocks.Add({ EU::Building, TEXT("UndergroundBunker") });
			N.Unlocks.Add({ EU::Building, TEXT("MissileSite") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：信息，2155 科技（⚠️ 真前置是四个我们没有的节点）
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Robotics"), TEXT("机器人技术"),
				2155.0f, 7, { TEXT("Tech.NuclearFission") });
			N.Unlocks.Add({ EU::Building, TEXT("AutoDefenseGrid") });
			N.Unlocks.Add({ EU::Building, TEXT("AutoTurret") });
			Set.AddNode(N);
		}
		{
			// ⭐ 文明6 真：未来，2600 科技
			FProgressNode N = Make(ET::Technology, TEXT("Tech.FutureTech"), TEXT("未来科技"),
				2600.0f, 8, { TEXT("Tech.Robotics") });
			N.Unlocks.Add({ EU::Building, TEXT("PhaseBulwark") });
			N.Unlocks.Add({ EU::Building, TEXT("AnnihilationLance") });
			Set.AddNode(N);
		}

		// ==================================================================
		// 市政树（燃料：文化）
		// ==================================================================
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.CodeOfLaws"), TEXT("编年史"), 20.0f, 0, {});
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.UrbanPlanning") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.GodKing") });
			N.Unlocks.Add({ EU::Government, TEXT("Gov.Chiefdom") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.Craftsmanship"), TEXT("手工业"), 40.0f, 0,
				{ TEXT("Civic.CodeOfLaws") });
			// ⭐⭐ 采集安抚物（2026-09-01 用户定：通用技能挂在树上，
			//    解锁之后**所有人**都会 —— 不再是"某个人碰巧会不会"）。
			// ⚠️ 放市政树而不是科技树：辨认与处理"能压住疯狂的东西"
			//    本质上是社会知识，不是采矿技术。
			N.Unlocks.Add({ EU::Other, TEXT("Gather") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Ilkum") });
			N.Boost = Boost(EB::ImproveTiles, nullptr, 3);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.ForeignTrade"), TEXT("对外贸易"), 40.0f, 0,
				{ TEXT("Civic.CodeOfLaws") });
			N.Unlocks.Add({ EU::Other, TEXT("TradeRoute") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Caravansaries") });
			N.Boost = Boost(EB::MeetCivilizations, nullptr, 1);
			Set.AddNode(N);
		}
		{
			// ⭐ 早期帝国（2026-09-11 新增）—— 文明6 的古代市政，前置对外贸易。
			// ⚠️ 补它是因为**边防军**在文明6 就挂在这里，而本作树里缺这个节点。
			FProgressNode N = Make(ET::Civic, TEXT("Civic.EarlyEmpire"), TEXT("早期帝国"),
				70.0f, 0, { TEXT("Civic.ForeignTrade") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Limitanei") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.StateWorkforce"), TEXT("国家劳动力"), 70.0f, 1,
				{ TEXT("Civic.Craftsmanship") });
			N.Unlocks.Add({ EU::District, TEXT("GovernmentPlaza") });
			N.Boost = Boost(EB::BuildDistricts, nullptr, 3);
			Set.AddNode(N);
		}
		{
			// ⚠️ 剧院广场是**市政树**解锁的，不是科技树 —— 文明6 的真实规则
			FProgressNode N = Make(ET::Civic, TEXT("Civic.DramaAndPoetry"), TEXT("戏剧与诗歌"), 90.0f, 1,
				{ TEXT("Civic.Craftsmanship") });
			N.Unlocks.Add({ EU::District, TEXT("TheaterSquare") });
			N.Unlocks.Add({ EU::Building, TEXT("Amphitheater") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.PoliticalPhilosophy"), TEXT("政治哲学"), 110.0f, 1,
				{ TEXT("Civic.StateWorkforce") });
			N.Unlocks.Add({ EU::Government, TEXT("Gov.Autocracy") });
			N.Unlocks.Add({ EU::Government, TEXT("Gov.ClassicalRepublic") });
			N.Boost = Boost(EB::MeetCivilizations, nullptr, 3);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.Mysticism"), TEXT("神秘主义"), 50.0f, 0,
				{ TEXT("Civic.CodeOfLaws") });
			// ⭐ 神学树的入口在市政树上 —— 一个文明得先"意识到神在那里"
			N.Unlocks.Add({ EU::Other, TEXT("TheologyTree") });
			// ⭐ M8.7-3：文明6 里自然保护区也是神秘主义解锁的（已核实）
			N.Unlocks.Add({ EU::District, TEXT("Preserve") });
			N.Boost = Boost(EB::BuildDistricts, TEXT("HolySite"), 1);
			Set.AddNode(N);
		}
		{
			// --- ⭐⭐ M8.7-3：**城市化** —— ⚠️ 本作以前只有同名政策卡，没有市政节点 ---
			//
			//   ⭐ 文明6：城市化（市政）解锁**邻里**。
			//   ⚠️⚠️ 邻里不收专家（文明6 里它没有建筑），⭐ 所以它救不了晋升链 ——
			//      ⭐⭐ 但它是**住房**的主要来源，而 `区域名额 = ceil(人口/3)`，
			//      ⚠️ 长跑里六座城的剩余名额**全是 0**。
			//   ⏳ 本作把它放在古典层而不是现代层：⚠️ 名额是现在就卡死的东西，
			//      ⭐ 排到现代等于这一局都用不上。🔗 时代对齐留给树的整体重排。
			FProgressNode N = Make(ET::Civic, TEXT("Civic.Urbanization"),
				TEXT("城市化"), 140.0f, 1, { TEXT("Civic.StateWorkforce") });
			N.Unlocks.Add({ EU::District, TEXT("Neighborhood") });
			Set.AddNode(N);
		}
		{
			// ⚠️ 娱乐中心同样是市政树解锁的
			FProgressNode N = Make(ET::Civic, TEXT("Civic.GamesAndRecreation"), TEXT("游戏与娱乐"), 110.0f, 1,
				{ TEXT("Civic.DramaAndPoetry") });
			N.Unlocks.Add({ EU::District, TEXT("EntertainmentComplex") });
			N.Unlocks.Add({ EU::Building, TEXT("Arena") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Conscription") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.Theocracy"), TEXT("神权政治"), 150.0f, 2,
				{ TEXT("Civic.PoliticalPhilosophy"), TEXT("Civic.Mysticism") });
			// ⭐ 神学信条插槽 —— 两套插槽里的第二套
			N.Unlocks.Add({ EU::Government, TEXT("Gov.Theocracy") });
			N.Unlocks.Add({ EU::Other, TEXT("DoctrineSlots") });
			N.Boost = Boost(EB::ResearchNodes, TEXT("神学树"), 3);
			Set.AddNode(N);
		}

		// ==================================================================
		// ⭐ 神学节点池（燃料：信仰）—— 本作独有
		// ==================================================================
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.FirstListening"), TEXT("初次聆听"), 30.0f, 0, {});
			// ⚠️ 圣地**不在这里** —— 它挂在科技树的「占星术」上（见上面的解死锁注释）。
			//
			// ⭐ 神龛也不挂任何节点：照文明6，有圣地就能盖神龛，不需要额外解锁。
			//    而「没有节点解锁它 = 不需要解锁」正是 IsUnlocked 的规则。
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Creed.SilentVigil") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.SacrificeRite"), TEXT("献祭仪式"), 60.0f, 0,
				{ TEXT("Theo.FirstListening") });
			N.Unlocks.Add({ EU::Other, TEXT("Sacrifice") });
			N.Unlocks.Add({ EU::Building, TEXT("Temple") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Creed.CrystalOffering") });
			N.Boost = Boost(EB::PerformSacrifices, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.DivineCloister"), TEXT("神性回廊"), 90.0f, 1,
				{ TEXT("Theo.SacrificeRite") });
			N.Unlocks.Add({ EU::District, TEXT("DivineCloister") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Creed.Devotion") });
			N.Boost = Boost(EB::StoreDivinity, nullptr, 20);
			Set.AddNode(N);
		}
		{
			// ⭐⭐ 神迹轨在这里解锁 —— 与 M3.5 定的「时代 + 神学树」对上
			FProgressNode N = Make(ET::Theology, TEXT("Theo.MiracleCraft"), TEXT("神迹建造"), 120.0f, 1,
				{ TEXT("Theo.DivineCloister") });
			N.Unlocks.Add({ EU::BuildTrack, TEXT("Miracle") });
			N.Unlocks.Add({ EU::Building, TEXT("DivineVault") });
			N.Unlocks.Add({ EU::Building, TEXT("MiracleSanctum") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.GateOfSequence"), TEXT("序列之门"), 150.0f, 1,
				{ TEXT("Theo.SacrificeRite") });
			N.Unlocks.Add({ EU::SequenceRank, TEXT("LowExtraordinary") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Creed.SealedLips") });
			N.Boost = Boost(EB::PersonHoldsDivinity, nullptr, 5);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.StepOfSaints"), TEXT("圣者之阶"), 220.0f, 2,
				{ TEXT("Theo.GateOfSequence") });
			N.Unlocks.Add({ EU::SequenceRank, TEXT("Saint") });
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.StepOfAngels"), TEXT("天使之阶"), 320.0f, 2,
				{ TEXT("Theo.StepOfSaints") });
			N.Unlocks.Add({ EU::SequenceRank, TEXT("Angel") });
			N.Boost = Boost(EB::PerformSacrifices, nullptr, 5);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Theology, TEXT("Theo.AngelKing"), TEXT("天使之王"), 450.0f, 3,
				{ TEXT("Theo.StepOfAngels") });
			N.Unlocks.Add({ EU::SequenceRank, TEXT("AngelKing") });
			N.Unlocks.Add({ EU::Building, TEXT("GreatReliquary") });
			Set.AddNode(N);
		}
		{
			// ⭐ 跨途径升阶 —— 玩家 BD 玩法的门槛（L4-3 神谱耦合度）
			FProgressNode N = Make(ET::Theology, TEXT("Theo.PantheonEmbrace"), TEXT("神谱容纳"), 500.0f, 3,
				{ TEXT("Theo.StepOfAngels") });
			N.Unlocks.Add({ EU::Other, TEXT("CrossPathwayAscent") });
			Set.AddNode(N);
		}

		Set.RebuildIndex();
		return Set;
	}();

	return Trees;
}

} // namespace XWProgress
