// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ItemTypes.h"
#include "Core/XWText.h"

const TCHAR* GetItemPlaceName(EItemPlace Place)
{
	switch (Place)
	{
	case EItemPlace::Nowhere:   return XWText::Ptr(TEXT("Enum.EItemPlace.Nowhere"));
	case EItemPlace::City:      return XWText::Ptr(TEXT("Enum.EItemPlace.City"));
	case EItemPlace::Tile:      return XWText::Ptr(TEXT("Enum.EItemPlace.Tile"));
	case EItemPlace::Contained: return XWText::Ptr(TEXT("Enum.EItemPlace.Contained"));
	case EItemPlace::Equipped:  return XWText::Ptr(TEXT("Enum.EItemPlace.Equipped"));
	default:                    return TEXT("?");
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
		Result += XWText::Fmt(TEXT("PersonPanel.SlotNote"), TEXT("Note"), FText::FromString(Text));
	}

	return Result;
}
