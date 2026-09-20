// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ItemTypes.h"

const TCHAR* GetItemPlaceName(EItemPlace Place)
{
	switch (Place)
	{
	case EItemPlace::Nowhere:   return TEXT("无主");
	case EItemPlace::Person:    return TEXT("道具栏");
	case EItemPlace::City:      return TEXT("城市国库");
	case EItemPlace::Tile:      return TEXT("掉在地上");
	case EItemPlace::Contained: return TEXT("已容纳");
	default:                    return TEXT("?");
	}
}

const TCHAR* GetItemEffectName(EItemEffect Effect)
{
	switch (Effect)
	{
	case EItemEffect::DivinityAbsorption: return TEXT("吸收外泄神性");
	case EItemEffect::ReasonRecovery:     return TEXT("理性恢复加成");
	case EItemEffect::ReasonCapacity:     return TEXT("理性上限加成");
	case EItemEffect::DivinityCapacity:   return TEXT("设施神性载量");
	default:                              return TEXT("?");
	}
}

FString FItemInstance::Describe() const
{
	FString Result;

	// ⭐ 品级（⏳ 0 = 普通，不写出来）
	if (Tier > 0)
	{
		Result += FString::Printf(TEXT("T%d·"), (int32)Tier);
	}

	Result += DefId.ToString();

	if (Affixes.Num() > 0)
	{
		FString Text;
		for (int32 Index = 0; Index < Affixes.Num(); ++Index)
		{
			if (Index > 0) { Text += TEXT("·"); }
			Text += Affixes[Index].ToString();
		}
		Result += FString::Printf(TEXT("（%s）"), *Text);
	}

	return Result;
}
