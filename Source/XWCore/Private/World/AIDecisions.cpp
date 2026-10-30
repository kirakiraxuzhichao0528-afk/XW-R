// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIDecisions.h"
#include "Entity/SequenceTable.h"
#include "World/Items.h"
#include "World/Gaze.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Progress/StarDraw.h"
#include "World/AIRules.h"
#include "World/AIUtility.h"
#include "World/Aging.h"
#include "World/Commands.h"
#include "World/Edicts.h"
#include "World/GodSpecials.h"
#include "World/ImprovementTypes.h"
#include "World/Interests.h"
#include "World/Monsters.h"
#include "World/Network.h"
#include "World/Observation.h"
#include "World/Policies.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

namespace
{
	const FName DirectionDecision(TEXT("King.Direction"));
	const FName ResearchDecision(TEXT("King.Research"));
	const FName GoalDecision(TEXT("Person.Goal"));

	float DecisionThreshold(const TCHAR* Key) { return XWAIRules::GetThreshold(Key); }
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 王树跑到效用选择节点时的局面：King.* 的候选从这里读（单线程，进出各设一次） */
	const FCivObservation*& KingObs() { static const FCivObservation* P = nullptr; return P; }
	const FCivilization*& KingCiv() { static const FCivilization* P = nullptr; return P; }

	// --- 方针的风味（AI/DirectionFlavors.csv） --------------------------------------

	struct FFlavor
	{
		FName Direction;
		float Base = 0.0f;
		TArray<TPair<ETendency, float>> Tendencies;
		TArray<TPair<FName, float>> Desires;
		TArray<TPair<FName, float>> Situations;
		EYieldType Yield = EYieldType::Num;
	};

	TArray<FFlavor>& Flavors() { static TArray<FFlavor> L; return L; }
	bool& FlavorsLoaded() { static bool b = false; return b; }

	const TCHAR* const SituationIds[] = { TEXT("FewCities"), TEXT("ScienceLow"), TEXT("Faithless"), TEXT("TreasuryLow"), TEXT("Threat"), TEXT("Unrest"), TEXT("KingFaith") };

	bool ParsePairs(const FString& Text, TArray<TPair<FString, float>>& Out)
	{
		TArray<FString> Items;
		Text.ParseIntoArray(Items, TEXT("|"));
		for (FString& I : Items)
		{
			FString Name, Value;
			if (!I.TrimStartAndEnd().Split(TEXT(" "), &Name, &Value)) { return false; }
			Out.Emplace(Name.TrimStartAndEnd(), FCString::Atof(*Value.TrimStartAndEnd()));
		}
		return true;
	}

