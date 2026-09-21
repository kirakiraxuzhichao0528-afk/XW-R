// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Progress/ProgressTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 政体与政策卡（设计文档 L4-2）
 * ============================================================================
 *
 * 【⭐ 两套插槽并存】
 *
 *     世俗政体插槽   军事 / 经济 / 外交 / 通配    ← 由**政体**给出，市政树解锁政体
 *     神学信条插槽   ⭐ 本作独有                  ← 由**神学树进度**直接给出
 *
 *   ⚠️ 神学插槽**不挂在政体上**。挂上去的话，换一次政体会连信条位一起变，
 *      两套插槽就不再独立了 —— 而"独立"正是它们能并存的前提。
 *
 * 【⭐ 换卡的代价：各付各的】（2026-08-31 用户定）
 *
 *     世俗插槽 → 金币（文明6 的做法）
 *     神学插槽 → ⭐ 信仰
 *
 *   ⚠️ 信仰在本作已经很吃紧（买神迹建筑、推神学树、激活失效建筑），
 *      再加一项换信条的支出会让"走神迹路线"明显更贵 —— 这是设计意图。
 *
 * 【⚠️ 卡能随时换，是这个系统的灵魂】
 *   卡能换才能应对局势；不能换就退化成了另一棵科技树。
 *   ⭐ 文明6 的做法是「研完一项市政后可以免费换一次」，其余时候花钱。
 *      这里照搬：完成节点 → 攒一次免费换卡的机会。
 *
 * 【⭐⭐ 玩家只能施加影响，不能直接指定】（架构原则 7）
 *
 *   玩家能做的只有**调高某类卡的权重**，具体插什么仍由 AI 定。
 *   ⚠️ 所以这里**没有** SetSlot(玩家指定) 这样的接口 ——
 *      接口一旦存在，迟早有人用它绕过原则 7。
 * ============================================================================
 */

/** 插槽种类。前四种是文明6 的，第五种是本作加的 */
enum class EPolicySlotType : uint8
{
	Military = 0,   // 军事
	Economic,       // 经济
	Diplomatic,     // 外交
	Wildcard,       // 通配 —— 什么卡都能插

	/** ⭐ 神学信条位 —— 本作独有 */
	Theology,

	Num
};

XWCORE_API const TCHAR* GetPolicySlotTypeName(EPolicySlotType Type);


/** ⭐ 插槽属于哪一套 —— 决定换卡花什么货币 */
enum class EPolicyDomain : uint8
{
	Secular = 0,     // 世俗 → 金币
	Theological,     // 神学 → 信仰
	Num
};

XWCORE_API EPolicyDomain GetSlotDomain(EPolicySlotType Slot);

/** 这一套换卡花什么 */
XWCORE_API EYieldType GetDomainCurrency(EPolicyDomain Domain);



/** 一张政策卡 */
/**
 * ⭐⭐ 政策卡 / 政体的效果**类型**（2026-09-11）。
 *
 * ⚠️⚠️ 在此之前效果是一个**占位字符串**（"首都产出 +?%"）——
 *    ⭐ 全库没有任何系统读过它，⭐⭐ 于是整个政策层（卡、政体、插槽、AI 填位）
 *       **对模拟零影响**：一套完整的账，账后面没有东西。
 *
 * ⭐ 与尤里卡条件同一条纪律：**必须是结构化数据，不能是人话**。
 *    ⚠️ 字符串没法被查询、没法求和、改数值时没人跟着变。
 *
 * ⚠️ 每加一种类型，都要有一个**真的去读它**的消费点 ——
 *    ⭐ 否则就是把同一个坑换个形状再挖一遍。
 */
enum class EPolicyEffectType : uint8
{
	None = 0,

	/** 首都的某一轴产出 +N。⚠️ 用 `Yield` 指定是哪一轴 */
	CapitalYield,

	/** ⭐ 首都**所有轴**产出 +N（独裁政体） */
	CapitalAllYields,

	/** 所有城市生产力 +N */
	ProductionAllCities,

	/** 每条贸易路线额外 +N 金币 */
	TradeRouteGold,

	/** ⭐ 改良设施建造速度 +N%（本作对应文明6 的「建造者生产 +N%」） */
	ImproveSpeedPercent,

	/** 每个单位的维护费 −N 金币/回合 */
	UnitUpkeepReduction,

	/** ⭐ 有驻军的城市每回合 +N 忠诚度 */
	GarrisonLoyalty,

	/** ⭐ 投进神学树的信仰多推 N%（神权政治：信仰更经花） */
	TheologyFuelPercent,

	Num
};


/** 一条效果 —— ⭐ 类型 + 数值（+ 产出轴，只有 `CapitalYield` 用） */
struct FPolicyEffect
{
	EPolicyEffectType Type = EPolicyEffectType::None;
	float Value = 0.0f;
	EYieldType Yield = EYieldType::Num;
};

