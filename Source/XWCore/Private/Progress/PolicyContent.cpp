// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/PolicyContent.h"

namespace XWPolicy
{

using ES = EPolicySlotType;

static FGovernmentDef MakeGov(const TCHAR* Id, const TCHAR* Name,
	int32 Military, int32 Economic, int32 Diplomatic, int32 Wildcard,
	const TCHAR* Legacy)
{
	FGovernmentDef Def;
	Def.Id = Id;
	Def.DisplayName = Name;
	Def.SlotCounts[(int32)ES::Military]   = Military;
	Def.SlotCounts[(int32)ES::Economic]   = Economic;
	Def.SlotCounts[(int32)ES::Diplomatic] = Diplomatic;
	Def.SlotCounts[(int32)ES::Wildcard]   = Wildcard;
	// ⚠️ Theology 恒为 0 —— 神学位由神学树给，不由政体给
	Def.SlotCounts[(int32)ES::Theology]   = 0;
	Def.Legacy = Legacy;
	return Def;
}

static FPolicyCardDef MakeCard(const TCHAR* Id, const TCHAR* Name, ES Slot,
	const TCHAR* Effect, float Weight = 1.0f)
{
	FPolicyCardDef Def;
	Def.Id = Id;
	Def.DisplayName = Name;
	Def.Slot = Slot;
	Def.Effect = Effect;
	Def.BaseWeight = Weight;
	return Def;
}

const TArray<FGovernmentDef>& GetGovernments()
{
	static const TArray<FGovernmentDef> Governments = []()
	{
		TArray<FGovernmentDef> Set;
		// ⚠️⚠️ **2026-09-11 大改**：内容表从 5 个政体 / 10 张卡砍到
		//    **4 个政体 / 6 张卡 + 4 张信条**，⭐ 但留下的**每一条都真的生效**。
		//
		//   ⭐⭐ 砍的理由：`Legacy` / `Effect` 原先是**占位字符串**，
		//      ⚠️ 全库没有任何系统读过它 —— 整个政策层对模拟**零影响**。
		//      ⭐ 用户定：宁可只有几个例子，也要是通的。
		//
		//   ⚠️ 砍掉的两个政体与它们被砍的理由：
		//      **寡头政治**（近战 +4）—— ⏳ 留着也行，但四个政体已经够示范；
		//      ⭐ 让位给**神权政治**，它对本作的题材更重要。
		//
		//   ⭐ 插槽配比与解锁全部照文明6，2026-09-11 上网核对过。

		// --- ⭐⭐ 无冠：Tier −1，**本作独有**（2026-09-21，🔗 H-99）---
		//
		//   ⚠️⚠️ 它存在的**全部理由**是：⭐ 继承规则由政体决定，
		//      而文明诞生到研出「编年史」之间**本来一个政体都没有** ——
		//      ⭐⭐ 那段时间城主一死就**永远补不上**（用户自己指出的洞）。
		//
		//   ⭐ 用户 2026-09-21 定的三条：
		//     ① 效果**复用酋邦**（1 军事 1 经济，无加成）
		//     ② 城主的称谓此时就叫「**城主**」—— ⚠️ 还没有王
		//     ③ ⭐⭐⭐ **不允许再建城** —— 解锁后续政体才能建
		//
		//   ⚠️ 没走「开局直接给酋邦」那条 —— ⭐ 那会让市政「编年史」失去意义
		//      （下面那条注释原话：「编年史一研出来就有政体」）。
		{
			FGovernmentDef Gov = MakeGov(TEXT("Gov.Uncrowned"), TEXT("无冠"),
				1, 1, 0, 0, TEXT("无加成；⚠️ 不能建新城"));
			Gov.bAlwaysAvailable = true;    // ⭐ 文明诞生即拥有，不需要解锁
			Gov.bAllowsNewCities = false;   // ⭐⭐ 那道闸
			Set.Add(MoveTemp(Gov));
		}

		// --- ⭐ 酋邦：Tier 0，**文明6 里它本来就没有加成** ---
		//
		// ⚠️ 留着它不是凑数：编年史一研出来就有政体，⭐ 否则开局到政治哲学之间
		//    **一个插槽都没有**，那是几十回合的空窗。
		Set.Add(MakeGov(TEXT("Gov.Chiefdom"), TEXT("酋邦"),
			1, 1, 0, 0, TEXT("无加成（文明6 真行为）")));

		// --- ⭐ 独裁政体：首都所有产出 +1（文明6 真效果） ---
		{
			FGovernmentDef Gov = MakeGov(TEXT("Gov.Autocracy"), TEXT("独裁政体"),
				1, 1, 1, 1, TEXT("首都所有产出 +1"));
			Gov.Effects.Add({ EPolicyEffectType::CapitalAllYields, 1.0f });
			Set.Add(MoveTemp(Gov));
		}

		// --- ⭐⭐ 古典共和：**有区域的城市 +1 神性载量容量** ---
		//
		// 文明6 的效果是「有区域的城市 +1 宜居度」（外加伟人点 +15%，本作没有伟人）。
		// ⚠️ 2026-08-30 曾把宜居度映射到神性稳定度，⭐ 2026-09-21 改回**宜居度本身** ——
		//    落到今天的实现上就是**神性载量容量**。
		//
		// ⚠️⚠️ 用户 2026-09-11 定：这份容量**要从犹格的池子里冻结等额理性**，
		//    换掉政体时还回去。⭐ 让城市扛得住更多神性，本来就该让犹格更疯 ——
		//    ⭐⭐ 于是政策不再是白给的加成，而是**一笔和犹格做的交易**。
		{
			FGovernmentDef Gov = MakeGov(TEXT("Gov.ClassicalRepublic"), TEXT("古典共和"),
				0, 2, 1, 1, TEXT("⏳ 效果待重定"));
			// ⚠️⚠️ 原效果是「有区域的城市 +1 神性载量（冻结等额理性）」——
			//    ⭐ 神性载量 2026-09-21 整个删除，这个政体现在**没有效果**。
			//    ⏳ 待重定，🔗 H-88。
			Set.Add(MoveTemp(Gov));
		}

		// --- ⭐ 神权政治：投进神学树的信仰多推 15% ---
		//
		// 文明6 的效果是「用信仰购买便宜 15%」。⚠️ 本作的信仰购买那条路不可达，
		// ⭐ 而信仰**唯一的出口是神学树的燃料** —— 所以「信仰更经花」落在那里。
		{
			FGovernmentDef Gov = MakeGov(TEXT("Gov.Theocracy"), TEXT("神权政治"),
				2, 2, 1, 1, TEXT("投进神学树的信仰多推 15%"));
			Gov.Effects.Add({ EPolicyEffectType::TheologyFuelPercent, 15.0f });
			Set.Add(MoveTemp(Gov));
		}

		return Set;
	}();
	return Governments;
}

const TArray<FPolicyCardDef>& GetPolicyCards()
{
	static const TArray<FPolicyCardDef> Cards = []()
	{
		TArray<FPolicyCardDef> Set;
		// ⚠️⚠️ 六张世俗卡，⭐ **每一张的效果都真的接上了消费点**。
		//    挑选标准不是"哪张好玩"，而是**效果能落到本作已有的系统上** ——
		//    ⚠️ 接不上的（对蛮族 +5、单位生产 +50%、城邦使者）一律不放进来，
		//    ⭐ 放进来就是又造一条"写着但不生效"的规则。
		//
		//    效果全部照文明6 真值，2026-09-11 上网核对。

		// --- 编年史 ---
		{
			FPolicyCardDef Card = MakeCard(TEXT("Card.GodKing"), TEXT("天赋王权"),
				ES::Economic, TEXT("首都 +1 金币 +1 信仰"));
			Card.Effects.Add({ EPolicyEffectType::CapitalYield, 1.0f, EYieldType::Gold });
			Card.Effects.Add({ EPolicyEffectType::CapitalYield, 1.0f, EYieldType::Faith });
			Set.Add(MoveTemp(Card));
		}
		{
			FPolicyCardDef Card = MakeCard(TEXT("Card.UrbanPlanning"), TEXT("城市规划"),
				ES::Economic, TEXT("所有城市 +1 生产力"));
			Card.Effects.Add({ EPolicyEffectType::ProductionAllCities, 1.0f });
			Set.Add(MoveTemp(Card));
		}

		// --- 手工业 ---
		//
		// ⚠️ 文明6 的原文是「建造者生产 +30%」。⭐ 本作没有建造者单位 ——
		//    改良是**人走过去做的**，所以映射成**改良建造速度 +30%**（用户 2026-09-11 定）。
		{
			FPolicyCardDef Card = MakeCard(TEXT("Card.Ilkum"), TEXT("徭役"),
				ES::Economic, TEXT("改良设施建造速度 +30%"));
			Card.Effects.Add({ EPolicyEffectType::ImproveSpeedPercent, 30.0f });
			Set.Add(MoveTemp(Card));
		}

		// --- 对外贸易 ---
		{
			FPolicyCardDef Card = MakeCard(TEXT("Card.Caravansaries"), TEXT("商队驿站"),
				ES::Economic, TEXT("每条贸易路线额外 +2 金币"));
			Card.Effects.Add({ EPolicyEffectType::TradeRouteGold, 2.0f });
			Set.Add(MoveTemp(Card));
		}

		// --- 早期帝国 ---
		{
			FPolicyCardDef Card = MakeCard(TEXT("Card.Limitanei"), TEXT("边防军"),
				ES::Military, TEXT("有驻军的城市每回合 +2 忠诚度"));
			Card.Effects.Add({ EPolicyEffectType::GarrisonLoyalty, 2.0f });
			Set.Add(MoveTemp(Card));
		}

		// --- 国家劳动力 ---
		{
			FPolicyCardDef Card = MakeCard(TEXT("Card.Conscription"), TEXT("征兵制"),
				ES::Military, TEXT("每个单位的维护费 −1 金币/回合"));
			Card.Effects.Add({ EPolicyEffectType::UnitUpkeepReduction, 1.0f });
			Set.Add(MoveTemp(Card));
		}

		// --- ⭐ 神学信条（本作独有，⏳ 全部占位） ---
		//
		// ⚠️ 这四张的名字与效果都是**我拟的占位**，不是文明6 的东西 ——
		//    ⭐ 与世俗那六张的性质不同（那六张是文明6 真数据且真生效），
		//    ⏳ 这四张需要单独过一次内容设计，⚠️ 目前**效果为空、不生效**。
		Set.Add(MakeCard(TEXT("Creed.SilentVigil"), TEXT("静默守夜"), ES::Theology,
			TEXT("⏳ 失控单位的理性恢复速度 +?")));
		Set.Add(MakeCard(TEXT("Creed.CrystalOffering"), TEXT("结晶供奉"), ES::Theology,
			TEXT("⏳ 安抚物产出 +?")));
		Set.Add(MakeCard(TEXT("Creed.Devotion"), TEXT("献身"), ES::Theology,
			TEXT("⏳ 城市神性载量 +?")));
		Set.Add(MakeCard(TEXT("Creed.SealedLips"), TEXT("缄口令"), ES::Theology,
			TEXT("⏳ 神性外泄的波及半径 −?")));

		return Set;
	}();
	return Cards;
}

/**
 * ⚠️ 查表用的索引是**派生数据**，不进存档 —— 与地块占位索引、
 *    相邻缓存、解锁反向索引同一套处理。
 */
const FGovernmentDef* FindGovernment(FName Id)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FGovernmentDef>& All = GetGovernments();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetGovernments()[*Found] : nullptr;
}

const FPolicyCardDef* FindCard(FName Id)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FPolicyCardDef>& All = GetPolicyCards();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetPolicyCards()[*Found] : nullptr;
}

} // namespace XWPolicy
