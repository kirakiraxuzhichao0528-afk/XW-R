// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/PolicySystem.h"

#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "World/Decrees.h"
#include "Core/XWText.h"

const TCHAR* GetPolicyEffectTypeName(EPolicyEffectType Type)
{
	switch (Type)
	{
	case EPolicyEffectType::None:                        return XWText::Ptr(TEXT("Enum.EPolicyEffectType.None"));
	case EPolicyEffectType::CapitalYield:                return XWText::Ptr(TEXT("Enum.EPolicyEffectType.CapitalYield"));
	case EPolicyEffectType::CityYield:                   return XWText::Ptr(TEXT("Enum.EPolicyEffectType.CityYield"));
	case EPolicyEffectType::CityIdentity:                return XWText::Ptr(TEXT("Enum.EPolicyEffectType.CityIdentity"));
	case EPolicyEffectType::GarrisonIdentity:            return XWText::Ptr(TEXT("Enum.EPolicyEffectType.GarrisonIdentity"));
	case EPolicyEffectType::TradeRouteGold:              return XWText::Ptr(TEXT("Enum.EPolicyEffectType.TradeRouteGold"));
	case EPolicyEffectType::ImprovementYield:            return XWText::Ptr(TEXT("Enum.EPolicyEffectType.ImprovementYield"));
	case EPolicyEffectType::UnitUpkeepReduction:         return XWText::Ptr(TEXT("Enum.EPolicyEffectType.UnitUpkeepReduction"));
	case EPolicyEffectType::TilePurchaseDiscountPercent: return XWText::Ptr(TEXT("Enum.EPolicyEffectType.TilePurchaseDiscountPercent"));
	case EPolicyEffectType::NewCityLordBonusDouble:      return XWText::Ptr(TEXT("Enum.EPolicyEffectType.NewCityLordBonusDouble"));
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
	case EPolicyEffectType::CityIdentity: return TEXT("CityIdentity");
	case EPolicyEffectType::GarrisonIdentity: return TEXT("GarrisonIdentity");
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
	case ESuccessionRule::HighestIntellectPlusStrength: return XWText::Ptr(TEXT("Enum.ESuccessionRule.HighestIntellectPlusStrength"));
	case ESuccessionRule::DivineChoice:                 return XWText::Ptr(TEXT("Enum.ESuccessionRule.DivineChoice"));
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
	case EPolicySlotType::Royal: return XWText::Ptr(TEXT("Enum.EPolicySlotType.Royal"));
	case EPolicySlotType::City:  return XWText::Ptr(TEXT("Enum.EPolicySlotType.City"));
	case EPolicySlotType::Agrarian: return XWText::Ptr(TEXT("Enum.EPolicySlotType.Agrarian"));
	case EPolicySlotType::Learning: return XWText::Ptr(TEXT("Enum.EPolicySlotType.Learning"));
	case EPolicySlotType::Mystic:   return XWText::Ptr(TEXT("Enum.EPolicySlotType.Mystic"));
	default:                     return XWText::Ptr(TEXT("Enum.EPolicySlotType.Default"));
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
	case EPolicyChangeResult::Ok:                 return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.Ok"));
	case EPolicyChangeResult::UnknownGovernment:  return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.UnknownGovernment"));
	case EPolicyChangeResult::UnknownCard:        return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.UnknownCard"));
	case EPolicyChangeResult::GovernmentLocked:   return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.GovernmentLocked"));
	case EPolicyChangeResult::CardLocked:         return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.CardLocked"));
	case EPolicyChangeResult::NoSuchSlot:         return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.NoSuchSlot"));
	case EPolicyChangeResult::SlotTypeMismatch:   return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.SlotTypeMismatch"));
	case EPolicyChangeResult::AlreadySlotted:     return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.AlreadySlotted"));
	case EPolicyChangeResult::NotEnoughCurrency:  return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.NotEnoughCurrency"));
	case EPolicyChangeResult::WrongGovernmentKind: return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.WrongGovernmentKind"));
	default:                                      return XWText::Ptr(TEXT("Enum.EPolicyChangeResult.Default"));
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