	void LoadFlavors(TArray<FString>& OutErrors)
	{
		TArray<FFlavor> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("AI/DirectionFlavors.csv"), { TEXT("Direction"), TEXT("Base"), TEXT("Tendencies"), TEXT("Desires"), TEXT("Situations"), TEXT("Yield") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FFlavor F;
				F.Direction = FName(*T.Get(Row, T.FindColumn(TEXT("Direction"))));
				if (!XWAIRules::FindDirection(F.Direction)) { OutErrors.Add(T.Where(Row, TEXT("Direction")) + TEXT(" is not a direction: ") + F.Direction.ToString()); continue; }
				XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Base")), F.Base, OutErrors);
				TArray<TPair<FString, float>> Pairs;
				if (!ParsePairs(T.Get(Row, T.FindColumn(TEXT("Tendencies"))), Pairs)) { OutErrors.Add(T.Where(Row, TEXT("Tendencies")) + TEXT(" must be \"<Tendency> <weight> | ...\"")); }
				for (const TPair<FString, float>& P : Pairs)
				{
					ETendency K = ETendency::Num;
					if (!XWData::FindEnumByName(P.Key, &GetTendencyId, K)) { OutErrors.Add(T.Where(Row, TEXT("Tendencies")) + TEXT(" unknown tendency: ") + P.Key); continue; }
					F.Tendencies.Emplace(K, P.Value);
				}
				Pairs.Reset();
				if (!ParsePairs(T.Get(Row, T.FindColumn(TEXT("Desires"))), Pairs)) { OutErrors.Add(T.Where(Row, TEXT("Desires")) + TEXT(" must be \"<Desire.Id> <weight> | ...\"")); }
				for (const TPair<FString, float>& P : Pairs)
				{
					if (XWInterests::Find(FName(*P.Key)) == INDEX_NONE) { OutErrors.Add(T.Where(Row, TEXT("Desires")) + TEXT(" unknown interest: ") + P.Key); continue; }
					F.Desires.Emplace(FName(*P.Key), P.Value);
				}
				Pairs.Reset();
				if (!ParsePairs(T.Get(Row, T.FindColumn(TEXT("Situations"))), Pairs)) { OutErrors.Add(T.Where(Row, TEXT("Situations")) + TEXT(" must be \"<Situation> <weight> | ...\"")); }
				for (const TPair<FString, float>& P : Pairs)
				{
					bool bKnown = false;
					for (const TCHAR* S : SituationIds) { bKnown |= P.Key == S; }
					if (!bKnown) { OutErrors.Add(T.Where(Row, TEXT("Situations")) + TEXT(" unknown situation: ") + P.Key); continue; }
					F.Situations.Emplace(FName(*P.Key), P.Value);
				}
				XWData::ParseEnumCell(T, Row, TEXT("Yield"), &GetYieldId, F.Yield, OutErrors);
				Out.Add(MoveTemp(F));
			}
		}
		Flavors() = MoveTemp(Out);
		FlavorsLoaded() = true;
	}

	FXWDataTableRegistrar GFlavors(TEXT("AIDecisions"), [](TArray<FString>& OutErrors) { LoadFlavors(OutErrors); });

	const TArray<FFlavor>& GetFlavors()
	{
		if (!FlavorsLoaded())
		{
			TArray<FString> Errors;
			LoadFlavors(Errors);
			XWData::LogErrors(TEXT("AIDecisions"), Errors);
		}
		return Flavors();
	}

	// --- 局面（王看到的，0 ~ 1） ---------------------------------------------------

	float Situation(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, FName Id)
	{
		if (Id == TEXT("FewCities")) { const int32 N = Obs.Cities.Num(); return N <= 1 ? 1.0f : N == 2 ? DecisionThreshold(TEXT("AimFewCitiesTwo")) : N <= DecisionThreshold(TEXT("AimFewCitiesUpTo")) ? DecisionThreshold(TEXT("AimFewCitiesSome")) : 0.0f; }
		if (Id == TEXT("ScienceLow"))
		{
			float Total = 0.0f;
			for (float V : Obs.Yields.Values) { Total += FMath::Max(0.0f, V); }
			return Total > 0.0f ? FMath::Clamp(1.0f - Obs.Yields.Get(EYieldType::Science) / Total * DecisionThreshold(TEXT("AimScienceShareScale")), 0.0f, 1.0f) : 0.0f;   // 科技占产出不到 1/8 才算偏低
		}
		if (Id == TEXT("Faithless"))
		{
			int32 All = 0, Without = 0;
			World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P) { if (!P.IsMonster() && P.Civilization == Obs.Civ) { ++All; Without += P.MainGod.IsSet() ? 0 : 1; } });
			return All > 0 ? (float)Without / All : 0.0f;
		}
		if (Id == TEXT("TreasuryLow")) { return FMath::Clamp(1.0f - Obs.Treasury.Get(EYieldType::Gold) / DecisionThreshold(TEXT("AimTreasuryLowGold")), 0.0f, 1.0f); }
		if (Id == TEXT("Threat"))
		{
			int32 Wars = 0;
			for (const FObservedCiv& O : Obs.Others) { Wars += O.State == (uint8)EDiplomaticState::War ? 1 : 0; }
			int32 Nests = 0;
			for (const FMonsterNest& N : World.MonsterNests)
			{
				for (const FCitySummary& C : Obs.Cities)
				{
					if (const FCity* City = World.GetCities().Find(C.Handle); City && World.GetGrid().GetDistance(N.Tile, City->CenterTile) <= 8) { ++Nests; break; }
				}
			}
			return FMath::Clamp(Wars * DecisionThreshold(TEXT("AimThreatPerWar")) + Nests * DecisionThreshold(TEXT("AimThreatPerNest")), 0.0f, 1.0f);
		}
		if (Id == TEXT("Unrest"))
		{
			int32 N = 0;
			for (const FCitySummary& C : Obs.Cities) { N += C.bUnrest ? 1 : 0; }
			return Obs.Cities.Num() > 0 ? (float)N / Obs.Cities.Num() : 0.0f;
		}
		if (Id == TEXT("KingFaith")) { return Civ.PrimaryGod.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Obs.Issuer), TEXT("Faith"), FNetNode::Of(Civ.PrimaryGod)) / 100.0f : 0.0f; }
		return 0.0f;
	}

	/** 主神爱不爱这种关系变化（1 / 0；神 → 兴趣「所爱」；L9c 起神所爱是关系变化，权重按变化量定、不在 0 ~ 1，这里只看爱不爱） */
	float GodDesire(const FXWWorld& World, const FCivilization& Civ, FName Desire)
	{
		const int32 Index = XWInterests::Find(Desire);
		return Civ.PrimaryGod.IsSet() && Index != INDEX_NONE && XWNetwork::Get(World, FNetNode::Of(Civ.PrimaryGod), TEXT("Desire"), FNetNode::OfInterest(Index)) > 0.0f ? 1.0f : 0.0f;
	}

	// --- King.Direction：每条方针一个候选 -------------------------------------------

	void DirectionCandidate(const FXWWorld& World, FPersonHandle King, FName Option, TArray<FAICandidate>& Out)
	{
		const FCivObservation* Obs = KingObs();
		const FCivilization* Civ = KingCiv();
		if (!Obs || !Civ) { return; }
		const FName DirectionId(*(FString(TEXT("Direction.")) + Option.ToString()));
		const FFlavor* F = GetFlavors().FindByPredicate([&DirectionId](const FFlavor& X) { return X.Direction == DirectionId; });
		const FXWCommand* Cmd = Obs->Actions.FindByPredicate([&DirectionId](const FXWCommand& C) { return C.Verb == ECommandVerb::SetDirection && C.Ids.Num() == 1 && C.Ids[0] == DirectionId; });
		if (!F || !Cmd) { return; }   // 这条方针现在立不了（没解锁、槽满……）
		FAICandidate C;
		C.Id = DirectionId;
		float Score = F->Base;
		for (const TPair<ETendency, float>& T : F->Tendencies) { const float V = XWAIUtility::GetTendency(World, King, T.Key) / 100.0f; Score += T.Value * V; C.Inputs.Add(FName(GetTendencyId(T.Key)), V); }
		for (const TPair<FName, float>& D : F->Desires) { const float V = GodDesire(World, *Civ, D.Key); Score += D.Value * V; C.Inputs.Add(D.Key, V); }
		for (const TPair<FName, float>& S : F->Situations) { const float V = Situation(World, *Obs, *Civ, S.Key); Score += S.Value * V; C.Inputs.Add(S.Key, V); }
		// 别国在走同一条、那一项又比我高：每有一国 × (1 − DirectionRivalCut)（文明 5 大战略的错开）
		if (F->Yield != EYieldType::Num)
		{
			const float Mine = Obs->Yields.Get(F->Yield);
			for (const FObservedCiv& O : Obs->Others)
			{
				TArray<FName> Theirs;
				XWPolicies::GetDirections(World, O.Handle, Theirs);
				if (Theirs.Contains(DirectionId) && World.ComputeCivilizationYields(O.Handle).Get(F->Yield) > Mine) { Score *= 1.0f - DecisionThreshold(TEXT("DirectionRivalCut")); }
			}
		}
		C.Weight = FMath::Max(0.01f, Score);
		C.bCurrent = Obs->Directions.Contains(DirectionId);
		C.Label = XWAIRules::FindDirection(DirectionId) ? XWAIRules::FindDirection(DirectionId)->Name : DirectionId.ToString();
		C.Commands.Add(*Cmd);
		Out.Add(MoveTemp(C));
	}

	FXWAIOptionRegistrar GDirFood(TEXT("King.Direction"), TEXT("Food"), &DirectionCandidate);
	FXWAIOptionRegistrar GDirScience(TEXT("King.Direction"), TEXT("Science"), &DirectionCandidate);
	FXWAIOptionRegistrar GDirFaith(TEXT("King.Direction"), TEXT("Faith"), &DirectionCandidate);
	FXWAIOptionRegistrar GDirGold(TEXT("King.Direction"), TEXT("Gold"), &DirectionCandidate);
	FXWAIOptionRegistrar GDirMilitary(TEXT("King.Direction"), TEXT("Military"), &DirectionCandidate);
	FXWAIOptionRegistrar GDirCulture(TEXT("King.Direction"), TEXT("Culture"), &DirectionCandidate);

	bool RunDirection(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		if (!XWAIUtility::IsDue(World, Obs.Issuer, DirectionDecision)) { return false; }
		// 立着的方针不到最短年限、王也没换人：不重想
		for (const FPolicyHold& H : Civ.Regimes.Policies)
		{
			if (!Obs.Directions.Contains(H.Id)) { continue; }
			const FCivEdictState* E = World.Edicts.Civs.Find(Obs.Civ);
			const bool bNewKing = E && E->ReignStartTurn > H.Turn;
			if (!bNewKing && World.GetCurrentTurn() - H.Turn < FMath::RoundToInt(DecisionThreshold(TEXT("DirectionMinYears")) * TurnsPerYear(World))) { return false; }
		}
		FAIScored Picked;
		if (!XWAIUtility::PickBest(World, Obs.Issuer, DirectionDecision, Picked) || Picked.Candidate.bCurrent) { return false; }   // 不抽签取最高（用户定 1 甲：几年的大方向不靠运气换）
		for (FXWCommand C : Picked.Candidate.Commands)
		{
			C.Reason = XWText::Fmt(TEXT("Rule.Why.Direction"), TEXT("Direction"), FText::FromString(Picked.Candidate.Label));
			Out.Add(C);
		}
		return Out.Num() > 0;
	}

	// --- King.Research：星的分（原研究叶子的算法搬来，L8c4） -----------------------

	float StarScore(const FXWWorld& World, FCivilizationHandle CivHandle, const FCivilization& Civ, const FProgressNode& Node, FString* OutWhy = nullptr, float* OutCost = nullptr)
	{
		// 解锁标签展开成带这个标签的区域、建筑、改良，各按自己的种类估分；别的神的特色、别的途径的构筑神迹本国用不上，不算（L2a）
		auto ForThisCiv = [&World, CivHandle, &Civ](const FProgressUnlock& U)
		{
			switch (U.Type)
			{
			case EUnlockType::Building:    return XWGodSpecials::IsBuildingAvailable(World, CivHandle, U.Id);
			case EUnlockType::Improvement: return XWImprovements::IsAvailableTo(U.Id, Civ.Pathway);
			case EUnlockType::Wonder:      { const FWonderDef* W = XWWonder::Find(U.Id); return W && W->Pathway == Civ.Pathway; }
			default:                       return true;
			}
		};
		TArray<FProgressUnlock> Unlocks;
		for (const FProgressUnlock& U : Node.Unlocks)
		{
			if (U.Type != EUnlockType::Tag) { if (ForThisCiv(U)) { Unlocks.Add(U); } continue; }
			TArray<FProgressUnlock> Tagged;
			XWProgress::GetTaggedContent(U.Id, Tagged);
			for (const FProgressUnlock& T : Tagged) { if (ForThisCiv(T)) { Unlocks.Add(T); } }
		}
		float Value = 0.0f;
		for (const FProgressUnlock& U : Unlocks)
		{
			const float W = XWAIRules::GetWeight(TEXT("ResearchUnlock"), FName(GetUnlockTypeId(U.Type)), 0.0f, &Civ) + XWAIRules::GetWeight(TEXT("ResearchBonus"), U.Id, 0.0f, &Civ);
			Value += W;
			if (OutWhy && W > 0.0f) { *OutWhy += FString::Printf(TEXT(" %s %s"), GetUnlockTypeName(U.Type), *U.Id.ToString()); }
		}
		for (const FModifierEntry& E : Node.Effects)   // 星的效果（L2a-3）：每条按 ResearchEffect 估分，没写的用 Default
		{
			const float W = XWAIRules::GetWeight(TEXT("ResearchEffect"), E.Effect, XWAIRules::GetWeight(TEXT("ResearchEffect"), TEXT("Default"), 0.0f, &Civ), &Civ);
			Value += W;
			if (OutWhy && W > 0.0f) { *OutWhy += FString::Printf(TEXT(" %s"), *E.Effect.ToString()); }
		}
		const float Cost = FMath::Max(1.0f, XWStarDraw::GetCost(World, CivHandle, Node));
		if (OutCost) { *OutCost = Cost; }
		return Value / Cost;
	}

	/** 「这一手」里每颗能研的星一个候选（`Slot` = 星河） */
	void StarCandidate(const FXWWorld& World, FPersonHandle, FName, TArray<FAICandidate>& Out)
	{
		const FCivObservation* Obs = KingObs();
		const FCivilization* Civ = KingCiv();
		if (!Obs || !Civ) { return; }
		for (const FXWCommand& Cmd : Obs->Actions)
		{
			if (Cmd.Verb != ECommandVerb::SetResearch) { continue; }
			const FProgressNode* Node = World.GetTrees().FindNode(Cmd.Id);
			if (!Node) { continue; }
			FAICandidate C;
			C.Id = Cmd.Id;
			C.Tile = (int32)Node->Tree;   // 借 Tile 记星河，过滤用
			FString Why;
			float Cost = 0.0f;
			C.Weight = FMath::Max(0.0f, StarScore(World, Obs->Civ, *Civ, *Node, &Why, &Cost));
			C.Inputs.Add(TEXT("Cost"), Cost);
			C.Label = Why;
			C.Commands.Add(Cmd);
			C.Commands.Last().Reason = XWText::Fmt(TEXT("Rule.Why.Research"), TEXT("Unlocks"), FText::FromString(Why.IsEmpty() ? XWText::Str(TEXT("Rule.Why.NothingUnlocked")) : Why), TEXT("Cost"), XWText::Num(Cost));
			Out.Add(MoveTemp(C));
		}
	}

	FXWAIOptionRegistrar GStar(TEXT("King.Research"), TEXT("Star"), &StarCandidate);

	bool RunResearch(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const int32 Before = Out.Num();
		for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
		{
			// ① 星座志向：年头（或还没定）按现在的权重挑这个星座里没研的星分加起来最高的；现任 × 惯性
			if (XWAging::IsNewYear(World) || Civ.Progress.Direction[Tree].IsNone())
			{
				FName Best = NAME_None;
				float BestSum = 0.0f;
				for (const FProgressConstellation& K : World.GetTrees().GetConstellations())
				{
					if ((int32)K.Tree != Tree) { continue; }
					float Sum = 0.0f;
					for (const FProgressNode& N : World.GetTrees().GetAllNodes())
					{
						if (N.Constellation == K.Id && !Civ.Progress.HasResearched(N.Id)) { Sum += StarScore(World, Obs.Civ, Civ, N); }
					}
					if (K.Id == Civ.Progress.Direction[Tree]) { Sum *= DecisionThreshold(TEXT("InertiaBonus")); }
					if (Sum > BestSum) { Best = K.Id; BestSum = Sum; }
				}
				if (!Best.IsNone() && Best != Civ.Progress.Direction[Tree])
				{
					FXWCommand C;
					C.Verb = ECommandVerb::SetStarDirection;
					C.Issuer = Obs.Issuer;
					C.Id = Best;
					C.Slot = Tree;
					const FProgressConstellation* K = World.GetTrees().FindConstellation(Best);
					C.Reason = XWText::Fmt(TEXT("Rule.Why.StarDirection"), TEXT("Constellation"), FText::FromString(K ? K->DisplayName : Best.ToString()));
					Out.Add(C);
				}
			}
			// ② 这一手：这片星河没在研究才挑，双效用抽签（每片星河一个子键）
			if (Obs.Research.IsValidIndex(Tree) && !Obs.Research[Tree].IsNone()) { continue; }
			FAIScored Picked;
			if (XWAIUtility::PickAmong(World, Obs.Issuer, ResearchDecision, [Tree](const FAICandidate& C) { return C.Tile == Tree; }, (uint32)Tree, Picked))
			{
				Out.Append(Picked.Candidate.Commands);
			}
		}
		return Out.Num() > Before;
	}

	// --- Person.Goal：个人目标 ---------------------------------------------------------

	const TCHAR* const GoalKinds[] = { TEXT("AimLove"), TEXT("AimRevenge"), TEXT("AimRise"), TEXT("AimWealth"), TEXT("AimFamily"), TEXT("AimFaith"), TEXT("AimKnowledge"), TEXT("AimGaze") };

	FName GoalKindOf(FName Option)
	{
		if (Option == TEXT("Nothing")) { return NAME_None; }
		return FName(*(FString(TEXT("Aim")) + Option.ToString()));
	}

	/** 求爱：对某人爱慕或情欲到线（考量的下限把不到线的权压成 0） */
	void LoveCandidate(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Actor));
		if (!Book) { return; }
		for (const FRelationTie& T : Book->Ties)
		{
			if (T.Target.Kind != ENetNodeKind::Person) { continue; }
			const FPerson* P = World.GetEntities().FindPerson(T.Target.AsPerson());
			if (!P || P->IsMonster()) { continue; }
			const float V = FMath::Max(T.Get(TEXT("Love")), T.Get(TEXT("Lust")));
			if (V <= 0.0f) { continue; }
			FAICandidate C;
			C.Target = T.Target;
			C.Inputs.Add(TEXT("Love"), V);
			Out.Add(MoveTemp(C));
		}
	}

	/** 复仇：对某人仇恨到线，或宿敌、血仇 */
	void RevengeCandidate(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Actor));
		if (!Book) { return; }
		for (const FRelationTie& T : Book->Ties)
		{
			if (T.Target.Kind != ENetNodeKind::Person || !World.GetEntities().FindPerson(T.Target.AsPerson())) { continue; }
			const float V = FMath::Max(T.Get(TEXT("Hatred")), T.HasLabel(TEXT("Nemesis")) || T.HasLabel(TEXT("BloodFeud")) ? 100.0f : 0.0f);
			if (V <= 0.0f) { continue; }
			FAICandidate C;
			C.Target = T.Target;
			C.Inputs.Add(TEXT("Hatred"), V);
			Out.Add(MoveTemp(C));
		}
	}

	/** 往上爬：序列越低越想 */
	void RiseCandidate(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (!P) { return; }
		FAICandidate C;
		C.Target = FNetNode::MakeSelf();
		C.Inputs.Add(TEXT("RankLow"), 1.0f - FMath::Clamp((float)P->Rank / 3.0f, 0.0f, 1.0f));
		Out.Add(MoveTemp(C));
	}

	/** 护家：家里人越多越想（家族成员数 ÷ 6） */
	void FamilyCandidate(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Actor));
		int32 Kin = 0;
		if (Book) { for (const FRelationTie& T : Book->Ties) { Kin += T.HasLabel(TEXT("Spouse")) || T.HasLabel(TEXT("Father")) || T.HasLabel(TEXT("Mother")) ? 1 : 0; } }
		TArray<FNetNode> Children;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Actor), TEXT("Father"), Children);
		Kin += Children.Num();
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Actor), TEXT("Mother"), Children);
		Kin += Children.Num();
		FAICandidate C;
		C.Target = FNetNode::MakeSelf();
		C.Inputs.Add(TEXT("FamilySize"), FMath::Clamp(Kin / 6.0f, 0.0f, 1.0f));
		Out.Add(MoveTemp(C));
	}

	/**
	 * 求注视（L9c 神性与理性，用户定）：司祭、主信的神还没注视过他，对象是主信的神；理性容量 + 身上凝固的理性够主教门槛的 BishopFit = 1，不够 0.5。
	 * 立了以后规则兜底照这位神爱的关系变化去做现有的事（传教、侍奉、主持献上、私下暗害……，见规则兜底卡）
	 */
	void GazeCandidate(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (!P || P->Rank != ESequenceRank::Priest || !P->MainGod.IsSet() || XWGaze::IsGazedBy(World, P->MainGod, Actor)) { return; }
		float Stored = 0.0f;
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, Actor, Held);
		for (FItemHandle I : Held) { if (const FItemInstance* It = World.Items.Find(I)) { Stored += It->StoredReason; } }
		FAICandidate C;
		C.Target = FNetNode::Of(P->MainGod);
		C.Inputs.Add(TEXT("BishopFit"), P->ReasonCapacity + Stored >= GetDivinityThreshold(ESequenceRank::Bishop) ? 1.0f : 0.5f);
		Out.Add(MoveTemp(C));
	}

	/** 敬神：对象是主信的神 */
	void FaithCandidate(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (!P || !P->MainGod.IsSet()) { return; }
		FAICandidate C;
		C.Target = FNetNode::Of(P->MainGod);
		Out.Add(MoveTemp(C));
	}

	/** 敛财、求知、无：一个对着自己的候选，分全靠考量 */
	void SelfCandidate(const FXWWorld&, FPersonHandle, FName, TArray<FAICandidate>& Out)
	{
		FAICandidate C;
		C.Target = FNetNode::MakeSelf();
		Out.Add(MoveTemp(C));
	}

	FXWAIOptionRegistrar GGoalLove(TEXT("Person.Goal"), TEXT("Love"), &LoveCandidate);
	FXWAIOptionRegistrar GGoalRevenge(TEXT("Person.Goal"), TEXT("Revenge"), &RevengeCandidate);
	FXWAIOptionRegistrar GGoalRise(TEXT("Person.Goal"), TEXT("Rise"), &RiseCandidate);
	FXWAIOptionRegistrar GGoalWealth(TEXT("Person.Goal"), TEXT("Wealth"), &SelfCandidate);
	FXWAIOptionRegistrar GGoalFamily(TEXT("Person.Goal"), TEXT("Family"), &FamilyCandidate);
	FXWAIOptionRegistrar GGoalFaith(TEXT("Person.Goal"), TEXT("Faith"), &FaithCandidate);
	FXWAIOptionRegistrar GGoalGaze(TEXT("Person.Goal"), TEXT("Gaze"), &GazeCandidate);
	FXWAIOptionRegistrar GGoalKnowledge(TEXT("Person.Goal"), TEXT("Knowledge"), &SelfCandidate);
	FXWAIOptionRegistrar GGoalNothing(TEXT("Person.Goal"), TEXT("Nothing"), &SelfCandidate);   // Id 不能叫 None（FName 会当成空名字）

	/** 出了大事当场重想：结仇、丧偶、被注视、恋爱 */
	void MarkGoal(FXWWorld& World, FPersonHandle P) { if (P.IsSet()) { World.AIRecords.GoalDirty.Add(P); } }

	void OnGoalEvent(FXWWorld& World, const FWorldEvent& E)
	{
		switch (E.Kind)
		{
		case EWorldEventKind::BecameLovers:
		case EWorldEventKind::Married:
		case EWorldEventKind::RivalFound:
		case EWorldEventKind::SoulmateLost:
			MarkGoal(World, E.Person);
			MarkGoal(World, E.Other);
			break;
		case EWorldEventKind::GodGazed:
			MarkGoal(World, E.Person);
			break;
		default: break;
		}
	}

	void OnGoalDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle, FName)
	{
		TArray<FNetNode> Spouses;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Dead), TEXT("Spouse"), Spouses);
		for (const FNetNode& N : Spouses) { MarkGoal(World, N.AsPerson()); }   // 丧偶
		World.AIRecords.GoalDirty.Remove(Dead);
	}

	FXWEventListenerRegistrar GGoalListen(&OnGoalEvent, nullptr, &OnGoalDeath);
}

