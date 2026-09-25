// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/PolicySystem.h"

#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"

const TCHAR* GetPolicySlotTypeName(EPolicySlotType Type)
{
	switch (Type)
	{
	case EPolicySlotType::Military:   return TEXT("军事");
	case EPolicySlotType::Economic:   return TEXT("经济");
	case EPolicySlotType::Diplomatic: return TEXT("外交");
	case EPolicySlotType::Wildcard:   return TEXT("通配");
	case EPolicySlotType::Theology:   return TEXT("神学信条");
	default:                          return TEXT("未知插槽");
	}
}

EPolicyDomain GetSlotDomain(EPolicySlotType Slot)
{
	return Slot == EPolicySlotType::Theology
		? EPolicyDomain::Theological
		: EPolicyDomain::Secular;
}

EYieldType GetDomainCurrency(EPolicyDomain Domain)
{
	// ⭐ 世俗换卡花金币（文明6 的做法），神学换信条花信仰（本作）
	return Domain == EPolicyDomain::Theological ? EYieldType::Faith : EYieldType::Gold;
}

const TCHAR* GetPolicyChangeResultName(EPolicyChangeResult Result)
{
	switch (Result)
	{
	case EPolicyChangeResult::Ok:                 return TEXT("可以");
	case EPolicyChangeResult::UnknownGovernment:  return TEXT("没有这个政体");
	case EPolicyChangeResult::UnknownCard:        return TEXT("没有这张卡");
	case EPolicyChangeResult::GovernmentLocked:   return TEXT("这个政体还没解锁");
	case EPolicyChangeResult::CardLocked:         return TEXT("这张卡还没解锁");
	case EPolicyChangeResult::NoSuchSlot:         return TEXT("没有这个插槽");
	case EPolicyChangeResult::SlotTypeMismatch:   return TEXT("卡和插槽的种类对不上");
	case EPolicyChangeResult::AlreadySlotted:     return TEXT("这张卡已经插着了");
	case EPolicyChangeResult::NotEnoughCurrency:  return TEXT("换卡的花费不够");
	default:                                      return TEXT("未知原因");
	}
}


