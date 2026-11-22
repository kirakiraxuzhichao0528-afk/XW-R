// Copyright Epic Games, Inc. All Rights Reserved.

// 敕令：年号表、谋划的目标表与判定（代码规范 B1 从 EdictActions.cpp 拆出）

#include "World/Edicts.h"
#include "World/EdictsShared.h"
#include "World/EdictActionsShared.h"
#include "World/Edicts.h"
#include "World/YogStart.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Diplomacy.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Factions.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Market.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Oracles.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Captives.h"
#include "World/Bonds.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/CityPlans.h"
#include "World/Disasters.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWDiag.h"

namespace XWEdicts
{
namespace Shared
{
	// --- 年号表（L3b-4）---------------------------------------------------------

	static TArray<FName>& ReignStorage() { static TArray<FName> List; return List; }
	static bool& ReignsLoaded() { static bool bValue = false; return bValue; }

	static void LoadReigns(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ReignNames.csv"), Required, T, OutErrors);
		TArray<FName> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (Id.IsNone() || Out.Contains(Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			XWData::Text(TEXT("ReignNames"), Id.ToString(), TEXT("Name"), &OutErrors);
			Out.Add(Id);
		}
		if (Out.Num() == 0) { OutErrors.Add(TEXT("ReignNames.csv: needs at least one reign name")); }
		ReignStorage() = MoveTemp(Out);
		ReignsLoaded() = true;
	}

	static FXWDataTableRegistrar GReignTable(TEXT("ReignNames"), [](TArray<FString>& OutErrors) { LoadReigns(OutErrors); });

	const TArray<FName>& ReignNames()
	{
		if (!ReignsLoaded()) { TArray<FString> Errors; LoadReigns(Errors); XWData::LogErrors(TEXT("ReignNames"), Errors); }
		return ReignStorage();
	}

	// --- 谋划（L3b-7）-----------------------------------------------------------

	static TArray<FSchemeGoalDef>& GoalStorage() { static TArray<FSchemeGoalDef> List; return List; }
	static bool& GoalsLoaded() { static bool bValue = false; return bValue; }

	static void LoadGoals(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Target"), TEXT("Years"), TEXT("Legitimacy") };
		static const TSet<FName> Known = { TEXT("Protect"), TEXT("Weaken"), TEXT("Befriend"), TEXT("Convert"), TEXT("Install"), TEXT("Cultivate") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("SchemeGoals.csv"), Required, T, OutErrors);
		TArray<FSchemeGoalDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FSchemeGoalDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (!Known.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" must be one of Protect, Weaken, Befriend, Convert, Install, Cultivate (the judge is in code)")); }
			D.Target = XWData::ParseIdCell(T, Row, TEXT("Target"));
			if (D.Target != TEXT("Civ") && D.Target != TEXT("Person")) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" must be Civ or Person")); }
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Years")), D.Years, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Legitimacy")), D.Legitimacy, OutErrors);
			D.DisplayName = XWData::Text(TEXT("SchemeGoals"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			if (OutErrors.Num() == Before) { Out.Add(MoveTemp(D)); }
		}
		GoalStorage() = MoveTemp(Out);
		GoalsLoaded() = true;
	}

	static FXWDataTableRegistrar GGoalTable(TEXT("SchemeGoals"), [](TArray<FString>& OutErrors) { LoadGoals(OutErrors); });

	const FSchemeGoalDef* FindGoal(FName Id)
	{
		if (!GoalsLoaded()) { TArray<FString> Errors; LoadGoals(Errors); XWData::LogErrors(TEXT("SchemeGoals"), Errors); }
		return GoalStorage().FindByPredicate([Id](const FSchemeGoalDef& D) { return D.Id == Id; });
	}

	int32 CountCities(const FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		return Cities.Num();
	}

	/** 谋划现在怎样：1 成了、0 还没、−1 没意义了（作废） */
	int32 JudgeScheme(const FXWWorld& World, const FScheme& S, bool bDeadline)
	{
		const FName G = S.Goal;
		const FCivilizationHandle TargetCiv = S.Target.AsCivilization();
		const FPersonHandle TargetP = S.Target.AsPerson();
		if (G == TEXT("Protect"))   // 保住：期满时还在、首都没丢
		{
			if (!World.GetEntities().FindCivilization(TargetCiv) || CountCities(World, TargetCiv) == 0) { return -1; }
			return bDeadline ? 1 : 0;
		}
		if (G == TEXT("Weaken"))
		{
			if (!World.GetEntities().FindCivilization(TargetCiv)) { return 1; }
			return CountCities(World, TargetCiv) < S.StartValue || World.GetRulerOf(TargetCiv) != S.StartKing ? 1 : 0;
		}
		if (G == TEXT("Befriend"))
		{
			if (!World.GetEntities().FindCivilization(TargetCiv)) { return -1; }
			return XWDiplomacy::GetOpinion(World, TargetCiv, S.Civ) >= XWParams::Get<FEdictParams>().BefriendOpinionLine ? 1 : 0;
		}
		if (G == TEXT("Convert"))
		{
			const FCivilization* Target = World.GetEntities().FindCivilization(TargetCiv);
			const FCivilization* Ours = World.GetEntities().FindCivilization(S.Civ);
			if (!Target || !Ours || !Ours->PrimaryGod.IsSet()) { return -1; }
			int32 All = 0, Ours2 = 0;
			for (FPersonHandle H : Target->People)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsMonster()) { continue; }
				++All;
				if (P->MainGod == Ours->PrimaryGod) { ++Ours2; }
			}
			return All > 0 && Ours2 * 2 >= All ? 1 : 0;
		}
		if (G == TEXT("Install"))
		{
			const FPerson* P = World.GetEntities().FindPerson(TargetP);
			if (!P) { return -1; }
			if (World.GetRulerOf(P->Civilization) == TargetP) { return 1; }
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(P->Civilization, Cities);
			for (FCityHandle C : Cities) { if (XWGovernor::GetGovernor(World, C) == TargetP) { return 1; } }
			return 0;
		}
		if (G == TEXT("Cultivate"))
		{
			const FPerson* P = World.GetEntities().FindPerson(TargetP);
			if (!P) { return -1; }
			return (int32)P->Rank > S.StartValue ? 1 : 0;
		}
		return -1;
	}

	void EndScheme(FXWWorld& World, FScheme& S, ESchemeStatus Status)
	{
		S.Status = Status;
		S.EndTurn = World.GetCurrentTurn();
		const FSchemeGoalDef* Goal = FindGoal(S.Goal);
		if (Status == ESchemeStatus::Succeeded && Goal) { XWAuthority::AddLegitimacy(World, S.Civ, Goal->Legitimacy, TEXT("SchemeDone")); }   // 谋划成了大事
		FWorldEvent E;
		E.Kind = EWorldEventKind::SchemeEnded;
		E.Civ = S.Civ;
		E.Id = S.Goal;
		E.Count = S.Id;
		E.Amount = Status == ESchemeStatus::Succeeded ? 1.0f : Status == ESchemeStatus::Failed ? 0.0f : -1.0f;
		E.OtherCiv = S.Target.AsCivilization();
		E.Person = S.Target.AsPerson();
		XWEvents::Note(World, MoveTemp(E));
	}
}
} // namespace XWEdicts
