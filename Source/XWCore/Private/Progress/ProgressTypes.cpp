// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTypes.h"
#include "Core/XWText.h"

const TCHAR* GetProgressTreeName(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology:    return XWText::Ptr(TEXT("Enum.EProgressTree.Technology"));
	case EProgressTree::Civic:         return XWText::Ptr(TEXT("Enum.EProgressTree.Civic"));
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
	default: return TEXT("?");
	}
}

EYieldType GetTreeFuel(EProgressTree Tree)
{
	switch (Tree)
	{
	case EProgressTree::Technology:    return EYieldType::Science;
	case EProgressTree::Civic:         return EYieldType::Culture;
	default:                           return EYieldType::Science;
	}
}

const TCHAR* GetUnlockTypeName(EUnlockType Type)
{
	switch (Type)
	{
	case EUnlockType::Building:     return XWText::Ptr(TEXT("Enum.EUnlockType.Building"));
	case EUnlockType::Improvement:  return XWText::Ptr(TEXT("Enum.EUnlockType.Improvement"));
	case EUnlockType::Unit:         return XWText::Ptr(TEXT("Enum.EUnlockType.Unit"));
	case EUnlockType::Regime:       return XWText::Ptr(TEXT("Enum.EUnlockType.Regime"));
	case EUnlockType::SequenceRank: return XWText::Ptr(TEXT("Enum.EUnlockType.SequenceRank"));
	case EUnlockType::Other:        return XWText::Ptr(TEXT("Enum.EUnlockType.Other"));
	case EUnlockType::Project:      return XWText::Ptr(TEXT("Enum.EUnlockType.Project"));
	case EUnlockType::Wonder:       return XWText::Ptr(TEXT("Enum.EUnlockType.Wonder"));
	case EUnlockType::Equipment:    return XWText::Ptr(TEXT("Enum.EUnlockType.Equipment"));
	case EUnlockType::Tag:          return XWText::Ptr(TEXT("Enum.EUnlockType.Tag"));
	case EUnlockType::SkillGrade:   return XWText::Ptr(TEXT("Enum.EUnlockType.SkillGrade"));
	case EUnlockType::Edict:        return XWText::Ptr(TEXT("Enum.EUnlockType.Edict"));
	case EUnlockType::Policy:       return XWText::Ptr(TEXT("Enum.EUnlockType.Policy"));
	case EUnlockType::Institution:  return XWText::Ptr(TEXT("Enum.EUnlockType.Institution"));
	default:                        return XWText::Ptr(TEXT("Enum.EUnlockType.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetUnlockTypeName */
const TCHAR* GetUnlockTypeId(EUnlockType Value)
{
	switch (Value)
	{
	case EUnlockType::Building: return TEXT("Building");
	case EUnlockType::Improvement: return TEXT("Improvement");
	case EUnlockType::Unit: return TEXT("Unit");
	case EUnlockType::Regime: return TEXT("Regime");
	case EUnlockType::SequenceRank: return TEXT("SequenceRank");
	case EUnlockType::Other: return TEXT("Other");
	case EUnlockType::Project: return TEXT("Project");
	case EUnlockType::Wonder: return TEXT("Wonder");
	case EUnlockType::Equipment: return TEXT("Equipment");
	case EUnlockType::Tag: return TEXT("Tag");
	case EUnlockType::SkillGrade: return TEXT("SkillGrade");
	case EUnlockType::Edict: return TEXT("Edict");
	case EUnlockType::Policy: return TEXT("Policy");
	case EUnlockType::Institution: return TEXT("Institution");
	default: return TEXT("?");
	}
}

/** 星的种类的英文 Id（星表 kind 列认这个，2.0 落地 B6-15） */
const TCHAR* GetProgressNodeKindId(EProgressNodeKind Kind)
{
	switch (Kind)
	{
	case EProgressNodeKind::Trunk: return TEXT("Trunk");
	case EProgressNodeKind::Fruit: return TEXT("Fruit");
	case EProgressNodeKind::Leaf:  return TEXT("Leaf");
	default:                       return TEXT("?");
	}
}