namespace XWAIDecisions
{

bool RunKing(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, const FString& Decision, TArray<FXWCommand>& Out)
{
	if (!Obs.Issuer.IsSet()) { return false; }
	KingObs() = &Obs;
	KingCiv() = &Civ;
	bool bDid = false;
	if (Decision == DirectionDecision.ToString()) { bDid = RunDirection(World, Obs, Civ, Out); }
	else if (Decision == ResearchDecision.ToString()) { bDid = RunResearch(World, Obs, Civ, Out); }
	KingObs() = nullptr;
	KingCiv() = nullptr;
	return bDid;
}

FName GetGoal(const FXWWorld& World, FPersonHandle Person, FNetNode* OutTarget)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	if (!Book) { return NAME_None; }
	for (const FRelationTie& T : Book->Ties)
	{
		for (const TCHAR* K : GoalKinds)
		{
			if (T.HasLabel(K)) { if (OutTarget) { *OutTarget = T.Target; } return FName(K); }
		}
	}
	return NAME_None;
}

void RunGoals(FXWWorld& World, FCivilizationHandle Civ)
{
	const bool bYear = XWAging::IsNewYear(World);
	const int32 Hold = FMath::RoundToInt(DecisionThreshold(TEXT("GoalMinYears")) * TurnsPerYear(World));
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->Civilization != Civ || !XWLifeStage::IsAdult(*P)) { continue; }
		const bool bDirty = World.AIRecords.GoalDirty.Contains(H);
		const int32* Since = World.AIRecords.GoalTurn.Find(H);
		const bool bHeld = Since && World.GetCurrentTurn() - *Since < Hold;
		if (!bDirty && (!bYear || bHeld)) { continue; }
		World.AIRecords.GoalDirty.Remove(H);
		FAIScored Picked;
		if (!XWAIUtility::Pick(World, H, GoalDecision, Picked)) { continue; }
		const FName Kind = GoalKindOf(Picked.Candidate.Option);
		FNetNode OldTarget;
		const FName Old = GetGoal(World, H, &OldTarget);
		if (Old == Kind && (Kind.IsNone() || OldTarget == Picked.Candidate.Target)) { World.AIRecords.GoalTurn.Add(H, World.GetCurrentTurn()); continue; }
		if (!Old.IsNone()) { XWNetwork::SetLabel(World, FNetNode::Of(H), Old, OldTarget, false, TEXT("Goal")); }
		if (!Kind.IsNone()) { XWNetwork::SetLabel(World, FNetNode::Of(H), Kind, Picked.Candidate.Target, true, TEXT("Goal")); }
		World.AIRecords.GoalTurn.Add(H, World.GetCurrentTurn());
	}
}

} // namespace XWAIDecisions
