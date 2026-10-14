// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Relations.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

namespace XWRelations
{

namespace
{
	/** 不看文明关系的那部分敌我（怪物、失控者、无文明的人）；返回 true 表示已经有结论 */
	bool ResolveWithoutRelations(const FPerson& A, const FPerson& B, bool& bOutHostile)
	{
		if (A.IsMonster() || B.IsMonster()) { bOutHostile = !(A.IsMonster() && B.IsMonster()); return true; }
		if (A.bRogue || B.bRogue) { bOutHostile = true; return true; }
		if (A.Civilization.IsSet() && B.Civilization.IsSet())
		{
			if (A.Civilization == B.Civilization) { bOutHostile = false; return true; }
			return false;   // 不同文明：看关系
		}
		if (A.Civilization.IsSet() || B.Civilization.IsSet()) { bOutHostile = true; return true; }   // 有文明对无文明：照旧敌对
		bOutHostile = !(A.BelievedGod.IsSet() && A.BelievedGod == B.BelievedGod);
		return true;
	}
}

EDiplomaticState GetState(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	if (!A.IsSet() || !B.IsSet() || A == B) { return EDiplomaticState::Peace; }
	const FDiplomaticTie* Tie = FindTie(Entities, A, B);
	return Tie && Tie->State < (uint8)EDiplomaticState::Num ? (EDiplomaticState)Tie->State : EDiplomaticState::Peace;
}

const FDiplomaticTie* FindTie(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	if (!A.IsSet() || !B.IsSet() || A == B) { return nullptr; }
	const FCivilization* Civ = Entities.FindCivilization(A);
	return Civ ? Civ->Relations.Find(B) : nullptr;
}

EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(World.GetEntities(), A, B);
}

bool IsAtWar(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(Entities, A, B) == EDiplomaticState::War;
}

bool AreHostile(const FEntityRegistry& Entities, const FPerson& A, const FPerson& B)
{
	bool bHostile = false;
	if (ResolveWithoutRelations(A, B, bHostile)) { return bHostile; }
	return IsAtWar(Entities, A.Civilization, B.Civilization);
}

bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B)
{
	return AreHostile(World.GetEntities(), A, B);
}

bool BlocksZoneOfControl(const FEntityRegistry& Entities, const FPerson& Viewer, const FPerson& Other)
{
	bool bHostile = false;
	if (ResolveWithoutRelations(Viewer, Other, bHostile)) { return bHostile; }
	return GetState(Entities, Viewer.Civilization, Other.Civilization) != EDiplomaticState::Peace;   // 交战与戒备都挡
}

void AddOpinion(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, EOpinionSource Kind, float Value)
{
	FCivilization* Civ = World.GetEntities().FindCivilization(From);
	if (!Civ || !Toward.IsSet() || From == Toward || (int32)Kind >= FOpinionMemory::Num) { return; }
	const float Limit = World.DiplomacyParams.OpinionLimit;
	float& Slot = Civ->OpinionMemory.FindOrAdd(Toward).Values[(int32)Kind];
	Slot = FMath::Clamp(Slot + Value, -Limit, Limit);
}

void OnCityConquered(FXWWorld& World, FCivilizationHandle Conqueror, FCivilizationHandle Loser)
{
	AddOpinion(World, Loser, Conqueror, EOpinionSource::TookOurCities, World.DiplomacyParams.OpinionCityTaken);
}

void OnCityLiberated(FXWWorld& World, FCivilizationHandle Liberator, FCivilizationHandle Receiver)
{
	AddOpinion(World, Receiver, Liberator, EOpinionSource::LiberatedOurCity, World.DiplomacyParams.OpinionCityLiberated);
}

} // namespace XWRelations
