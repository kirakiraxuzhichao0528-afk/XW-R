// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonTypes.h"

// 字段顺序就是存档格式：加字段只往末尾加、升 `SaveStateVersion`
FArchive& operator<<(FArchive& Ar, FPerson& Person)
{
	Ar << Person.Name;
	Ar << Person.Civilization;

	uint8 RankRaw = (uint8)Person.Rank;
	Ar << RankRaw;
	if (Ar.IsLoading()) { Person.Rank = (ESequenceRank)RankRaw; }

	Ar << Person.Personality;
	Ar << Person.Attributes;

	uint8 GenderRaw = (uint8)Person.Gender;
	Ar << GenderRaw;
	if (Ar.IsLoading()) { Person.Gender = (EGender)GenderRaw; }
	Ar << Person.Age;
	Ar << Person.Height;
	Ar << Person.Weight;
	Ar << Person.ReasonCapacity;
	Ar << Person.BoundReason;
	Ar << Person.PathwayHistory;

	uint8 StateRaw = (uint8)Person.State;
	Ar << StateRaw;
	if (Ar.IsLoading()) { Person.State = (EPersonState)StateRaw; }

	Ar << Person.TileIndex;
	for (FName& Slot : Person.SkillSlots) { Ar << Slot; }
	for (FItemHandle& Slot : Person.EquipSlots) { Ar << Slot; }
	for (float& V : Person.EquipBonus) { Ar << V; }
	Ar << Person.GearAffixes;
	Ar << Person.AssignedPathway;
	Ar << Person.MainGod;
	Ar << Person.FounderSite;
	Ar << Person.FounderWaitTurns;
	Ar << Person.bMythicFormActive;
	Ar << Person.WoundedTroops;
	Ar << Person.AttacksLeft;
	Ar << Person.LastEngagedTurn;
	Ar << Person.DownedTurn;
	Ar << Person.bIncapacitated;
	Ar << Person.MaxMovement;
	Ar << Person.MovementLeft;
	Ar << Person.MonsterSpecies;
	Ar << Person.MonsterMaxBlood;
	Ar << Person.PreachCity;
	Ar << Person.PreachTurns;
	Ar << Person.EngagedSinceTurn;
	Ar << Person.bLandmarkRecovery;
	Ar << Person.Experiences;
	Ar << Person.bEverLeftCity;
	Ar << Person.MoveGoal;
	Ar << Person.bStandby;
	Ar << Person.bProtagonist;
	Ar << Person.FromCity;
	Ar << Person.BoundWonder;
	Ar << Person.Mutation;
	Ar << Person.MutationAffixes;
	Ar << Person.LifespanLost;
	Ar << Person.DivinityCap;
	Ar << Person.bGranted;
	Ar << Person.bPostLocked;
	Ar << Person.bSkillsSealed;
	Ar << Person.BirthCity;
	Ar << Person.PersonaTags;
	Ar << Person.bPersonaRolled;
	return Ar;
}
