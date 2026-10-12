// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTypes.h"

const TCHAR* GetProgressTreeName(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology:    return TEXT("知识");
	case EProgressTree::Civic:         return TEXT("社会");
	case EProgressTree::Extraordinary: return TEXT("非凡");
	default:                           return TEXT("未知");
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
	case EUnlockType::District:     return TEXT("区域");
	case EUnlockType::Building:     return TEXT("建筑");
	case EUnlockType::Improvement:  return TEXT("改良设施");
	case EUnlockType::Unit:         return TEXT("单位");
	case EUnlockType::Government:   return TEXT("政体");
	case EUnlockType::PolicyCard:   return TEXT("政策卡");
	case EUnlockType::SequenceRank: return TEXT("序列");
	case EUnlockType::Other:        return TEXT("规则或能力");
	case EUnlockType::Project:      return TEXT("项目");
	case EUnlockType::Wonder:       return TEXT("构筑神迹");
	case EUnlockType::Equipment:    return TEXT("装备图纸");
	case EUnlockType::DivineDecree: return TEXT("神令");
	default:                        return TEXT("其他");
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
	case EBoostConditionType::None:                 return TEXT("无");
	case EBoostConditionType::BuildDistricts:       return TEXT("建区域");
	case EBoostConditionType::BuildBuildings:       return TEXT("建建筑");
	case EBoostConditionType::MeetCivilizations:    return TEXT("遇见文明");
	case EBoostConditionType::ImproveTiles:         return TEXT("改良地块");
	case EBoostConditionType::EstablishTradeRoutes: return TEXT("建商路");
	case EBoostConditionType::StoreDivinity:        return TEXT("储存神性");
	case EBoostConditionType::PerformSacrifices:    return TEXT("献祭");
	case EBoostConditionType::ResearchNodes:        return TEXT("研究节点");
	case EBoostConditionType::PersonHoldsDivinity:  return TEXT("有人持有神性");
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
