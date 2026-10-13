// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTypes.h"
#include "Core/XWText.h"

const TCHAR* GetProgressTreeName(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology:    return XWText::Ptr(TEXT("Enum.EProgressTree.Technology"));
	case EProgressTree::Civic:         return XWText::Ptr(TEXT("Enum.EProgressTree.Civic"));
	case EProgressTree::Extraordinary: return XWText::Ptr(TEXT("Enum.EProgressTree.Extraordinary"));
	default:                           return XWText::Ptr(TEXT("Enum.EProgressTree.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetProgressTreeName */
const TCHAR* GetProgressTreeId(EProgressTree Value)
{
	switch (Value)
	{
	case EProgressTree::Technology: return TEXT("Technology");
	case EProgressTree::Civic: return TEXT("Civic");
	case EProgressTree::Extraordinary: return TEXT("Extraordinary");
	default: return TEXT("?");
	}
}

EYieldType GetTreeFuel(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology:    return EYieldType::Science;
	case EProgressTree::Civic:         return EYieldType::Culture;
	case EProgressTree::Extraordinary: return EYieldType::Divinity;
	default:                           return EYieldType::Science;
	}
}

const TCHAR* GetUnlockTypeName(EUnlockType Type)
{
	switch (Type)
	{
	case EUnlockType::District:     return XWText::Ptr(TEXT("Enum.EUnlockType.District"));
	case EUnlockType::Building:     return XWText::Ptr(TEXT("Enum.EUnlockType.Building"));
	case EUnlockType::Improvement:  return XWText::Ptr(TEXT("Enum.EUnlockType.Improvement"));
	case EUnlockType::Unit:         return XWText::Ptr(TEXT("Enum.EUnlockType.Unit"));
	case EUnlockType::Government:   return XWText::Ptr(TEXT("Enum.EUnlockType.Government"));
	case EUnlockType::PolicyCard:   return XWText::Ptr(TEXT("Enum.EUnlockType.PolicyCard"));
	case EUnlockType::SequenceRank: return XWText::Ptr(TEXT("Enum.EUnlockType.SequenceRank"));
	case EUnlockType::Other:        return XWText::Ptr(TEXT("Enum.EUnlockType.Other"));
	case EUnlockType::Project:      return XWText::Ptr(TEXT("Enum.EUnlockType.Project"));
	case EUnlockType::Wonder:       return XWText::Ptr(TEXT("Enum.EUnlockType.Wonder"));
	case EUnlockType::Equipment:    return XWText::Ptr(TEXT("Enum.EUnlockType.Equipment"));
	case EUnlockType::DivineDecree: return XWText::Ptr(TEXT("Enum.EUnlockType.DivineDecree"));
	default:                        return XWText::Ptr(TEXT("Enum.EUnlockType.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetUnlockTypeName */
const TCHAR* GetUnlockTypeId(EUnlockType Value)
{
	switch (Value)
	{
	case EUnlockType::District: return TEXT("District");
	case EUnlockType::Building: return TEXT("Building");
	case EUnlockType::Improvement: return TEXT("Improvement");
	case EUnlockType::Unit: return TEXT("Unit");
	case EUnlockType::Government: return TEXT("Government");
	case EUnlockType::PolicyCard: return TEXT("PolicyCard");
	case EUnlockType::SequenceRank: return TEXT("SequenceRank");
	case EUnlockType::Other: return TEXT("Other");
	case EUnlockType::Project: return TEXT("Project");
	case EUnlockType::Wonder: return TEXT("Wonder");
	case EUnlockType::Equipment: return TEXT("Equipment");
	case EUnlockType::DivineDecree: return TEXT("DivineDecree");
	default: return TEXT("?");
	}
}

FString FBoostTrigger::Describe() const
{
	// ⭐ 从结构化字段生成，不是手写字符串 —— 改数值时描述会自动跟着变。
	//    ⚠️ 这段文字会被喂给 LLM 当作行为动机，所以要像人话。
	if (!IsSet())
	{
		return FString();
	}

	const FString Target = TargetId.IsNone() ? FString() : TargetId.ToString();

	switch (Type)
	{
	case EBoostConditionType::BuildDistricts:
		return FString::Printf(TEXT("建造 %d 座%s"), Count, *Target);

	case EBoostConditionType::BuildBuildings:
		return FString::Printf(TEXT("建造 %d 栋%s"), Count, *Target);

	case EBoostConditionType::MeetCivilizations:
		return FString::Printf(TEXT("遇见 %d 个文明"), Count);

	case EBoostConditionType::ImproveTiles:
		return FString::Printf(TEXT("改良 %d 块地"), Count);

	case EBoostConditionType::EstablishTradeRoutes:
		return FString::Printf(TEXT("建立 %d 条贸易路线"), Count);

	case EBoostConditionType::StoreDivinity:
		return FString::Printf(TEXT("储存 %d 点神性"), Count);

	case EBoostConditionType::PerformSacrifices:
		return FString::Printf(TEXT("完成 %d 次献祭"), Count);

	case EBoostConditionType::ResearchNodes:
		return FString::Printf(TEXT("在%s上研完 %d 个节点"), *Target, Count);

	case EBoostConditionType::PersonHoldsDivinity:
		return FString::Printf(TEXT("让某人体内承载 %d 点神性"), Count);

	default:
		return FString();
	}
}

const TCHAR* GetBoostConditionName(EBoostConditionType Type)
{
	switch (Type)
	{
	case EBoostConditionType::None:                 return XWText::Ptr(TEXT("Enum.EBoostConditionType.None"));
	case EBoostConditionType::BuildDistricts:       return XWText::Ptr(TEXT("Enum.EBoostConditionType.BuildDistricts"));
	case EBoostConditionType::BuildBuildings:       return XWText::Ptr(TEXT("Enum.EBoostConditionType.BuildBuildings"));
	case EBoostConditionType::MeetCivilizations:    return XWText::Ptr(TEXT("Enum.EBoostConditionType.MeetCivilizations"));
	case EBoostConditionType::ImproveTiles:         return XWText::Ptr(TEXT("Enum.EBoostConditionType.ImproveTiles"));
	case EBoostConditionType::EstablishTradeRoutes: return XWText::Ptr(TEXT("Enum.EBoostConditionType.EstablishTradeRoutes"));
	case EBoostConditionType::StoreDivinity:        return XWText::Ptr(TEXT("Enum.EBoostConditionType.StoreDivinity"));
	case EBoostConditionType::PerformSacrifices:    return XWText::Ptr(TEXT("Enum.EBoostConditionType.PerformSacrifices"));
	case EBoostConditionType::ResearchNodes:        return XWText::Ptr(TEXT("Enum.EBoostConditionType.ResearchNodes"));
	case EBoostConditionType::PersonHoldsDivinity:  return XWText::Ptr(TEXT("Enum.EBoostConditionType.PersonHoldsDivinity"));
	default:                                        return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetBoostConditionName */
const TCHAR* GetBoostConditionId(EBoostConditionType Value)
{
	switch (Value)
	{
	case EBoostConditionType::None: return TEXT("None");
	case EBoostConditionType::BuildDistricts: return TEXT("BuildDistricts");
	case EBoostConditionType::BuildBuildings: return TEXT("BuildBuildings");
	case EBoostConditionType::MeetCivilizations: return TEXT("MeetCivilizations");
	case EBoostConditionType::ImproveTiles: return TEXT("ImproveTiles");
	case EBoostConditionType::EstablishTradeRoutes: return TEXT("EstablishTradeRoutes");
	case EBoostConditionType::StoreDivinity: return TEXT("StoreDivinity");
	case EBoostConditionType::PerformSacrifices: return TEXT("PerformSacrifices");
	case EBoostConditionType::ResearchNodes: return TEXT("ResearchNodes");
	case EBoostConditionType::PersonHoldsDivinity: return TEXT("PersonHoldsDivinity");
	default: return TEXT("?");
	}
}
