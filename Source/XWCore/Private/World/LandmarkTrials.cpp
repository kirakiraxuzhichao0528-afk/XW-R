// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/LandmarkTrials.h"
#include "World/Modifiers.h"
#include "World/Chronicle.h"
#include "World/WorldEvents.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/ReasonPool.h"
#include "World/SignatureSkills.h"
#include "World/SkillResearch.h"
#include "World/Treasure.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetLandmarkTrialResultName(ELandmarkTrialResult Result)
{
	switch (Result)
	{
	case ELandmarkTrialResult::Ok:                  return TEXT("Ok");
	case ELandmarkTrialResult::NoLandmark:          return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.NoLandmark"));
	case ELandmarkTrialResult::NoPeople:            return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.NoPeople"));
	case ELandmarkTrialResult::InvalidPerson:       return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.InvalidPerson"));
	case ELandmarkTrialResult::NotSameCivilization: return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.NotSameCivilization"));
	case ELandmarkTrialResult::NotNear:             return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.NotNear"));
	case ELandmarkTrialResult::NoActionLeft:        return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.NoActionLeft"));
	case ELandmarkTrialResult::AlreadyCleared:      return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.AlreadyCleared"));
	case ELandmarkTrialResult::ClaimedByOther:      return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.ClaimedByOther"));
	default:                                        return XWText::Ptr(TEXT("Enum.ELandmarkTrialResult.Default"));
	}
}

namespace XWLandmarkTrials
{

namespace
{
	const TCHAR* File = TEXT("LandmarkTrialRewards.csv");
	constexpr int32 MaxTeam = 3;

	TArray<FLandmarkTrialReward>& Storage() { static TArray<FLandmarkTrialReward> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Era"), TEXT("Tier"), TEXT("Appeasements"), TEXT("FineChance"), TEXT("Blueprints") };
		TArray<FLandmarkTrialReward> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FLandmarkTrialReward R;
			XWData::ParseEnumCell(T, Row, TEXT("Era"), &GetEraId, R.Era, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier")), R.Tier, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Appeasements")), R.Appeasements, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("FineChance")), R.FineChance, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Blueprints")), R.Blueprints, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (R.Tier < 1 || R.Tier > 3) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" must be 1~3")); continue; }
			Out.Add(R);
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("LandmarkTrialRewards"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	float Roll(FXWWorld& World)
	{
		return World.DebugTreasureRoll >= 0.0f ? World.DebugTreasureRoll : World.GetRandom(EXWRandom::Exploration).FRand();
	}

	/** 这个人站在这个神迹格上或挨着 → 返回那一格；否则 INDEX_NONE */
	int32 FindNearTile(const FXWWorld& World, const FPerson& P, FName LandmarkId)
	{
		auto Is = [&World, LandmarkId](int32 Tile)
		{
			const FLandmarkDef* Def = XWLandmarks::FindAt(World.GetMap(), Tile);
			return Def && Def->Id == LandmarkId;
		};
		if (Is(P.TileIndex)) { return P.TileIndex; }
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(P.TileIndex, Neighbors);
		for (int32 N : Neighbors) { if (Is(N)) { return N; } }
		return INDEX_NONE;
	}

	/** 通关奖励：安抚物（种类按神迹那一格）进首都库，图纸进本国图纸库 */
	void GiveReward(FXWWorld& World, FCivilizationHandle CivHandle, int32 Tier, int32 Tile, FString& OutText)
	{
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const FLandmarkTrialReward* Reward = FindReward(XWEra::GetEra(World), Tier);
		if (!Reward) { OutText = XWText::Str(TEXT("Trial.NoRewardTable")); return; }

		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		FName Kind = XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Tile));
		if (Kind.IsNone()) { Kind = FName(TEXT("Appeasement.Generic")); }
		int32 Count = Reward->Appeasements;
		if (const float Percent = XWModifiers::Get(World, FModifierTarget::OfCiv(CivHandle), TEXT("TrialRewardPct")).Percent; Percent > 0.0f && Count > 0)   // 方略 · 讨魔护境（5h）
		{
			const float Want = Count * (1.0f + Percent / 100.0f);
			Count = FMath::FloorToInt(Want) + (Roll(World) < Want - FMath::FloorToFloat(Want) ? 1 : 0);
		}
		for (int32 i = 0; i < Count; ++i)
		{
			const EAppeasementTier ItemTier = Roll(World) < Reward->FineChance / 100.0f ? EAppeasementTier::Fine : EAppeasementTier::Common;
			FItemInstance Item = XWAppeasement::MakeAtTier(Kind, ItemTier);
			Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);   // 凝固的理性从犹格池划走（守恒）
			const FItemLocation InCapital = FItemLocation::InCity(Capital);
			const int32 Capacity = Capital.IsSet() ? XWItems::GetCapacity(World, InCapital) : 0;
			const bool bRoom = Capital.IsSet() && (Capacity < 0 || XWItems::GetUsedSlots(World, InCapital) < Capacity);
			const FItemHandle Placed = XWItems::PlaceInstance(World, MoveTemp(Item), bRoom ? InCapital : FItemLocation::OnTile(Tile));
			OutText += FString::Printf(TEXT(" %s"), *XWItems::Describe(World, Placed));
		}

		TArray<const FNeutralSkillDef*> Pool;
		XWNeutralSkills::GetConverted(ESkillGrade::D, Pool);
		Pool.RemoveAll([Civ](const FNeutralSkillDef* D) { return XWSkillResearch::Knows(*Civ, D->Id) || XWSkillResearch::HasBlueprint(*Civ, D->Id); });
		for (int32 i = 0; i < Reward->Blueprints && Pool.Num() > 0; ++i)
		{
			const int32 Pick = World.GetRandom(EXWRandom::Exploration).RandRange(0, Pool.Num() - 1);
			XWSkillResearch::AddBlueprint(*Civ, Pool[Pick]->Id);
			OutText += XWText::Fmt(TEXT("Trial.RewardBlueprint"), TEXT("Name"), FText::FromString(Pool[Pick]->Name));
			Pool.RemoveAt(Pick);
		}
	}
}

