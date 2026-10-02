// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Diplomacy.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetDiplomaticStateName(EDiplomaticState State)
{
	switch (State)
	{
	case EDiplomaticState::Peace:   return TEXT("和平");
	case EDiplomaticState::Guarded: return TEXT("戒备");
	case EDiplomaticState::War:     return TEXT("交战");
	default:                        return TEXT("?");
	}
}

namespace XWDiplomacy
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
	const FCivilization* Civ = Entities.FindCivilization(A);
	const uint8* Found = Civ ? Civ->Relations.Find(B) : nullptr;
	return Found && *Found < (uint8)EDiplomaticState::Num ? (EDiplomaticState)*Found : EDiplomaticState::Peace;
}

EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(World.GetEntities(), A, B);
}

bool SetState(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State)
{
	if (!A.IsSet() || !B.IsSet() || A == B || State == EDiplomaticState::Num) { return false; }
	FCivilization* CA = Entities.FindCivilization(A);
	FCivilization* CB = Entities.FindCivilization(B);
	if (!CA || !CB) { return false; }
	if (State == EDiplomaticState::Peace)   // 和平就是「没记」
	{
		CA->Relations.Remove(B);
		CB->Relations.Remove(A);
	}
	else
	{
		CA->Relations.Add(B, (uint8)State);
		CB->Relations.Add(A, (uint8)State);
	}
	return true;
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

} // namespace XWDiplomacy
