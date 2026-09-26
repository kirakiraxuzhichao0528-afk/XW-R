// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillResearch.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/NeutralSkillPool.h"
#include "World/XWWorld.h"

namespace XWSkillResearch
{

const FName ResearchPointId(TEXT("SkillResearch"));

void TickCivilization(FXWWorld& World, FCivilizationHandle CivHandle, TArray<FName>& OutUnlocked)
{
	OutUnlocked.Reset();

	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }

	// --- 各城建筑的每回合点数入库 ---
	TArray<FCityHandle> OwnedCities;
	World.GetCities().GetCitiesOf(CivHandle, OwnedCities);
	for (FCityHandle City : OwnedCities)
	{
		World.GetDistricts().AddCityPointsPerTurn(City, Civ->Points);
	}

	// --- 按顺序解开：够就解，不够就停（不跳着解便宜的） ---
	float* Stock = Civ->Points.Find(ResearchPointId);
	if (!Stock) { return; }

	for (FSkillBlueprint& Blueprint : Civ->SkillBlueprints)
	{
		if (Blueprint.bUnlocked) { continue; }

		const FNeutralSkillDef* Def = XWNeutralSkills::Find(Blueprint.Skill);
		if (!Def) { continue; }   // 表里已经没有了：跳过，不堵后面的

		const float Cost = World.SkillResearchParams.UnlockCost[(int32)Def->Grade];
		if (*Stock < Cost) { break; }

		*Stock -= Cost;
		Blueprint.bUnlocked = true;
		OutUnlocked.Add(Blueprint.Skill);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s 解开了术式「%s」（%s 级，花 %.0f 点）"),
			*Civ->Name, *Def->Name, GetSkillGradeName(Def->Grade), Cost);
	}
}

bool AddBlueprint(FCivilization& Civ, FName Skill)
{
	if (Skill.IsNone() || HasBlueprint(Civ, Skill)) { return false; }
	FSkillBlueprint& Blueprint = Civ.SkillBlueprints.AddDefaulted_GetRef();
	Blueprint.Skill = Skill;
	return true;
}

bool MoveToFront(FCivilization& Civ, FName Skill)
{
	const int32 From = Civ.SkillBlueprints.IndexOfByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
	if (From == INDEX_NONE || Civ.SkillBlueprints[From].bUnlocked) { return false; }

	const int32 To = Civ.SkillBlueprints.IndexOfByPredicate(
		[](const FSkillBlueprint& B) { return !B.bUnlocked; });

	const FSkillBlueprint Moving = Civ.SkillBlueprints[From];
	Civ.SkillBlueprints.RemoveAt(From);
	Civ.SkillBlueprints.Insert(Moving, To);   // To ≤ From，删掉 From 不影响 To
	return true;
}

bool HasBlueprint(const FCivilization& Civ, FName Skill)
{
	return Civ.SkillBlueprints.ContainsByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
}

bool Knows(const FCivilization& Civ, FName Skill)
{
	return Civ.SkillBlueprints.ContainsByPredicate(
		[Skill](const FSkillBlueprint& B) { return B.Skill == Skill && B.bUnlocked; });
}

} // namespace XWSkillResearch
