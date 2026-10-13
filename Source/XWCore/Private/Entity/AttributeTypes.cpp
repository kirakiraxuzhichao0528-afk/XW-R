// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/AttributeTypes.h"
#include "Entity/PersonTypes.h"
#include "Core/XWText.h"

const TCHAR* GetAttributeName(EAttribute Attribute)
{
	switch (Attribute)
	{
	case EAttribute::Strength:     return XWText::Ptr(TEXT("Enum.EAttribute.Strength"));
	case EAttribute::Endurance:    return XWText::Ptr(TEXT("Enum.EAttribute.Endurance"));
	case EAttribute::Intelligence: return XWText::Ptr(TEXT("Enum.EAttribute.Intelligence"));
	case EAttribute::Agility:      return XWText::Ptr(TEXT("Enum.EAttribute.Agility"));
	default:                       return XWText::Ptr(TEXT("Enum.EAttribute.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAttributeName */
const TCHAR* GetAttributeId(EAttribute Value)
{
	switch (Value)
	{
	case EAttribute::Strength: return TEXT("Strength");
	case EAttribute::Endurance: return TEXT("Endurance");
	case EAttribute::Intelligence: return TEXT("Intelligence");
	case EAttribute::Agility: return TEXT("Agility");
	default: return TEXT("?");
	}
}

const TCHAR* GetScalingAttributeName(EScalingAttribute Attribute)
{
	switch (Attribute)
	{
	case EScalingAttribute::None:         return XWText::Ptr(TEXT("Enum.EScalingAttribute.None"));
	case EScalingAttribute::Strength:     return XWText::Ptr(TEXT("Enum.EScalingAttribute.Strength"));
	case EScalingAttribute::Endurance:    return XWText::Ptr(TEXT("Enum.EScalingAttribute.Endurance"));
	case EScalingAttribute::Intelligence: return XWText::Ptr(TEXT("Enum.EScalingAttribute.Intelligence"));
	case EScalingAttribute::Agility:      return XWText::Ptr(TEXT("Enum.EScalingAttribute.Agility"));
	default:                              return XWText::Ptr(TEXT("Enum.EScalingAttribute.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetScalingAttributeName */
const TCHAR* GetScalingAttributeId(EScalingAttribute Value)
{
	switch (Value)
	{
	case EScalingAttribute::None: return TEXT("None");
	case EScalingAttribute::Strength: return TEXT("Strength");
	case EScalingAttribute::Endurance: return TEXT("Endurance");
	case EScalingAttribute::Intelligence: return TEXT("Intelligence");
	case EScalingAttribute::Agility: return TEXT("Agility");
	default: return TEXT("?");
	}
}

FString FAttributes::ToString() const
{
	TArray<FString> Parts;
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		// ⭐ 成长一并显示 —— ⚠️ 只看当前值分不出「天赋好」还是「练得久」
		Parts.Add(FString::Printf(TEXT("%s %.1f (growth %.2f)"),
			GetAttributeName((EAttribute)Index), Values[Index], Growth[Index]));
	}
	return FString::Join(Parts, TEXT("  "));
}

const TCHAR* GetGenderName(EGender Gender)
{
	switch (Gender)
	{
	case EGender::Male:   return XWText::Ptr(TEXT("Enum.EGender.Male"));
	case EGender::Female: return XWText::Ptr(TEXT("Enum.EGender.Female"));
	default:              return XWText::Ptr(TEXT("Enum.EGender.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetGenderName */
const TCHAR* GetGenderId(EGender Value)
{
	switch (Value)
	{
	case EGender::Male: return TEXT("Male");
	case EGender::Female: return TEXT("Female");
	default: return TEXT("?");
	}
}