int32 GetTier(FName LandmarkId)
{
	const FLandmarkDef* Def = XWLandmarks::Find(LandmarkId);
	if (!Def) { return 0; }
	switch (Def->Class)
	{
	case ELandmarkClass::Bounty:
	case ELandmarkClass::Afterglow:  return 1;
	case ELandmarkClass::Sanctuary:
	case ELandmarkClass::Revelation: return 2;
	default:                         return 3;
	}
}

EAttribute GetStageAttribute(FName LandmarkId, int32 Stage)
{
	static const EAttribute Order[] = { EAttribute::Strength, EAttribute::Agility, EAttribute::Intelligence, EAttribute::Endurance };
	const FLandmarkId Id = XWLandmarks::FindId(LandmarkId);
	const int32 Offset = Id.IsValid() ? (int32)Id.Value : 0;
	return Order[(Offset + FMath::Max(0, Stage)) % 4];
}

int32 GetProgress(const FXWWorld& World, FCivilizationHandle CivHandle, FName LandmarkId)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const int32* Found = Civ ? Civ->LandmarkTrials.Find(LandmarkId) : nullptr;
	return Found ? *Found : 0;
}

bool IsDoneFor(const FXWWorld& World, FCivilizationHandle CivHandle, FName LandmarkId)
{
	if (World.LandmarkClaims.Contains(LandmarkId)) { return true; }   // 有人拿走了：拿走的是自己 = 通关了，是别人 = 关闭
	const int32 Tier = GetTier(LandmarkId);
	return Tier <= 0 || GetProgress(World, CivHandle, LandmarkId) >= Tier + 1;
}

float GetChance(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName LandmarkId, int32 Stage)
{
	const int32 Tier = GetTier(LandmarkId);
	const EAttribute Attr = GetStageAttribute(LandmarkId, Stage);
	float Best = 0.0f;
	for (FPersonHandle H : Team)
	{
		if (const FPerson* P = World.GetEntities().FindPerson(H)) { Best = FMath::Max(Best, P->GetEffectiveAttribute(Attr)); }
	}
	const float Base = XWTreasure::GetCheckChance(Best - World.LandmarkTrialParams.ThresholdPerTier * (float)(Tier - 1));
	return FMath::Min(0.95f, Base + World.LandmarkTrialParams.CompanionBonus / 100.0f * (float)FMath::Max(0, Team.Num() - 1));
}

ELandmarkTrialResult CanAttempt(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName LandmarkId)
{
	const int32 Tier = GetTier(LandmarkId);
	if (Tier <= 0) { return ELandmarkTrialResult::NoLandmark; }
	if (Team.Num() < 1 || Team.Num() > MaxTeam) { return ELandmarkTrialResult::NoPeople; }
	FCivilizationHandle Civ;
	for (FPersonHandle H : Team)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap() || P->IsIncapacitated()) { return ELandmarkTrialResult::InvalidPerson; }
		if (!P->Civilization.IsSet() || (Civ.IsSet() && Civ != P->Civilization)) { return ELandmarkTrialResult::NotSameCivilization; }
		Civ = P->Civilization;
	}
	for (FPersonHandle H : Team)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (FindNearTile(World, *P, LandmarkId) == INDEX_NONE) { return ELandmarkTrialResult::NotNear; }
		if (P->AttacksLeft <= 0) { return ELandmarkTrialResult::NoActionLeft; }
	}
	if (const FCivilizationHandle* By = World.LandmarkClaims.Find(LandmarkId))   // 先通关的拿走、神迹关闭（B-c）
	{
		return *By == Civ ? ELandmarkTrialResult::AlreadyCleared : ELandmarkTrialResult::ClaimedByOther;
	}
	if (GetProgress(World, Civ, LandmarkId) >= Tier + 1) { return ELandmarkTrialResult::AlreadyCleared; }
	return ELandmarkTrialResult::Ok;
}

