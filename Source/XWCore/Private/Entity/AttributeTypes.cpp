// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/AttributeTypes.h"
#include "Entity/PersonTypes.h"

const TCHAR* GetAttributeName(EAttribute Attribute)
{
	switch (Attribute)
	{
	case EAttribute::Strength:     return TEXT("力量");
	case EAttribute::Endurance:    return TEXT("耐力");
	case EAttribute::Intelligence: return TEXT("智力");
	case EAttribute::Agility:      return TEXT("敏捷");
	default:                       return TEXT("未知属性");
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
	case EScalingAttribute::None:         return TEXT("无");
	case EScalingAttribute::Strength:     return TEXT("力量");
	case EScalingAttribute::Endurance:    return TEXT("耐力");
	case EScalingAttribute::Intelligence: return TEXT("智力");
	case EScalingAttribute::Agility:      return TEXT("敏捷");
	default:                              return TEXT("未知");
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
		Parts.Add(FString::Printf(TEXT("%s %.1f（成长 %.2f）"),
			GetAttributeName((EAttribute)Index), Values[Index], Growth[Index]));
	}
	return FString::Join(Parts, TEXT("  "));
}

const TCHAR* GetGenderName(EGender Gender)
{
	switch (Gender)
	{
	case EGender::Male:   return TEXT("男");
	case EGender::Female: return TEXT("女");
	default:              return TEXT("未知性别");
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
