// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityDefense.h"

#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/EraTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "World/XWWorld.h"

namespace XWCityDefense
{

FCityHandle GetCityAtCenter(const FXWWorld& World, int32 Tile)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return FCityHandle(); }
	const FCityHandle Handle = World.GetCities().GetTileOwner(Tile);
	const FCity* City = World.GetCities().Find(Handle);
	return (City && City->CenterTile == Tile) ? Handle : FCityHandle();
}

void GetCandidates(const FXWWorld& World, FCityHandle CityHandle, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	const bool bOnlyExtraordinary = Civ && Civ->Progress.Era >= (int32)EEra::Classical;   // 进入古典以后只算非凡者
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsStanding() || P->bRogue || P->IsAvatar()) { continue; }
		if (bOnlyExtraordinary && P->Rank == ESequenceRank::Mortal) { continue; }
		Out.Add(H);
	}
}

namespace
{
	FPersonHandle PickBest(const FXWWorld& World, FCityHandle City, EAttribute A, EAttribute B)
	{
		TArray<FPersonHandle> Candidates;
		GetCandidates(World, City, Candidates);
		FPersonHandle Best;
		float BestScore = -FLT_MAX;
		for (FPersonHandle H : Candidates)   // 相同取先登记的：严格大于才换
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const float Score = P->GetEffectiveAttribute(A) + P->GetEffectiveAttribute(B);
			if (Score > BestScore) { BestScore = Score; Best = H; }
		}
		return Best;
	}
}

FPersonHandle GetDefender(const FXWWorld& World, FCityHandle City)
{
	return PickBest(World, City, EAttribute::Endurance, EAttribute::Intelligence);
}

FPersonHandle GetShooter(const FXWWorld& World, FCityHandle City)
{
	return PickBest(World, City, EAttribute::Strength, EAttribute::Intelligence);
}

float GetWallReduction(const FXWWorld& World, FCityHandle City)
{
	TArray<FDistrictHandle> Districts;
	World.GetDistricts().GetDistrictsOf(City, Districts);
	float Best = 0.0f;
	for (FDistrictHandle D : Districts)
	{
		const FDistrict* District = World.GetDistricts().Find(D);
		if (!District) { continue; }
		for (const FDistrictBuilding& B : District->Buildings)
		{
			if (const FBuildingDef* Def = XWBuilding::Find(B.Id)) { Best = FMath::Max(Best, Def->WallDamageReductionPercent); }
		}
	}
	return FMath::Clamp(Best / 100.0f, 0.0f, 1.0f);
}

float GetSiegeIgnore(const FXWWorld& World, FPersonHandle Attacker)
{
	const FPerson* P = World.GetEntities().FindPerson(Attacker);
	if (!P) { return 0.0f; }
	float Percent = 0.0f;
	if (const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		Civ && XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Siege"), Civ->Progress, World.GetTrees()))
	{
		Percent += World.CombatParams.SiegeIgnorePercent;   // 星位图「垒石」的攻城
	}
	for (int32 I = 0; I < FPerson::SkillSlotCount; ++I)
	{
		if (const FSkillEffectDef* FX = XWSkillEffects::Find(P->SkillSlots[I])) { Percent += FX->SiegeIgnorePercent; }   // 破垣
	}
	return FMath::Clamp(Percent / 100.0f, 0.0f, 1.0f);
}

bool IsHostileTo(const FXWWorld& World, FPersonHandle Attacker, FCityHandle CityHandle)
{
	const FPerson* P = World.GetEntities().FindPerson(Attacker);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!P || !City) { return false; }
	return P->bRogue || P->Civilization != City->Civilization;
}

bool CanShoot(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	return City && City->LastShotTurn != World.GetCurrentTurn() && GetWallReduction(World, CityHandle) > 0.0f
		&& GetShooter(World, CityHandle).IsSet();
}

bool IsEngaged(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->LastEngagedTurn != INDEX_NONE && World.GetCurrentTurn() - P->LastEngagedTurn < Window) { return true; }
	}
	return false;
}

bool IsSurrounded(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	TArray<int32> Around;
	World.GetGrid().GetNeighbors(City->CenterTile, Around);
	int32 Standable = 0;
	for (int32 T : Around)
	{
		if (!XWMovement::IsStandable(World.GetMap(), T, World.MovementParams)) { continue; }   // 水、山这类不算
		++Standable;
		bool bEnemyHere = false;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsStanding() && (P->bRogue || P->Civilization != City->Civilization)) { bEnemyHere = true; break; }
		}
		if (!bEnemyHere) { return false; }
	}
	return Standable > 0;
}

} // namespace XWCityDefense
