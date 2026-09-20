// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTypes.h"

const TCHAR* GetProgressTreeName(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology: return TEXT("科技树");
	case EProgressTree::Civic:      return TEXT("市政树");
	case EProgressTree::Theology:   return TEXT("神学树");
	default:                        return TEXT("未知");
	}
}

EYieldType GetTreeFuel(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology: return EYieldType::Science;
	case EProgressTree::Civic:      return EYieldType::Culture;
	case EProgressTree::Theology:   return EYieldType::Faith;
	default:                        return EYieldType::Science;
	}
}

bool IsTreeFuelStored(EProgressTree Tree)
{
	// ⚠️ 照文明6：科技与文化**不存储**，每回合直接流进当前研究；
	//    信仰**存储**在国库里。
	//
	// ⭐ 后者的后果是刻意的：神学研究要从国库支取，
	//    于是**推神学树与买神迹建筑抢的是同一笔信仰**。
	return Tree == EProgressTree::Theology;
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
	case EUnlockType::BuildTrack:   return TEXT("建造轨道");
	default:                        return TEXT("其他");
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
