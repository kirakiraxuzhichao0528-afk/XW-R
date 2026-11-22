// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WorldVision.h"
#include "World/XWWorld.h"
#include "World/Diplomacy.h"
#include "World/YogAbilities.h"

void XWVision::GetVisibleTiles(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& OutTiles)
{
	FKnowledgeSystem::ComputeVisibleTiles(
		Civ, World.GetEntities(), World.GetMap(), World.GetGrid(), World.VisionParams, OutTiles, &World.GetCities());
	XWDiplomacy::AddEnvoySight(World, Civ, OutTiles);   // 使节常驻的首都（2.0 落地 B8-5）
	XWYogAbilities::AddPresenceSight(World, Civ, OutTiles);   // 亲临：这一回合那一片全开（L5f）
}

/** 各国使节常驻的首都那一片（2.0 落地 B8-5）；只记有的 */
static TMap<FCivilizationHandle, TSet<int32>> GatherEnvoySight(const FXWWorld& World)
{
	TMap<FCivilizationHandle, TSet<int32>> Out;
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		TSet<int32> Tiles;
		XWDiplomacy::AddEnvoySight(World, Civ, Tiles);
		if (Tiles.Num() > 0) { Out.Add(Civ, MoveTemp(Tiles)); }
	}
	return Out;
}

/** 亲临（L5f）：主角的文明这一回合多看一片，照常刷一遍后再把那一片并进去 */
static void RefreshPresenceSight(const FXWWorld& World, FKnowledgeSystem& Knowledge, const FMapOccupancy& Occupancy, FCivilizationHandle Civ, int32 Turn)
{
	TSet<int32> Extra;
	XWYogAbilities::AddPresenceSight(World, Civ, Extra);
	FCivilizationKnowledge* K = Extra.Num() > 0 ? Knowledge.Find(Civ) : nullptr;
	if (!K) { return; }
	TSet<int32> Tiles;
	XWVision::GetVisibleTiles(World, Civ, Tiles);
	K->RefreshFromVisibility(Tiles, World.GetMap(), World.GetEntities(), Occupancy, Turn);
}

void XWVision::RefreshKnowledge(FXWWorld& World, FCivilizationHandle Civ)
{
	TSet<int32> Envoys;
	XWDiplomacy::AddEnvoySight(World, Civ, Envoys);
	World.GetKnowledgeSystemMutable().RefreshCivilization(Civ, World.GetEntities(), World.GetMap(), World.GetOccupancyMutable(), World.GetGrid(),
		World.VisionParams, World.GetTurnManager().GetCurrentTurn(), &World.GetCities(), &Envoys);
	RefreshPresenceSight(World, World.GetKnowledgeSystemMutable(), World.GetOccupancyMutable(), Civ, World.GetTurnManager().GetCurrentTurn());
}

void XWVision::RefreshAllKnowledge(FXWWorld& World)
{
	const TMap<FCivilizationHandle, TSet<int32>> Envoys = GatherEnvoySight(World);
	World.GetKnowledgeSystemMutable().RefreshAll(World.GetEntities(), World.GetMap(), World.GetOccupancyMutable(), World.GetGrid(),
		World.VisionParams, World.GetTurnManager().GetCurrentTurn(), &World.GetCities(), &Envoys);
	const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
	if (Hero) { RefreshPresenceSight(World, World.GetKnowledgeSystemMutable(), World.GetOccupancyMutable(), Hero->Civilization, World.GetTurnManager().GetCurrentTurn()); }
}
