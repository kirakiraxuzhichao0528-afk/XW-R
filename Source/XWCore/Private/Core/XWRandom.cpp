// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWRandom.h"

const TCHAR* GetXWRandomId(EXWRandom Purpose)
{
	static const TCHAR* Ids[(int32)EXWRandom::Num] =
	{
		TEXT("Setup"), TEXT("Birth"), TEXT("Combat"), TEXT("Effects"), TEXT("Monsters"), TEXT("Exploration"), TEXT("Wandering"), TEXT("Serenity"),
		TEXT("Trade"), TEXT("Research"), TEXT("Crafting"), TEXT("Promotion"), TEXT("Faith"), TEXT("Rules"), TEXT("OuterGods"), TEXT("Persona"),
	};
	return (int32)Purpose < (int32)EXWRandom::Num ? Ids[(int32)Purpose] : TEXT("None");
}