FLandmarkTrialOutcome Attempt(FXWWorld& World, const TArray<FPersonHandle>& Team, FName LandmarkId)
{
	FLandmarkTrialOutcome Out;
	Out.Result = CanAttempt(World, Team, LandmarkId);
	if (Out.Result != ELandmarkTrialResult::Ok) { return Out; }

	const FPerson* Leader = World.GetEntities().FindPerson(Team[0]);
	const FCivilizationHandle CivHandle = Leader->Civilization;
	const int32 Tile = FindNearTile(World, *Leader, LandmarkId);
	Out.Tier = GetTier(LandmarkId);
	Out.StageCount = Out.Tier + 1;
	Out.Stage = GetProgress(World, CivHandle, LandmarkId);
	Out.Attribute = GetStageAttribute(LandmarkId, Out.Stage);
	Out.Chance = GetChance(World, Team, LandmarkId, Out.Stage);
	Out.bPassed = Roll(World) < Out.Chance;

	// 闯关的人这回合行动用完
	for (FPersonHandle H : Team)
	{
		FPerson* P = World.GetEntities().FindPerson(H);
		P->MovementLeft = 0.0f;
		P->AttacksLeft = 0;
		if (!Out.bPassed)
		{
			// 没过：每人掉 档 × FailDivinityPerTier 神性，进伤兵池，最少留 1（不倒下）
			const float Lost = FMath::Min(World.LandmarkTrialParams.FailDivinityPerTier * (float)Out.Tier, FMath::Max(0.0f, P->GetHeldDivinity() - 1.0f));
			P->BoundReason -= Lost;
			P->WoundedTroops += Lost;
		}
	}

	const FLandmarkDef* Def = XWLandmarks::Find(LandmarkId);
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	FString Text;
	if (Out.bPassed)
	{
		World.GetEntities().FindCivilization(CivHandle)->LandmarkTrials.Add(LandmarkId, Out.Stage + 1);
		Out.bCleared = Out.Stage + 1 >= Out.StageCount;
		if (Out.bCleared)
		{
			GiveReward(World, CivHandle, Out.Tier, Tile, Text);
			World.LandmarkClaims.Add(LandmarkId, CivHandle);   // 先通关的拿走，神迹关闭（玩家介入 B-c）
			for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)   // 建图时分给它的 S / A 进本文明的神迹术式
			{
				if (Inst.DefId != LandmarkId) { continue; }
				FCivilization* Winner = World.GetEntities().FindCivilization(CivHandle);
				for (FName Skill : Inst.RewardSkills)
				{
					Winner->LandmarkSkills.AddUnique(Skill);
					const FSignatureSkillDef* SkillDef = XWSignatureSkills::Find(Skill);
					Text += TEXT(" ") + XWText::Fmt(TEXT("TrialPanel.RewardSkill"), TEXT("Grade"), FText::FromString(SkillDef ? GetSkillGradeName(SkillDef->Grade) : TEXT("?")), TEXT("Skill"), FText::FromString(SkillDef ? SkillDef->Name : Skill.ToString()));
				}
				break;
			}
			FChronicleEntry Entry;   // 编年史：神迹通关（C1）
			Entry.Kind = EChronicleKind::LandmarkCleared;
			Entry.Civ = CivHandle;
			Entry.Id = LandmarkId;
			Entry.Tile = Tile;
			if (const FLandmarkDef* L = XWLandmarks::Find(LandmarkId)) { Entry.OtherName = L->DisplayName; }
			XWChronicle::Note(World, MoveTemp(Entry));
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s challenges landmark %s (tier %d, stage %d / %d, check %s, success %.0f%%, %d people): %s%s"),
		Civ ? *Civ->Name : TEXT("?"), Def ? *Def->DisplayName : TEXT("?"), Out.Tier, Out.Stage + 1, Out.StageCount,
		GetAttributeId(Out.Attribute), Out.Chance * 100.0f, Team.Num(),
		Out.bPassed ? (Out.bCleared ? TEXT("cleared, rewards: ") : TEXT("passed")) : TEXT("failed"), *Text);
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::TrialDone;
		E.Person = Team[0];
		E.Civ = CivHandle;
		E.Id = LandmarkId;
		E.Tile = Tile;
		E.Count = Out.bCleared ? 2 : Out.bPassed ? 1 : 0;
		XWEvents::Note(World, MoveTemp(E));
	}
	return Out;
}

const FLandmarkTrialReward* FindReward(EEra Era, int32 Tier)
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("LandmarkTrialRewards"), Errors);
	}
	const FLandmarkTrialReward* Best = nullptr;
	for (const FLandmarkTrialReward& R : Storage())   // 本时代没写就用写了的最近一个更早的时代
	{
		if (R.Tier == Tier && R.Era <= Era && (!Best || R.Era > Best->Era)) { Best = &R; }
	}
	return Best;
}

} // namespace XWLandmarkTrials
