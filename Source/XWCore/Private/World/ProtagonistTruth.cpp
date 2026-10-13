// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProtagonistTruth.h"

#include "Core/XWData.h"
#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTypes.h"
#include "World/AIRules.h"
#include "World/Diplomacy.h"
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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Question"), TEXT("Target"), TEXT("Radius"), TEXT("Notice") };
		TArray<FTruthQuestionDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FTruthQuestionDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Question = T.Get(Row, T.FindColumn(TEXT("Question")));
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

	FString At(const FXWWorld& World, int32 Tile)
	{
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		return FString::Printf(TEXT("[%d, %d]"), O.Col, O.Row);
	}

	FString CivName(const FXWWorld& World, FCivilizationHandle H)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(H);
		return C ? C->Name : FString(TEXT("无文明"));
	}

	FString PersonName(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Name : FString(TEXT("?"));
	}

	FString Memories(const FXWWorld& World, FPersonHandle H, int32 Max)
	{
		const TArray<FModelMemory>* Mem = World.ModelMemory.Find(H);
		if (!Mem || Mem->Num() == 0) { return TEXT("  他只按规矩行事，没有心声\n"); }
		FString S;
		for (int32 I = Mem->Num() - 1, N = 0; I >= 0 && (Max <= 0 || N < Max); --I, ++N)
		{
			const FModelMemory& M = (*Mem)[I];
			S += FString::Printf(TEXT("  第 %d 回合：%s"), M.Turn, *M.Did);
			if (!M.Reason.IsEmpty()) { S += TEXT("。理由：") + M.Reason; }
			if (!M.Monologue.IsEmpty()) { S += TEXT("。心里想：「") + M.Monologue + TEXT("」"); }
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
				Res += FString::Printf(TEXT("  %s %s（%s）\n"), *At(World, Tile), *R->DisplayName, GetResourceClassName(R->Class));
			}
			if (const FLandmarkDef* L = XWLandmarks::FindAt(World.GetMap(), Tile))
			{
				Marvel += FString::Printf(TEXT("  %s 神迹「%s」\n"), *At(World, Tile), *L->DisplayName);
			}
		}
		for (const FTreasureSite& Site : World.TreasureSites)
		{
			if (Tiles.Contains(Site.Tile)) { Treasure += FString::Printf(TEXT("  %s %s%s\n"), *At(World, Site.Tile), GetTreasureKindName(Site.Kind), Site.bRevealed ? TEXT("（已揭晓）") : TEXT("")); }
		}
		return FString::Printf(TEXT("以 %s 为中心、半径 %d 格：\n\n资源：\n%s\n藏宝点：\n%s\n神迹：\n%s"), *At(World, Center), Radius,
			Res.IsEmpty() ? TEXT("  没有\n") : *Res, Treasure.IsEmpty() ? TEXT("  没有\n") : *Treasure, Marvel.IsEmpty() ? TEXT("  没有\n") : *Marvel);
	}

	// --- 他是谁 ---
	FString AnswerWho(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return FString(); }
		FString S = FString::Printf(TEXT("「%s」· %s · %s · %d 岁 · %s\n神性 %.0f / %.0f · 理性容量 %.0f\n\n四维："), *P->Name, *CivName(World, P->Civilization),
			GetGenderName(P->Gender), P->Age, GetSequenceRankName(P->Rank), P->GetHeldDivinity(), P->GetDivinityCeiling(), P->ReasonCapacity);
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			S += FString::Printf(TEXT("%s%s %.0f（成长 %.1f）"), A == 0 ? TEXT("") : TEXT(" · "), GetAttributeName((EAttribute)A), P->GetEffectiveAttribute((EAttribute)A), P->Attributes.Growth[A]);
		}
		S += TEXT("\n装备：");
		for (int32 Slot = 0; Slot < FPerson::EquipSlotCount; ++Slot)
		{
			S += FString::Printf(TEXT("%s%s %s"), Slot == 0 ? TEXT("") : TEXT(" · "), GetEquipSlotName((EEquipSlot)Slot), P->EquipSlots[Slot].IsSet() ? *XWItems::Describe(World, P->EquipSlots[Slot]) : TEXT("空"));
		}
		S += TEXT("\n术式：");
		for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot)
		{
			const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(P->SkillSlots[Slot]);
			S += FString::Printf(TEXT("%s槽 %d %s"), Slot == 0 ? TEXT("") : TEXT(" · "), Slot + 1, Def ? *Def->Name : (P->SkillSlots[Slot].IsNone() ? TEXT("空") : *P->SkillSlots[Slot].ToString()));
		}
		S += TEXT("\n经历：");
		TArray<FString> Exp;
		for (const FExperienceTotal& T : P->Experiences.Totals)
		{
			const FExperienceDef* Def = XWExperience::FindById(T.Kind);
			Exp.Add(FString::Printf(TEXT("%s × %d"), Def ? *Def->Name : *T.Kind.ToString(), T.Count));
		}
		S += Exp.Num() > 0 ? FString::Join(Exp, TEXT("、")) : FString(TEXT("还没有"));
		S += TEXT("\n\n全部心声：\n") + Memories(World, H, 0);
		return S;
	}

	// --- 他们在打算什么 ---
	FString AnswerPlans(const FXWWorld& World, FCivilizationHandle CivH)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
		if (!Civ) { return FString(); }
		FString S = FString::Printf(TEXT("「%s」\n\n方针："), *Civ->Name);
		TArray<FString> Dirs;
		for (FName D : Civ->Directions) { const XWAIRules::FDirectionDef* Def = XWAIRules::FindDirection(D); Dirs.Add(Def ? Def->Name : D.ToString()); }
		S += Dirs.Num() > 0 ? FString::Join(Dirs, TEXT("、")) : FString(TEXT("没定方针"));

		S += TEXT("\n\n对各国：\n");
		TArray<FCivilizationHandle> All;
		World.GetEntities().GetAllCivilizations(All);
		for (FCivilizationHandle O : All)
		{
			if (O == CivH || !World.GetEntities().FindCivilization(O)) { continue; }
			const float Opinion = XWDiplomacy::GetOpinion(World, CivH, O);
			S += FString::Printf(TEXT("  「%s」%s · 关系值 %+.0f（%s）\n"), *CivName(World, O), GetDiplomaticStateName(XWDiplomacy::GetState(World, CivH, O)), Opinion, XWDiplomacy::GetOpinionLevelName(World, Opinion));
		}

		S += TEXT("\n派在外面的人：\n");
		FString Jobs;
		for (FPersonHandle H : Civ->People)
		{
			const FPersonJob* J = World.PersonJobs.Find(H);
			if (!J) { continue; }
			FString What = GetPersonJobKindName(J->Kind);
			if (J->TargetCity.IsSet()) { if (const FCity* C = World.GetCities().Find(J->TargetCity)) { What += FString::Printf(TEXT(" →「%s」"), *C->Name); } }
			else if (J->TargetTile != INDEX_NONE) { What += TEXT(" → ") + At(World, J->TargetTile); }
			if (J->Kind == EPersonJobKind::Trial) { if (const FLandmarkDef* L = XWLandmarks::Find(J->Id)) { What += FString::Printf(TEXT("「%s」"), *L->DisplayName); } }
			Jobs += FString::Printf(TEXT("  「%s」%s\n"), *PersonName(World, H), *What);
		}
		S += Jobs.IsEmpty() ? FString(TEXT("  没有\n")) : Jobs;

		S += TEXT("\n各城在造：\n");
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivH, Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (!C) { continue; }
			S += FString::Printf(TEXT("  「%s」%s\n"), *C->Name, C->ProductionQueue.Num() > 0
				? *FString::Printf(TEXT("%s（%.0f / %.0f）"), *C->ProductionQueue[0].Describe(), C->ProductionQueue[0].AccumulatedProduction, C->ProductionQueue[0].ProductionCost)
				: TEXT("什么都没造"));
		}

		S += TEXT("\n在研究：");
		for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
		{
			const FName Current = Civ->Progress.GetCurrentResearch((EProgressTree)T);
			const FProgressNode* Node = Current.IsNone() ? nullptr : World.GetTrees().FindNode(Current);
			S += FString::Printf(TEXT("%s%s：%s"), T == 0 ? TEXT("") : TEXT(" · "), GetProgressTreeName((EProgressTree)T), Node ? *Node->DisplayName : TEXT("没在研究"));
		}
		const FPersonHandle King = XWDiplomacy::GetKing(World, CivH);
		S += TEXT("\n\n王的心声：\n") + (King.IsSet() ? Memories(World, King, 3) : FString(TEXT("  王空缺\n")));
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
			if (Left <= Horizon) { S += FString::Printf(TEXT("  %s 的巢穴 %d 回合内要放怪\n"), *At(World, Nest.Tile), FMath::Max(1, Left)); }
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
				if (Left <= Horizon) { S += FString::Printf(TEXT("  外神「%s」约 %d 回合后降临\n"), *God->Name, Left); }
			}
		}

		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (!P.IsOnMap() || !P.IsIncapacitated() || P.DownedTurn == INDEX_NONE || P.IsMonster()) { return; }
			const int32 Left = FMath::Max(1, World.CombatParams.DownedDeathTurns) - (Turn - P.DownedTurn);
			if (Left <= Horizon) { S += FString::Printf(TEXT("  「%s」（%s）倒下了，%d 回合内没人救就会死\n"), *P.Name, *CivName(World, P.Civilization), FMath::Max(0, Left)); }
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
				if (Left <= Horizon) { S += FString::Printf(TEXT("  「%s」的%s约 %d 回合建成\n"), *C->Name, *C->ProductionQueue[0].Describe(), Left); }
			}
			if (C->UnrestTurn != INDEX_NONE && !World.IsPlayerControlled(C->Civilization))
			{
				const int32 Left = FMath::Max(1, World.FaithParams.UnrestTurns) - (Turn - C->UnrestTurn);
				if (Left <= Horizon) { S += FString::Printf(TEXT("  「%s」信仰动荡 %d 回合后到期，没人下令就按迁徙易主\n"), *C->Name, FMath::Max(0, Left)); }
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
				const float Left = FMath::Max(0.0f, XWProgress::GetEffectiveCost(*Node, Civ->Progress, World.ProgressParams, World.GetWorldEra()) - Civ->Progress.GetInvested(Current));
				const float Fuel = PerTurn.Get(Tree == EProgressTree::Technology ? EYieldType::Science : Tree == EProgressTree::Civic ? EYieldType::Culture : EYieldType::Divinity);
				const int32 Turns = Fuel > 0.0f ? FMath::Max(1, FMath::CeilToInt(Left / Fuel)) : 999;
				if (Turns <= Horizon) { S += FString::Printf(TEXT("  「%s」约 %d 回合研究完「%s」\n"), *Civ->Name, Turns, *Node->DisplayName); }
			}
		}
		return S.IsEmpty() ? FString(TEXT("接下来两回合，看不出有什么大事")) : TEXT("接下来两回合：\n") + S;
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
		if (!Person.IsSet() && City.IsSet()) { if (const FCity* C = World.GetCities().Find(City)) { Person = C->Governor; } }   // 点别国的城 = 那座城的城主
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