namespace XWPolicy
{

/** 这张卡能插进这种插槽吗 */
static bool IsSlotCompatible(EPolicySlotType SlotType, EPolicySlotType CardType)
{
	// ⚠️ 神学位**只**收信条 —— 通配位也不能放信条。
	//    否则世俗政体一升级就能白拿信条位，两套插槽的独立性就没了。
	if (SlotType == EPolicySlotType::Theology || CardType == EPolicySlotType::Theology)
	{
		return SlotType == CardType;
	}

	// ⭐ 通配位收任何世俗卡（文明6 的规则）
	return SlotType == EPolicySlotType::Wildcard || SlotType == CardType;
}

int32 ComputeTheologySlotCount(const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, const FPolicyParams& Params)
{
	const int32 Researched = Progress.CountResearched(EProgressTree::Extraordinary, Trees);
	const int32 PerSlot = FMath::Max(1, Params.TheologyNodesPerSlot);

	return FMath::Clamp(Researched / PerSlot, 0, FMath::Max(0, Params.MaxTheologySlots));
}

/**
 * 按目标配比重排一组插槽。
 *
 * ⭐ 已插的卡**能留则留**：先把旧卡收集起来，重建插槽之后再按原顺序塞回去。
 * ⚠️ 塞不回去的卡就掉了（比如换了个没有外交位的政体）—— 这是文明6 的行为，
 *    也是"换政体是有代价的"这件事唯一的体现，不该抹掉。
 */
static void RebuildSlotArray(TArray<FPolicySlot>& Slots, const int32* Counts)
{
	TArray<FName> Kept;
	Kept.Reserve(Slots.Num());
	for (const FPolicySlot& Slot : Slots)
	{
		if (!Slot.Card.IsNone())
		{
			Kept.Add(Slot.Card);
		}
	}

	Slots.Reset();

	// ⚠️ 按枚举顺序展开 —— 确定性，不按哈希
	for (int32 TypeIndex = 0; TypeIndex < (int32)EPolicySlotType::Num; ++TypeIndex)
	{
		for (int32 i = 0; i < Counts[TypeIndex]; ++i)
		{
			FPolicySlot Slot;
			Slot.Type = (EPolicySlotType)TypeIndex;
			Slots.Add(Slot);
		}
	}

	// 旧卡按原顺序找位置塞回去
	for (FName CardId : Kept)
	{
		const FPolicyCardDef* Card = FindCard(CardId);
		if (!Card)
		{
			continue;
		}

		for (FPolicySlot& Slot : Slots)
		{
			if (Slot.Card.IsNone() && IsSlotCompatible(Slot.Type, Card->Slot))
			{
				Slot.Card = CardId;
				break;
			}
		}
	}
}

void RebuildSlots(FCivilizationPolicies& Policies,
	const FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
	const FPolicyParams& Params)
{
	// --- 世俗：政体说了算 ---
	{
		int32 Counts[(int32)EPolicySlotType::Num] = {};
		if (const FGovernmentDef* Gov = FindGovernment(Policies.Government))
		{
			for (int32 i = 0; i < (int32)EPolicySlotType::Num; ++i)
			{
				Counts[i] = Gov->SlotCounts[i];
			}
		}
		// ⚠️ 世俗那一组里不能混进神学位
		Counts[(int32)EPolicySlotType::Theology] = 0;

		RebuildSlotArray(Policies.SecularSlots, Counts);
	}

	// --- 神学：树的进度说了算，⭐ 与政体无关 ---
	{
		int32 Counts[(int32)EPolicySlotType::Num] = {};
		Counts[(int32)EPolicySlotType::Theology] =
			ComputeTheologySlotCount(Progress, Trees, Params);

		RebuildSlotArray(Policies.TheologySlots, Counts);
	}
}

EPolicyChangeResult CanAdoptGovernment(FName GovernmentId,
	const FCivilizationProgress& Progress, const FProgressTreeSet& Trees)
{
	if (!FindGovernment(GovernmentId))
	{
		return EPolicyChangeResult::UnknownGovernment;
	}

	// ⭐ 「无冠」不需要解锁 —— ⚠️ 它是文明诞生即拥有的那一个（见 `bAlwaysAvailable`）
	const FGovernmentDef* Def = FindGovernment(GovernmentId);
	if (Def && !Def->bAlwaysAvailable
		&& !XWProgress::IsUnlocked(EUnlockType::Government, GovernmentId, Progress, Trees))
	{
		return EPolicyChangeResult::GovernmentLocked;
	}

	return EPolicyChangeResult::Ok;
}

EPolicyChangeResult AdoptGovernment(FName GovernmentId,
	FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, const FPolicyParams& Params)
{
	const EPolicyChangeResult Result =
		CanAdoptGovernment(GovernmentId, Progress, Trees);
	if (Result != EPolicyChangeResult::Ok)
	{
		return Result;
	}

	Policies.Government = GovernmentId;
	RebuildSlots(Policies, Progress, Trees, Params);
	return EPolicyChangeResult::Ok;
}

float GetSwapCost(EPolicyDomain Domain, const FCivilizationPolicies& Policies,
	const FCivilizationProgress& Progress, const FPolicyParams& Params,
	bool bSlotIsEmpty)
{
	// ⭐ 填空位免费（见头文件的⚠️）
	if (bSlotIsEmpty)
	{
		return 0.0f;
	}

	// ⭐ 手里有免费改动次数就不花钱
	if (Policies.FreeSwaps[(int32)Domain] > 0)
	{
		return 0.0f;
	}

	return FMath::Max(0.0f,
		Params.SwapCostBase + Params.SwapCostPerEra * FMath::Max(0, Progress.Era));
}

EPolicyChangeResult CanSlotCard(FName CardId, EPolicyDomain Domain, int32 SlotIndex,
	const FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, const FYields& Treasury,
	const FPolicyParams& Params)
{
	const FPolicyCardDef* Card = FindCard(CardId);
	if (!Card)
	{
		return EPolicyChangeResult::UnknownCard;
	}

	const TArray<FPolicySlot>& Slots = Policies.GetSlots(Domain);
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return EPolicyChangeResult::NoSuchSlot;
	}

	const FPolicySlot& Slot = Slots[SlotIndex];
	if (!IsSlotCompatible(Slot.Type, Card->Slot))
	{
		return EPolicyChangeResult::SlotTypeMismatch;
	}

	if (!XWProgress::IsUnlocked(EUnlockType::PolicyCard, CardId, Progress, Trees))
	{
		return EPolicyChangeResult::CardLocked;
	}

	// ⚠️ 同一张卡不能插两份 —— 但"插回它自己现在这个位置"不算重复
	if (Slot.Card != CardId && Policies.IsCardSlotted(CardId))
	{
		return EPolicyChangeResult::AlreadySlotted;
	}

	const float Cost =
		GetSwapCost(Domain, Policies, Progress, Params, Slot.Card.IsNone());
	if (Cost > 0.0f && Treasury.Get(GetDomainCurrency(Domain)) < Cost)
	{
		return EPolicyChangeResult::NotEnoughCurrency;
	}

	return EPolicyChangeResult::Ok;
}

EPolicyChangeResult SlotCard(FName CardId, EPolicyDomain Domain, int32 SlotIndex,
	FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, FYields& Treasury, const FPolicyParams& Params)
{
	const EPolicyChangeResult Result = CanSlotCard(CardId, Domain, SlotIndex,
		Policies, Progress, Trees, Treasury, Params);
	if (Result != EPolicyChangeResult::Ok)
	{
		return Result;
	}

	TArray<FPolicySlot>& Slots = Policies.GetSlots(Domain);
	FPolicySlot& Slot = Slots[SlotIndex];

	const bool bWasEmpty = Slot.Card.IsNone();

	// ⚠️ 先结账再插卡 —— 免费次数是否消耗，取决于**插之前**这个位空不空
	if (!bWasEmpty)
	{
		if (Policies.FreeSwaps[(int32)Domain] > 0)
		{
			--Policies.FreeSwaps[(int32)Domain];
		}
		else
		{
			const float Cost = GetSwapCost(Domain, Policies, Progress, Params, false);
			Treasury.Values[(int32)GetDomainCurrency(Domain)] -= Cost;
		}
	}

	Slot.Card = CardId;
	return EPolicyChangeResult::Ok;
}

