// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleState.h"

#include "Entity/EntityRegistry.h"
#include "World/BattleZones.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"

namespace XWBattleState
{

bool IsNonCombatant(const FXWWorld& World, FPersonHandle Person)
{
	// ⏳ 目前只有**正在跑商路的商人** —— 见头文件里那段说明。
	//    ⚠️ 这是个占位豁免，🔗 L6 外交上线后应当整个删掉。
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		if (Route.Merchant == Person) { return true; }
	}
	return false;
}

bool HasActed(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return !P || P->AttacksLeft < World.CombatParams.AttacksPerTurn;
}

int32 FindZoneOf(const FXWWorld& World, FPersonHandle Person)
{
	for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
	{
		if (World.BattleZones[Z].Order.Contains(Person)) { return Z; }
	}
	return INDEX_NONE;
}

int32 GetEngagedRound(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->EngagedSinceTurn == INDEX_NONE || P->LastEngagedTurn == INDEX_NONE) { return 1; }
	const int32 Turn = World.GetCurrentTurn();
	if (Turn - P->LastEngagedTurn >= FMath::Max(1, World.CombatParams.DisengageTurns)) { return 1; }   // 已经脱离
	return FMath::Max(1, Turn - P->EngagedSinceTurn + 1);
}

} // namespace XWBattleState
