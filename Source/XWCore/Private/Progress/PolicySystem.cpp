// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/PolicySystem.h"

#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "World/Decrees.h"

const TCHAR* GetPolicyEffectTypeName(EPolicyEffectType Type)
{
	switch (Type)
	{
	case EPolicyEffectType::None:                        return TEXT("无");
	case EPolicyEffectType::CapitalYield:                return TEXT("首都产出");
	case EPolicyEffectType::CityYield:                   return TEXT("本城产出");
	case EPolicyEffectType::CityLoyalty:                 return TEXT("本城忠诚");
	case EPolicyEffectType::GarrisonLoyalty:             return TEXT("有守军时忠诚");
	case EPolicyEffectType::TradeRouteGold:              return TEXT("商路金币");
	case EPolicyEffectType::ImprovementYield:            return TEXT("每处改良产出");
	case EPolicyEffectType::UnitUpkeepReduction:         return TEXT("维护费减免");
	case EPolicyEffectType::TilePurchaseDiscountPercent: return TEXT("买地折扣百分比");
	case EPolicyEffectType::NewCityLordBonusDouble:      return TEXT("新城城主加成翻倍");
	default:                                             return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetPolicyEffectTypeName */
const TCHAR* GetPolicyEffectTypeId(EPolicyEffectType Value)
{
	switch (Value)
	{
	case EPolicyEffectType::None: return TEXT("None");
	case EPolicyEffectType::CapitalYield: return TEXT("CapitalYield");
	case EPolicyEffectType::CityYield: return TEXT("CityYield");
	case EPolicyEffectType::CityLoyalty: return TEXT("CityLoyalty");
	case EPolicyEffectType::GarrisonLoyalty: return TEXT("GarrisonLoyalty");
	case EPolicyEffectType::TradeRouteGold: return TEXT("TradeRouteGold");
	case EPolicyEffectType::ImprovementYield: return TEXT("ImprovementYield");
	case EPolicyEffectType::UnitUpkeepReduction: return TEXT("UnitUpkeepReduction");
	case EPolicyEffectType::TilePurchaseDiscountPercent: return TEXT("TilePurchaseDiscountPercent");
	case EPolicyEffectType::NewCityLordBonusDouble: return TEXT("NewCityLordBonusDouble");
	default: return TEXT("?");
	}
}

const TCHAR* GetSuccessionRuleName(ESuccessionRule Rule)
{
	switch (Rule)
	{
	case ESuccessionRule::HighestIntellectPlusStrength: return TEXT("智力加力量最高");
	case ESuccessionRule::DivineChoice:                 return TEXT("神选");
	default:                                            return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetSuccessionRuleName */
const TCHAR* GetSuccessionRuleId(ESuccessionRule Value)
{
	switch (Value)
	{
	case ESuccessionRule::HighestIntellectPlusStrength: return TEXT("HighestIntellectPlusStrength");
	case ESuccessionRule::DivineChoice: return TEXT("DivineChoice");
	default: return TEXT("?");
	}
}

const TCHAR* GetPolicySlotTypeName(EPolicySlotType Type)
{
	switch (Type)
	{
	case EPolicySlotType::Royal: return TEXT("王令");
	case EPolicySlotType::City:  return TEXT("城令");
	case EPolicySlotType::Agrarian: return TEXT("工农");
	case EPolicySlotType::Learning: return TEXT("科文");
	case EPolicySlotType::Mystic:   return TEXT("秘仪");
	default:                     return TEXT("未知插槽");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetPolicySlotTypeName */
const TCHAR* GetPolicySlotTypeId(EPolicySlotType Value)
{
	switch (Value)
	{
	case EPolicySlotType::Royal: return TEXT("Royal");
	case EPolicySlotType::City: return TEXT("City");
	case EPolicySlotType::Agrarian: return TEXT("Agrarian");
	case EPolicySlotType::Learning: return TEXT("Learning");
	case EPolicySlotType::Mystic: return TEXT("Mystic");
	default: return TEXT("?");
	}
}

const TCHAR* GetPolicyChangeResultName(EPolicyChangeResult Result)
{
	switch (Result)
	{
	case EPolicyChangeResult::Ok:                 return TEXT("可以");
	case EPolicyChangeResult::UnknownGovernment:  return TEXT("没有这个政体");
	case EPolicyChangeResult::UnknownCard:        return TEXT("没有这张政令");
	case EPolicyChangeResult::GovernmentLocked:   return TEXT("这个政体还没解锁");
	case EPolicyChangeResult::CardLocked:         return TEXT("这张政令还没解锁");
	case EPolicyChangeResult::NoSuchSlot:         return TEXT("没有这个插槽");
	case EPolicyChangeResult::SlotTypeMismatch:   return TEXT("王令 / 城令对不上");
	case EPolicyChangeResult::AlreadySlotted:     return TEXT("这张政令已经插着了");
	case EPolicyChangeResult::NotEnoughCurrency:  return TEXT("换卡的金币不够");
	case EPolicyChangeResult::WrongGovernmentKind: return TEXT("神权政体与神令只给犹格文明，AI 政体与政令犹格文明用不了");
	default:                                      return TEXT("未知原因");
	}
}


namespace XWPolicy
{

namespace
{
	/** 一张卡（政令或神令）插哪类槽、靠哪种解锁；都不是返回 false */
	bool DescribeCard(FName CardId, EPolicySlotType& OutSlot, EUnlockType& OutUnlock)
	{
		if (const FPolicyCardDef* Card = FindCard(CardId)) { OutSlot = Card->Slot; OutUnlock = EUnlockType::PolicyCard; return true; }
		if (const FDecreeDef* Decree = XWDecrees::Find(CardId)) { OutSlot = Decree->Category; OutUnlock = EUnlockType::DivineDecree; return true; }
		return false;
	}
}

void RebuildSlots(FCivilizationPolicies& Policies)
{
	// ⭐ 已插的卡能留则留：先收起来，重建之后按原顺序塞回去。
	//    塞不回去的就掉了 —— 换政体是有代价的。
	TArray<FName> Kept;
	for (const FPolicySlot& Slot : Policies.Slots)
	{
		if (!Slot.Card.IsNone())
		{
			Kept.Add(Slot.Card);
		}
	}

	Policies.Slots.Reset();

	if (const FGovernmentDef* Gov = FindGovernment(Policies.Government))
	{
		// ⚠️ 按枚举顺序展开 —— 确定性
		for (int32 TypeIndex = 0; TypeIndex < (int32)EPolicySlotType::Num; ++TypeIndex)
		{
			for (int32 i = 0; i < Gov->SlotCounts[TypeIndex]; ++i)
			{
				FPolicySlot Slot;
				Slot.Type = (EPolicySlotType)TypeIndex;
				Policies.Slots.Add(Slot);
			}
		}
	}

	for (FName CardId : Kept)
	{
		EPolicySlotType CardSlot;
		EUnlockType Unlock;
		if (!DescribeCard(CardId, CardSlot, Unlock)) { continue; }

		for (FPolicySlot& Slot : Policies.Slots)
		{
			if (Slot.Card.IsNone() && Slot.Type == CardSlot)
			{
				Slot.Card = CardId;
				break;
			}
		}
	}
}

EPolicyChangeResult CanAdoptGovernment(FName GovernmentId,
	const FCivilizationProgress& Progress, const FProgressTreeSet& Trees, bool bTheocracy)
{
	const FGovernmentDef* Gov = FindGovernment(GovernmentId);
	if (!Gov)
	{
		return EPolicyChangeResult::UnknownGovernment;
	}

	if (Gov->bTheocracy != bTheocracy)
	{
		return EPolicyChangeResult::WrongGovernmentKind;
	}

	// 神权政体和它对应的 AI 政体由同一个节点解锁（E-3a）
	if (Gov->bTheocracy)
	{
		return XWProgress::IsUnlocked(EUnlockType::Government, Gov->Counterpart, Progress, Trees)
			? EPolicyChangeResult::Ok : EPolicyChangeResult::GovernmentLocked;
	}

	// ⭐ 2026-09-26：没有「开局就有」的政体了——每个政体都要节点解锁（部族 = 律令）
	if (!XWProgress::IsUnlocked(EUnlockType::Government, GovernmentId, Progress, Trees))
	{
		return EPolicyChangeResult::GovernmentLocked;
	}

	return EPolicyChangeResult::Ok;
}

EPolicyChangeResult AdoptGovernment(FName GovernmentId,
	FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, bool bTheocracy)
{
	const EPolicyChangeResult Result = CanAdoptGovernment(GovernmentId, Progress, Trees, bTheocracy);
	if (Result != EPolicyChangeResult::Ok)
	{
		return Result;
	}

	Policies.Government = GovernmentId;
	RebuildSlots(Policies);
	return EPolicyChangeResult::Ok;
}

float GetSwapCost(const FCivilizationPolicies& Policies,
	const FCivilizationProgress& Progress, const FPolicyParams& Params,
	bool bSlotIsEmpty)
{
	if (bSlotIsEmpty || Policies.bFreeSwapWindow)
	{
		return 0.0f;
	}

	return FMath::Max(0.0f,
		Params.SwapCostBase + Params.SwapCostPerEra * FMath::Max(0, Progress.Era));
}

EPolicyChangeResult CanSlotCard(FName CardId, int32 SlotIndex,
	const FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, const FYields& Treasury, const FPolicyParams& Params)
{
	EPolicySlotType CardSlot;
	EUnlockType Unlock;
	if (!DescribeCard(CardId, CardSlot, Unlock))
	{
		return EPolicyChangeResult::UnknownCard;
	}

	if (!Policies.Slots.IsValidIndex(SlotIndex))
	{
		return EPolicyChangeResult::NoSuchSlot;
	}

	const FPolicySlot& Slot = Policies.Slots[SlotIndex];
	if (IsDecreeSlot(Slot.Type) != IsDecreeSlot(CardSlot))
	{
		return EPolicyChangeResult::WrongGovernmentKind;   // 神令插政令槽、政令插神令槽（E-3a）
	}
	if (Slot.Type != CardSlot)
	{
		return EPolicyChangeResult::SlotTypeMismatch;
	}

	if (!XWProgress::IsUnlocked(Unlock, CardId, Progress, Trees))
	{
		return EPolicyChangeResult::CardLocked;
	}

	// ⚠️ 同一张卡不能插两份 —— 但"插回它自己现在这个位置"不算重复
	if (Slot.Card != CardId && Policies.IsCardSlotted(CardId))
	{
		return EPolicyChangeResult::AlreadySlotted;
	}

	const float Cost = GetSwapCost(Policies, Progress, Params, Slot.Card.IsNone());
	if (Cost > 0.0f && Treasury.Get(EYieldType::Gold) < Cost)
	{
		return EPolicyChangeResult::NotEnoughCurrency;
	}

	return EPolicyChangeResult::Ok;
}

EPolicyChangeResult SlotCard(FName CardId, int32 SlotIndex,
	FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, FYields& Treasury, const FPolicyParams& Params)
{
	const EPolicyChangeResult Result =
		CanSlotCard(CardId, SlotIndex, Policies, Progress, Trees, Treasury, Params);
	if (Result != EPolicyChangeResult::Ok)
	{
		return Result;
	}

	FPolicySlot& Slot = Policies.Slots[SlotIndex];

	// ⚠️ 先结账再插卡 —— 收不收钱取决于**插之前**这个位空不空；窗口开着时换几张都免费（B-e）
	if (!Slot.Card.IsNone())
	{
		Treasury.Values[(int32)EYieldType::Gold] -=
			GetSwapCost(Policies, Progress, Params, false);
	}

	Slot.Card = CardId;
	return EPolicyChangeResult::Ok;
}

int32 AutoFillSlots(FCivilizationPolicies& Policies,
	const FCivilizationProgress& Progress, const FProgressTreeSet& Trees)
{
	int32 Filled = 0;

	// ⚠️ 按插槽顺序一个个填，每填一个就重新挑 —— 免得同一张卡被选两次
	for (FPolicySlot& Slot : Policies.Slots)
	{
		if (!Slot.Card.IsNone())
		{
			continue;
		}

		FName Best;
		float BestScore = 0.0f;

		for (const FPolicyCardDef& Card : GetPolicyCards())   // 表序 —— 确定性
		{
			if (Card.Slot != Slot.Type) { continue; }
			if (Card.bAwaitingSystem) { continue; }   // 对应系统还没有，AI 不插
			if (Policies.IsCardSlotted(Card.Id)) { continue; }
			if (!XWProgress::IsUnlocked(EUnlockType::PolicyCard, Card.Id, Progress, Trees))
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

	return Filled;
}

void GrantFreeSwapForCompletedNode(const FProgressNode& Node, FCivilizationPolicies& Policies, bool bTheocracy)
{
	// 照文明6（civilopedia「获得政策」govt_3）：解锁新政体或新政令时开窗口，别的节点不开（B-e）；
	// 神权的犹格文明看新神令，AI 看新政令（E-3a）
	for (const FProgressUnlock& U : Node.Unlocks)
	{
		if (U.Type == EUnlockType::Government
			|| (U.Type == EUnlockType::PolicyCard && !bTheocracy)
			|| (U.Type == EUnlockType::DivineDecree && bTheocracy))
		{
			Policies.bFreeSwapWindow = true;
			return;
		}
	}
}

FName PickBestGovernment(const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, bool bTheocracy)
{
	// ⏳ 占位：等级最高的；同级取槽最多的；再同取表序（严格大于 —— 确定性）。
	//    真正的选择（集权还是分封）等 AI 重做。
	FName Best;
	int32 BestTier = -1;
	int32 BestSlots = -1;

	for (const FGovernmentDef& Gov : GetGovernments())
	{
		if (CanAdoptGovernment(Gov.Id, Progress, Trees, bTheocracy) != EPolicyChangeResult::Ok)
		{
			continue;
		}

		const int32 Slots = Gov.GetTotalSlots();
		if (Gov.Tier > BestTier || (Gov.Tier == BestTier && Slots > BestSlots))
		{
			BestTier = Gov.Tier;
			BestSlots = Slots;
			Best = Gov.Id;
		}
	}

	return Best;
}

} // namespace XWPolicy
