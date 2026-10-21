// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProtagonistTruth.h"
#include "World/Governor.h"
#include "World/Era.h"

#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTypes.h"
#include "World/AIRules.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/EquipmentTypes.h"
#include "World/Experience.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/OuterGods.h"
#include "World/ProductionItem.h"
#include "World/ResourceTypes.h"
#include "World/Rules.h"
#include "World/Treasure.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetTruthTargetName(ETruthTarget Target)
{
	switch (Target)
	{
	case ETruthTarget::Tile:         return XWText::Ptr(TEXT("Enum.ETruthTarget.Tile"));
	case ETruthTarget::Person:       return XWText::Ptr(TEXT("Enum.ETruthTarget.Person"));
	case ETruthTarget::Civilization: return XWText::Ptr(TEXT("Enum.ETruthTarget.Civilization"));
	case ETruthTarget::None:         return XWText::Ptr(TEXT("Enum.ETruthTarget.None"));
	default:                         return XWText::Ptr(TEXT("Enum.ETruthTarget.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetTruthTargetName */
const TCHAR* GetTruthTargetId(ETruthTarget Value)
{
	switch (Value)
	{
	case ETruthTarget::Tile: return TEXT("Tile");
	case ETruthTarget::Person: return TEXT("Person");
	case ETruthTarget::Civilization: return TEXT("Civilization");
	case ETruthTarget::None: return TEXT("None");
	default: return TEXT("?");
	}
}

namespace XWTruth
{

namespace
{
	const TCHAR* File = TEXT("TruthQuestions.csv");

	TArray<FTruthQuestionDef>& Storage() { static TArray<FTruthQuestionDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Target"), TEXT("Radius"), TEXT("Notice") };
		TArray<FTruthQuestionDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FTruthQuestionDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Question = XWData::Text(TEXT("TruthQuestions"), D.Id.ToString(), TEXT("Question"), &OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Target"), &GetTruthTargetId, D.Target, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Radius")), D.Radius, OutErrors);
			D.Notice = XWData::ParseIdCell(T, Row, TEXT("Notice"));
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Question.IsEmpty() || D.Notice.IsNone()) { OutErrors.Add(T.Where(Row) + TEXT(" missing Id, Question or Notice")); continue; }
			Out.Add(MoveTemp(D));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("TruthQuestions"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FTruthQuestionDef& D : Storage()) { D.Question = XWData::Text(TEXT("TruthQuestions"), D.Id.ToString(), TEXT("Question")); } });   // 切语言时重填显示文字（日语版 T-7）

	FString At(const FXWWorld& World, int32 Tile)
	{
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		return FString::Printf(TEXT("[%d, %d]"), O.Col, O.Row);
	}

	FString CivName(const FXWWorld& World, FCivilizationHandle H)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(H);
		return C ? C->Name : XWText::Str(TEXT("Truth.NoCiv"));
	}

	FString PersonName(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Name : FString(TEXT("?"));
	}

	FString Memories(const FXWWorld& World, FPersonHandle H, int32 Max)
	{
		const TArray<FModelMemory>* Mem = World.ModelMemory.Find(H);
		if (!Mem || Mem->Num() == 0) { return XWText::Str(TEXT("Truth.NoMemories")); }
		FString S;
		for (int32 I = Mem->Num() - 1, N = 0; I >= 0 && (Max <= 0 || N < Max); --I, ++N)
		{
			const FModelMemory& M = (*Mem)[I];
			S += XWText::Fmt(TEXT("Truth.MemoryTurn"), TEXT("Turn"), XWText::Int(M.Turn), TEXT("Did"), FText::FromString(M.Did));
			if (!M.Reason.IsEmpty()) { S += XWText::Fmt(TEXT("Truth.MemoryReason"), TEXT("Reason"), FText::FromString(M.Reason)); }
			if (!M.Monologue.IsEmpty()) { S += XWText::Fmt(TEXT("Truth.MemoryThought"), TEXT("Thought"), FText::FromString(M.Monologue)); }
			S += TEXT("\n");
		}
		return S;
	}

	// --- 那片土地下藏着什么 ---
	FString AnswerLand(const FXWWorld& World, int32 Center, int32 Radius)
	{
		if (!World.GetGrid().IsValidIndex(Center)) { return FString(); }
		TArray<int32> Tiles;
		World.GetGrid().GetSpiral(Center, Radius, Tiles);
		Tiles.Sort();
		FString Res, Treasure, Marvel;
		for (int32 Tile : Tiles)
		{
			const FTile& T = World.GetMap().GetTile(Tile);
			if (const FResourceDefinition* R = T.Resource.IsValid() ? XWResources::Find(T.Resource) : nullptr)
			{
				Res += XWText::Fmt(TEXT("Truth.LandResource"), TEXT("Tile"), FText::FromString(At(World, Tile)), TEXT("Resource"), FText::FromString(R->DisplayName), TEXT("Class"), FText::FromString(GetResourceClassName(R->Class)));
			}
			if (const FLandmarkDef* L = XWLandmarks::FindAt(World.GetMap(), Tile))
			{
				Marvel += XWText::Fmt(TEXT("Truth.LandMarvel"), TEXT("Tile"), FText::FromString(At(World, Tile)), TEXT("Name"), FText::FromString(L->DisplayName));
			}
		}
		for (const FTreasureSite& Site : World.TreasureSites)
		{
			if (Tiles.Contains(Site.Tile)) { Treasure += XWText::Fmt(TEXT("Truth.LandTreasure"), TEXT("Tile"), FText::FromString(At(World, Site.Tile)), TEXT("Kind"), FText::FromString(GetTreasureKindName(Site.Kind)), TEXT("Revealed"), FText::FromString(Site.bRevealed ? XWText::Str(TEXT("Truth.Revealed")) : FString())); }
		}
		return XWText::Fmt(TEXT("Truth.Land"), TEXT("Center"), FText::FromString(At(World, Center)), TEXT("Radius"), XWText::Int(Radius),
			TEXT("Resources"), FText::FromString(Res.IsEmpty() ? XWText::Str(TEXT("Truth.None")) : Res), TEXT("Treasures"), FText::FromString(Treasure.IsEmpty() ? XWText::Str(TEXT("Truth.None")) : Treasure), TEXT("Marvels"), FText::FromString(Marvel.IsEmpty() ? XWText::Str(TEXT("Truth.None")) : Marvel));
	}

	// --- 他是谁 ---
	FString AnswerWho(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return FString(); }
		FString S = XWText::Fmt(TEXT("Truth.WhoHead"), TEXT("Name"), FText::FromString(P->Name), TEXT("Civ"), FText::FromString(CivName(World, P->Civilization)),
			TEXT("Gender"), FText::FromString(GetGenderName(P->Gender)), TEXT("Age"), XWText::Int(P->Age), TEXT("Rank"), FText::FromString(GetSequenceRankName(P->Rank)), TEXT("Divinity"), XWText::Num(P->GetHeldDivinity(), 0), TEXT("Ceiling"), XWText::Num(P->GetDivinityCeiling(), 0), TEXT("Reason"), XWText::Num(P->ReasonCapacity, 0));
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			S += XWText::Fmt(TEXT("Truth.Attribute"), TEXT("Sep"), FText::FromString(A == 0 ? TEXT("") : TEXT(" · ")), TEXT("Name"), FText::FromString(GetAttributeName((EAttribute)A)), TEXT("Value"), XWText::Num(P->GetEffectiveAttribute((EAttribute)A), 0), TEXT("Growth"), XWText::Num(P->Attributes.Growth[A], 1));
		}
		S += XWText::Str(TEXT("Truth.Equipment"));
		for (int32 Slot = 0; Slot < FPerson::EquipSlotCount; ++Slot)
		{
			S += FString::Printf(TEXT("%s%s %s"), Slot == 0 ? TEXT("") : TEXT(" · "), GetEquipSlotName((EEquipSlot)Slot), P->EquipSlots[Slot].IsSet() ? *XWItems::Describe(World, P->EquipSlots[Slot]) : *XWText::Str(TEXT("Truth.Empty")));
		}
		S += XWText::Str(TEXT("Truth.Skills"));
		for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot)
		{
			const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(P->SkillSlots[Slot]);
			S += XWText::Fmt(TEXT("Truth.SkillSlot"), TEXT("Sep"), FText::FromString(Slot == 0 ? TEXT("") : TEXT(" · ")), TEXT("Slot"), XWText::Int(Slot + 1), TEXT("Skill"), FText::FromString(Def ? Def->Name : (P->SkillSlots[Slot].IsNone() ? XWText::Str(TEXT("Truth.Empty")) : P->SkillSlots[Slot].ToString())));
		}
		S += XWText::Str(TEXT("Truth.Experience"));
		TArray<FString> Exp;
		for (const FExperienceTotal& T : P->Experiences.Totals)
		{
			const FExperienceDef* Def = XWExperience::FindById(T.Kind);
			Exp.Add(FString::Printf(TEXT("%s × %d"), Def ? *Def->Name : *T.Kind.ToString(), T.Count));
		}
		S += Exp.Num() > 0 ? FString::Join(Exp, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("Truth.NoneYet"));
		S += XWText::Str(TEXT("Truth.AllMemories")) + Memories(World, H, 0);
		return S;
	}

	// --- 他们在打算什么 ---
	FString AnswerPlans(const FXWWorld& World, FCivilizationHandle CivH)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
		if (!Civ) { return FString(); }
		FString S = XWText::Fmt(TEXT("Truth.PlansHead"), TEXT("Civ"), FText::FromString(Civ->Name));
		TArray<FString> Dirs;
		for (FName D : Civ->Directions) { const XWAIRules::FDirectionDef* Def = XWAIRules::FindDirection(D); Dirs.Add(Def ? Def->Name : D.ToString()); }
		S += Dirs.Num() > 0 ? FString::Join(Dirs, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("Truth.NoDirection"));

		S += XWText::Str(TEXT("Truth.TowardOthers"));
		TArray<FCivilizationHandle> All;
		World.GetEntities().GetAllCivilizations(All);
		for (FCivilizationHandle O : All)
		{
			if (O == CivH || !World.GetEntities().FindCivilization(O)) { continue; }
			const float Opinion = XWDiplomacy::GetOpinion(World, CivH, O);
			S += XWText::Fmt(TEXT("Truth.Relation"), TEXT("Civ"), FText::FromString(CivName(World, O)), TEXT("State"), FText::FromString(GetDiplomaticStateName(XWRelations::GetState(World, CivH, O))), TEXT("Opinion"), XWText::Signed(Opinion, 0), TEXT("Level"), FText::FromString(XWDiplomacy::GetOpinionLevelName(World, Opinion)));
		}

		S += XWText::Str(TEXT("Truth.Away"));
		FString Jobs;
		for (FPersonHandle H : Civ->People)
		{
			const FPersonJob* J = World.PersonJobs.Find(H);
			if (!J) { continue; }
			FString What = GetPersonJobKindName(J->Kind);
			if (J->TargetCity.IsSet()) { if (const FCity* C = World.GetCities().Find(J->TargetCity)) { What += XWText::Fmt(TEXT("Truth.JobCity"), TEXT("City"), FText::FromString(C->Name)); } }
			else if (J->TargetTile != INDEX_NONE) { What += TEXT(" → ") + At(World, J->TargetTile); }
			if (J->Kind == EPersonJobKind::Trial) { if (const FLandmarkDef* L = XWLandmarks::Find(J->Id)) { What += XWText::Fmt(TEXT("CraftPanel.Quoted"), TEXT("Name"), FText::FromString(L->DisplayName)); } }
			Jobs += XWText::Fmt(TEXT("Truth.Line"), TEXT("Name"), FText::FromString(PersonName(World, H)), TEXT("What"), FText::FromString(What));
		}
		S += Jobs.IsEmpty() ? XWText::Str(TEXT("Truth.None")) : Jobs;

		S += XWText::Str(TEXT("Truth.Building"));
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivH, Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (!C) { continue; }
			S += XWText::Fmt(TEXT("Truth.Line"), TEXT("Name"), FText::FromString(C->Name), TEXT("What"), FText::FromString(C->ProductionQueue.Num() > 0
				? XWText::Fmt(TEXT("Truth.Producing"), TEXT("Item"), FText::FromString(C->ProductionQueue[0].Describe()), TEXT("Done"), XWText::Num(C->ProductionQueue[0].AccumulatedProduction, 0), TEXT("Cost"), XWText::Num(C->ProductionQueue[0].ProductionCost, 0))
				: XWText::Str(TEXT("Truth.NothingBuilt"))));
		}

		S += XWText::Str(TEXT("Truth.Researching"));
		for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
		{
			const FName Current = Civ->Progress.GetCurrentResearch((EProgressTree)T);
			const FProgressNode* Node = Current.IsNone() ? nullptr : World.GetTrees().FindNode(Current);
			S += XWText::Fmt(TEXT("Truth.ResearchTree"), TEXT("Sep"), FText::FromString(T == 0 ? TEXT("") : TEXT(" · ")), TEXT("Tree"), FText::FromString(GetProgressTreeName((EProgressTree)T)), TEXT("Node"), FText::FromString(Node ? Node->DisplayName : XWText::Str(TEXT("Truth.NotResearching"))));
		}
		const FPersonHandle King = World.GetKingOf(CivH);
		S += XWText::Str(TEXT("Truth.KingMemories")) + (King.IsSet() ? Memories(World, King, 3) : XWText::Str(TEXT("Truth.NoKing")));
		return S;
	}

	// --- 接下来会发生什么（两回合内，计时算得出来的） ---
	FString AnswerFuture(const FXWWorld& World)
	{
		constexpr int32 Horizon = 2;
		const int32 Turn = World.GetCurrentTurn();
		FString S;

		for (const FMonsterNest& Nest : World.MonsterNests)
		{
			if (!Nest.bRaiding || Nest.LastSpawnTurn == INDEX_NONE) { continue; }
			const int32 Left = FMath::Max(1, World.MonsterParams.RaidSpawnInterval) - (Turn - Nest.LastSpawnTurn);
			if (Left <= Horizon) { S += XWText::Fmt(TEXT("Truth.FutureNest"), TEXT("Tile"), FText::FromString(At(World, Nest.Tile)), TEXT("Turns"), XWText::Int(FMath::Max(1, Left))); }
		}

		{
			const float Threshold = FMath::Max(World.ClamorParams.Threshold, KINDA_SMALL_NUMBER);
			const float Speed = World.OuterGodParams.BaseApproachPerTurn * (1.0f + World.OuterGodParams.ClamorApproachScale * FMath::Max(0.0f, World.Clamor.GetLevel() / Threshold));
			TArray<FGodHandle> Gods;
			World.GetGods().GetAllGods(Gods);
			for (FGodHandle G : Gods)
			{
				const FGod* God = World.GetGods().Find(G);
				if (!God || God->Presence != EGodPresence::Beyond || !God->IsAlive() || Speed <= 0.0f) { continue; }
				const int32 Left = FMath::Max(1, FMath::CeilToInt((God->GetPantheonDistance() - World.OuterGodParams.ArrivalDistance) / Speed));
				if (Left <= Horizon) { S += XWText::Fmt(TEXT("Truth.FutureGod"), TEXT("God"), FText::FromString(God->Name), TEXT("Turns"), XWText::Int(Left)); }
			}
		}

		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (!P.IsOnMap() || !P.IsIncapacitated() || P.DownedTurn == INDEX_NONE || P.IsMonster()) { return; }
			const int32 Left = FMath::Max(1, World.CombatParams.DownedDeathTurns) - (Turn - P.DownedTurn);
			if (Left <= Horizon) { S += XWText::Fmt(TEXT("Truth.FutureDowned"), TEXT("Name"), FText::FromString(P.Name), TEXT("Civ"), FText::FromString(CivName(World, P.Civilization)), TEXT("Turns"), XWText::Int(FMath::Max(0, Left))); }
		});

		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (!C) { continue; }
			if (C->ProductionQueue.Num() > 0 && C->ProductionQueue[0].Type == EProductionItemType::Wonder)
			{
				const float Production = World.ComputeCityYields(H).Get(EYieldType::Production);
				const int32 Left = Production > 0.0f ? FMath::Max(1, FMath::CeilToInt(C->ProductionQueue[0].GetRemaining() / Production)) : 999;
				if (Left <= Horizon) { S += XWText::Fmt(TEXT("Truth.FutureWonder"), TEXT("City"), FText::FromString(C->Name), TEXT("Item"), FText::FromString(C->ProductionQueue[0].Describe()), TEXT("Turns"), XWText::Int(Left)); }
			}
			if (C->UnrestTurn != INDEX_NONE && !World.IsPlayerControlled(C->Civilization))
			{
				const int32 Left = FMath::Max(1, World.FaithParams.UnrestTurns) - (Turn - C->UnrestTurn);
				if (Left <= Horizon) { S += XWText::Fmt(TEXT("Truth.FutureUnrest"), TEXT("City"), FText::FromString(C->Name), TEXT("Turns"), XWText::Int(FMath::Max(0, Left))); }
			}
		}

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle CivH : Civs)
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
			if (!Civ) { continue; }
			const FYields PerTurn = World.ComputeCivilizationYields(CivH);
			for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
			{
				const EProgressTree Tree = (EProgressTree)T;
				const FName Current = Civ->Progress.GetCurrentResearch(Tree);
				const FProgressNode* Node = Current.IsNone() ? nullptr : World.GetTrees().FindNode(Current);
				if (!Node) { continue; }
				const float Left = FMath::Max(0.0f, XWProgress::GetEffectiveCost(*Node, Civ->Progress, World.ProgressParams, (int32)XWEra::GetEra(World)) - Civ->Progress.GetInvested(Current));
				const float Fuel = PerTurn.Get(Tree == EProgressTree::Technology ? EYieldType::Science : Tree == EProgressTree::Civic ? EYieldType::Culture : EYieldType::Divinity);
				const int32 Turns = Fuel > 0.0f ? FMath::Max(1, FMath::CeilToInt(Left / Fuel)) : 999;
				if (Turns <= Horizon) { S += XWText::Fmt(TEXT("Truth.FutureResearch"), TEXT("Civ"), FText::FromString(Civ->Name), TEXT("Turns"), XWText::Int(Turns), TEXT("Node"), FText::FromString(Node->DisplayName)); }
			}
		}
		return S.IsEmpty() ? XWText::Str(TEXT("Truth.FutureNothing")) : XWText::Str(TEXT("Truth.FutureHead")) + S;
	}
}

