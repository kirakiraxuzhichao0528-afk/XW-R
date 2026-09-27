// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleFormation.h"

#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetBattleSlotName(EBattleSlot Slot)
{
	switch (Slot)
	{
	case EBattleSlot::Front:  return TEXT("前");
	case EBattleSlot::Middle: return TEXT("中");
	case EBattleSlot::Back:   return TEXT("后");
	default:                  return TEXT("未入列");
	}
}