/** 一种政体 */
struct FGovernmentDef
{
	FName Id;
	FString DisplayName;

	/**
	 * 各类插槽各几个。
	 *
	 * ⚠️ Theology 一项**恒为 0** —— 神学位不由政体给。
	 *    留着这一格只是为了下标对齐，不是让人往里填数。
	 */
	int32 SlotCounts[(int32)EPolicySlotType::Num] = {};

	/** ⭐ 给人看的一句话。⚠️ **不是**规则 —— 规则在 `Effects` 里 */
	FString Legacy;

	/** ⭐⭐ 政体自带的效果（文明6 的「政体加成」）—— 真正生效的那一份 */
	TArray<FPolicyEffect> Effects;

	/**
	 * ⭐⭐ 这个政体**允许再建新城**吗（2026-09-21，🔗 H-99）。
	 *
	 * ⚠️⚠️ 只有最初那个政体「**无冠**」是 false ——
	 *    ⭐ 用户 2026-09-21 定：「这个政体是**不允许再建城**的，
	 *       之后解锁了后续政体才能建立新城」。
	 *
	 * ⭐⭐ 于是政体从「产出加成表」变成了**扩张的闸门**，
	 *    而「**王**」这个概念**不是一开始就有的，是扩张出来的**。
	 *
	 * ⚠️ 判定见 `FXWWorld::FoundCityAt` —— ⭐ 那里额外放行**第一座城**，
	 *    否则文明连首都都建不起来（开国者建城时文明已经存在了）。
	 */
	bool bAllowsNewCities = true;

	/**
	 * ⭐ 不需要被市政树解锁就能用（2026-09-21）。
	 *
	 * ⚠️⚠️ 只有「**无冠**」是 true —— ⭐ 它是**文明诞生即拥有**的那一个，
	 *    ⭐⭐ 而这正是它存在的全部理由：⚠️ 继承规则由政体决定，
	 *    没有政体的话城主死了就**永远补不上**（用户自己指出的洞）。
	 */
	bool bAlwaysAvailable = false;

	int32 GetTotalSlots() const
	{
		int32 Total = 0;
		for (int32 Count : SlotCounts)
		{
			Total += Count;
		}
		return Total;
	}
};

/** 一张政策卡 */

struct FPolicyCardDef
{
	FName Id;
	FString DisplayName;

	/** 这张卡要插进哪种插槽。⚠️ 通配位能插任何卡，但卡本身不会是 Wildcard 型 */
	EPolicySlotType Slot = EPolicySlotType::Military;

	/** ⭐ 给人看的一句话。⚠️ **不是**规则 —— 规则在 `Effects` 里 */
	FString Effect;

	/** ⭐⭐ 真正生效的那一份 */
	TArray<FPolicyEffect> Effects;

	/**
	 * ⭐ AI 选卡时的基础权重。
	 * ⚠️ 玩家的介入是**乘在这上面的修正**，不是替换它。
	 */
	float BaseWeight = 1.0f;
};


/** 换政体 / 换卡失败的原因 —— ⭐ 要能说出**具体**哪一条不满足 */
enum class EPolicyChangeResult : uint8
{
	Ok = 0,
	UnknownGovernment,   // 没有这个政体
	UnknownCard,         // 没有这张卡
	GovernmentLocked,    // 政体还没被市政树解锁
	CardLocked,          // 这张卡还没被解锁
	NoSuchSlot,          // 插槽下标越界（政体给的位数不够）
	SlotTypeMismatch,    // 卡的种类和插槽对不上
	AlreadySlotted,      // ⚠️ 同一张卡不能插两份
	NotEnoughCurrency,   // 钱/信仰不够

	Num
};

XWCORE_API const TCHAR* GetPolicyChangeResultName(EPolicyChangeResult Result);


/** 一个已经展开好的插槽 */
struct FPolicySlot
{
	EPolicySlotType Type = EPolicySlotType::Military;

	/** 插着哪张卡。NAME_None = 空着 */
	FName Card;
};


/**
 * ⭐⭐ 玩家对 AI 选卡的**影响**（架构原则 7）
 *
 * ⚠️ 这里全是**权重**。没有任何一个字段能直接决定插哪张卡 ——
 *    这是刻意的：玩家是"神"，能让一个文明更好战，
 *    但不能替它签字。
 */
struct FPolicyInfluence
{
	/** 某张卡的权重乘数。缺省 = 1 */
	TMap<FName, float> CardBias;

	/** 某类卡整体的权重乘数。缺省 = 1 */
	float SlotBias[(int32)EPolicySlotType::Num] = {};

	FPolicyInfluence()
	{
		for (float& Bias : SlotBias)
		{
			Bias = 1.0f;
		}
	}