const TArray<FTruthQuestionDef>& GetQuestions()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("TruthQuestions"), Errors);
	}
	return Storage();
}

const FTruthQuestionDef* FindQuestion(FName Id)
{
	return GetQuestions().FindByPredicate([Id](const FTruthQuestionDef& Q) { return Q.Id == Id; });
}

FString Answer(const FXWWorld& World, FCivilizationHandle Asker, FName QuestionId, int32 Tile, FPersonHandle Person, FCityHandle City, FCivilizationHandle Civ)
{
	(void)Asker;
	const FTruthQuestionDef* Q = FindQuestion(QuestionId);
	if (!Q) { return FString(); }
	static const FName Land(TEXT("Truth.Land")), Who(TEXT("Truth.Who")), Plans(TEXT("Truth.Plans")), Future(TEXT("Truth.Future"));
	if (Q->Id == Land) { return AnswerLand(World, Tile, Q->Radius); }
	if (Q->Id == Who)
	{
		if (!Person.IsSet() && City.IsSet()) { if (const FCity* C = World.GetCities().Find(City)) { Person = XWGovernor::GetGovernor(World, *C); } }   // 点别国的城 = 那座城的城主
		return AnswerWho(World, Person);
	}
	if (Q->Id == Plans)
	{
		if (!Civ.IsSet() && City.IsSet()) { if (const FCity* C = World.GetCities().Find(City)) { Civ = C->Civilization; } }
		return AnswerPlans(World, Civ);
	}
	if (Q->Id == Future) { return AnswerFuture(World); }
	return FString();
}

} // namespace XWTruth