int32 AutoFillSlots(FCivilizationPolicies& Policies,
	const FCivilizationProgress& Progress, const FProgressTreeSet& Trees)
{
	int32 Filled = 0;

	// ⚠️ 按插槽顺序一个个填，每填一个就重新挑 —— 免得同一张卡被选两次
	for (int32 DomainIndex = 0; DomainIndex < (int32)EPolicyDomain::Num; ++DomainIndex)
	{
		TArray<FPolicySlot>& Slots = Policies.GetSlots((EPolicyDomain)DomainIndex);

		for (FPolicySlot& Slot : Slots)
		{
			if (!Slot.Card.IsNone())
			{
				continue;
			}

			FName Best;
			float BestScore = 0.0f;

			// ⚠️ 遍历内容表本身（有序），不遍历任何哈希容器
			for (const FPolicyCardDef& Card : GetPolicyCards())
			{
				if (!IsSlotCompatible(Slot.Type, Card.Slot))
				{
					continue;
				}
				if (Policies.IsCardSlotted(Card.Id))
				{
					continue;
				}
				if (!XWProgress::IsUnlocked(EUnlockType::PolicyCard, Card.Id,
					Progress, Trees))
				{
					continue;
				}

				// ⭐⭐ 玩家的介入只体现在这一个乘数上（架构原则 7）
				const float Score = Card.BaseWeight * Policies.Influence.GetBias(Card);
				if (Score > BestScore)
				{
					BestScore = Score;
					Best = Card.Id;
				}
			}

			if (!Best.IsNone())
			{
				Slot.Card = Best;
				++Filled;
			}
		}
	}

	return Filled;
}

void GrantFreeSwapForCompletedNode(EProgressTree Tree, FCivilizationPolicies& Policies)
{
	// ⚠️ 只有市政树和神学树给免费改动 —— 文明6 里研科技不开换卡窗口
	switch (Tree)
	{
	case EProgressTree::Civic:
		++Policies.FreeSwaps[(int32)EPolicyDomain::Secular];
		break;
	case EProgressTree::Extraordinary:
		++Policies.FreeSwaps[(int32)EPolicyDomain::Theological];
		break;
	default:
		break;
	}
}

FName PickBestGovernment(const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	// ⏳ 占位：挑插槽最多的那个。
	//    真正的选择（按当前局势挑配比）在 M8 的效用评估里。
	FName Best;
	int32 BestSlots = -1;

	for (const FGovernmentDef& Gov : GetGovernments())
	{
		if (CanAdoptGovernment(Gov.Id, Progress, Trees) != EPolicyChangeResult::Ok)
		{
			continue;
		}

		const int32 Slots = Gov.GetTotalSlots();
		if (Slots > BestSlots)   // ⚠️ 严格大于 —— 同分取表里靠前的，确定性
		{
			BestSlots = Slots;
			Best = Gov.Id;
		}
	}

	return Best;
}

float SumEffect(const FCivilizationPolicies& Policies, EPolicyEffectType Type,
	EYieldType Yield)
{
	if (Type == EPolicyEffectType::None)
	{
		return 0.0f;
	}

	float Total = 0.0f;

	auto Accumulate = [&Total, Type, Yield](const TArray<FPolicyEffect>& Effects)
	{
		for (const FPolicyEffect& Effect : Effects)
		{
			if (Effect.Type != Type) { continue; }

			// ⚠️ 只有 `CapitalYield` 用得上产出轴。⭐ 传 Num = 不筛，
			//    于是"首都一共加了多少产出"这种问法也答得出来。
			if (Yield != EYieldType::Num && Effect.Yield != Yield) { continue; }

			Total += Effect.Value;
		}
	};

	// ① 政体自带的
	if (const FGovernmentDef* Gov = FindGovernment(Policies.Government))
	{
		Accumulate(Gov->Effects);
	}

	// ② 插着的卡 —— ⚠️ 两套插槽都要数（世俗 + 神学）
	for (int32 DomainIndex = 0; DomainIndex < (int32)EPolicyDomain::Num; ++DomainIndex)
	{
		for (const FPolicySlot& Slot : Policies.GetSlots((EPolicyDomain)DomainIndex))
		{
			if (Slot.Card.IsNone()) { continue; }

			if (const FPolicyCardDef* Card = FindCard(Slot.Card))
			{
				Accumulate(Card->Effects);
			}
		}
	}

	return Total;
}

} // namespace XWPolicy