	float GetBias(const FPolicyCardDef& Card) const
	{
		const float* Found = CardBias.Find(Card.Id);
		return (Found ? *Found : 1.0f) * SlotBias[(int32)Card.Slot];
	}

	friend FArchive& operator<<(FArchive& Ar, FPolicyInfluence& Influence)
	{
		XWArchive::SerializeSorted(Ar, Influence.CardBias);
		for (float& Bias : Influence.SlotBias)
		{
			Ar << Bias;
		}
		return Ar;
	}
};


/** 一个文明当前的政体与插着的卡 */
struct FCivilizationPolicies
{
	/** 当前政体。NAME_None = 还没有政体（市政树连「法典」都没研出来） */
	FName Government;

	/**
	 * ⭐ 世俗插槽 —— 由政体展开。
	 * ⚠️ 换政体时会重建，能留的卡留下（见 XWPolicy::ApplyGovernment）。
	 */
	TArray<FPolicySlot> SecularSlots;

	/** ⭐ 神学信条位 —— 由神学树进度展开，与政体无关 */
	TArray<FPolicySlot> TheologySlots;

	/**
	 * ⭐ 攒着的免费换卡次数（文明6：研完一项就送一次）。
	 * ⚠️ 两套分开攒 —— 研市政不该白送你换信条。
	 */
	int32 FreeSwaps[(int32)EPolicyDomain::Num] = {};

	/**
	 * ⭐⭐ **这个政体此刻从犹格池子里冻结了多少理性**（2026-09-11 用户定）。
	 *
	 * ⚠️ 古典共和给「有区域的城市」额外的神性载量容量 ——
	 *    ⭐ 而容量不是白给的：**冻结等额理性**，换掉政体时还回去。
	 *
	 * ⚠️⚠️ 它是理性守恒账本的**第五栏**（前四栏：活人、道具、神、政体）。
	 *    ⭐ 每回合按
	 *    「有区域的城数 × 效果值」重算，抽不到就少冻 —— ⭐⭐ 于是
	 *    **池子空了的时候这份容量会自己缩回去**，而不是凭空存在。
	 */
	float FrozenReason = 0.0f;

	/** ⭐⭐ 玩家施加的影响 */
	FPolicyInfluence Influence;

	TArray<FPolicySlot>& GetSlots(EPolicyDomain Domain)
	{
		return Domain == EPolicyDomain::Theological ? TheologySlots : SecularSlots;
	}

	const TArray<FPolicySlot>& GetSlots(EPolicyDomain Domain) const
	{
		return Domain == EPolicyDomain::Theological ? TheologySlots : SecularSlots;
	}

	/** 这张卡插着没有 —— ⚠️ 两套都要查 */
	bool IsCardSlotted(FName CardId) const
	{
		for (const FPolicySlot& Slot : SecularSlots)
		{
			if (Slot.Card == CardId) { return true; }
		}
		for (const FPolicySlot& Slot : TheologySlots)
		{
			if (Slot.Card == CardId) { return true; }
		}
		return false;
	}

	friend FArchive& operator<<(FArchive& Ar, FCivilizationPolicies& P)
	{
		Ar << P.Government;

		auto SerializeSlots = [&Ar](TArray<FPolicySlot>& Slots)
		{
			int32 Count = Slots.Num();
			Ar << Count;
			if (Ar.IsLoading()) { Slots.SetNum(Count); }
			for (FPolicySlot& Slot : Slots)
			{
				uint8 Type = (uint8)Slot.Type;
				Ar << Type;
				Slot.Type = (EPolicySlotType)Type;
				Ar << Slot.Card;
			}
		};

		SerializeSlots(P.SecularSlots);
		SerializeSlots(P.TheologySlots);

		for (int32& Free : P.FreeSwaps)
		{
			Ar << Free;
		}
		Ar << P.Influence;
		Ar << P.FrozenReason;   // ⚠️ 要进存档 —— 它是守恒账本的一栏
		return Ar;
	}
};


/** 政策系统的可调参数 */
struct FPolicyParams
{
	/**
	 * 换一次卡的基础花费。
	 * ⏳ 占位数值 —— 文明6 的真实公式随时代与游戏速度缩放，等平衡期再对。
	 */
	float SwapCostBase = 20.0f;

	/** ⭐ 每往前一个时代，换卡就贵一档（文明6 也是随时代涨的） */
	float SwapCostPerEra = 10.0f;

	/**
	 * ⭐ 每研 N 个神学节点开一个信条位。
	 * ⏳ 占位数值。
	 */
	int32 TheologyNodesPerSlot = 3;

	/** 信条位的上限 —— ⚠️ 不设上限的话神学树研到底会开出十几个位 */
	int32 MaxTheologySlots = 4;
};
