// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIDecisions.h"
#include "Core/XWParams.h"
#include "World/Bonds.h"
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
#include "World/AIRules.h"
#include "World/AIUtility.h"
#include "World/Aging.h"
#include "World/Commands.h"
#include "World/Edicts.h"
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
	const FName ResearchDecision(TEXT("King.Research"));
	const FName GoalDecision(TEXT("Person.Goal"));

	float DecisionThreshold(const TCHAR* Key) { return XWAIRules::GetThreshold(Key); }
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 王树跑到效用选择节点时的局面：King.* 的候选从这里读（单线程，进出各设一次） */
	const FCivObservation*& KingObs() { static const FCivObservation* P = nullptr; return P; }
	const FCivilization*& KingCiv() { static const FCivilization* P = nullptr; return P; }

	// --- King.Research：星的分（原研究叶子的算法搬来，L8c4） -----------------------

	/**
	 * 下一颗还没结的果实（果实表的顺序）与通往它的路：它没点的树枝，连同这些树枝没点的前置，一路往上（数值统一调第一组，用户 11-12 定丙）。
	 * 返回那颗果实的阶；全结了返回 None
	 */
	FName NextFruitPath(const FXWWorld& World, const FCivilization& Civ, TSet<FName>& OutPath)
	{
		const FProgressTreeSet& Trees = World.GetTrees();
		for (const FProgressFruit& F : Trees.GetFruits())
		{
			if (XWProgress::IsFruitRipe(F.Rank, Civ.Progress, Trees)) { continue; }
			TArray<FName> Stack;
			for (FName B : F.Branches) { if (!Civ.Progress.HasResearched(B)) { Stack.Add(B); } }
			while (Stack.Num() > 0)
			{
				const FName Id = Stack.Pop();
				if (OutPath.Contains(Id)) { continue; }
				OutPath.Add(Id);
				if (const FProgressNode* N = Trees.FindNode(Id))
				{
					for (FName Pre : N->Prerequisites) { if (!Civ.Progress.HasResearched(Pre)) { Stack.Add(Pre); } }
				}
			}
			return F.Rank;
		}
		return NAME_None;
	}

	float StarScore(const FXWWorld& World, FCivilizationHandle CivHandle, const FCivilization& Civ, const FProgressNode& Node, FString* OutWhy = nullptr, float* OutCost = nullptr)
	{
		// 解锁标签展开成带这个标签的区域、建筑、改良，各按自己的种类估分；别的途径的构筑神迹本国用不上，不算（L2a）
		auto ForThisCiv = [&World, CivHandle, &Civ](const FProgressUnlock& U)
		{
			switch (U.Type)
			{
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
		// 果实树枝：这一阶序列挂在果实上（2.0 落地 B6-15 从星上挪走），每根树枝都缺不得，各按「解锁一阶序列」算一份。
		// 原来漏了：只解锁国策的「修行」得 0 分、永远挑不上，主教那一阶的果实结不了（B10 长跑查出，用户 11-11 定丙：修 AI、不动数）
		if (Node.Kind == EProgressNodeKind::Fruit && !Node.Fruit.IsNone())
		{
			const float W = XWAIRules::GetWeight(TEXT("ResearchUnlock"), FName(GetUnlockTypeId(EUnlockType::SequenceRank)), 0.0f, &Civ);
			Value += W;
			if (OutWhy && W > 0.0f) { *OutWhy += FString::Printf(TEXT(" %s %s"), GetUnlockTypeName(EUnlockType::SequenceRank), *Node.Fruit.ToString()); }
		}
		else
		{
			// 通往下一颗果实的路（数值统一调第一组，用户 11-12 定丙）：果实树枝的前置星也按「解锁一阶序列」算一份。
			// 原来漏了：文化树干的机构星只解锁机构，分低，司祭果实的师徒制（前置宫廷礼拜堂）永远挑不上，一直在远古（N1 查出）
			TSet<FName> Path;
			const FName Next = NextFruitPath(World, Civ, Path);
			if (Path.Contains(Node.Id))
			{
				const float W = XWAIRules::GetWeight(TEXT("ResearchUnlock"), FName(GetUnlockTypeId(EUnlockType::SequenceRank)), 0.0f, &Civ);
				Value += W;
				if (OutWhy && W > 0.0f) { *OutWhy += FString::Printf(TEXT(" %s %s"), GetUnlockTypeName(EUnlockType::SequenceRank), *Next.ToString()); }
			}
		}
		const float Cost = FMath::Max(1.0f, Node.Cost);   // 灵感、传播 2.0 落地 B6-14 删
		if (OutCost) { *OutCost = Cost; }
		return Value / Cost;
	}

	/** 每颗能研的星一个候选（`Slot` = 树干；抽牌 2.0 落地 B6-14 删，分 ÷ 花费） */
	void StarCandidate(const FXWWorld& World, FPersonHandle King, FName, TArray<FAICandidate>& Out)
	{
		const FCivObservation* Obs = KingObs();
		const FCivilization* Civ = KingCiv();
		if (!Obs || !Civ) { return; }
		// 按星的种类乘王的倾向（第 116 问第二步第 2 条，用户 11-19 第 128 问甲）：禁忌之学 × 好奇；机构、国策星 × 顺从与理智的平均；众神 × 野心；
		// 两条树干上通往下一颗果实的路 × 野心；对不上的给中性 50（考量 R.Curious / R.Order / R.Ambition，0.5 ~ 0.75，与别的王的考量同一把尺子）
		TSet<FName> FruitPath;
		NextFruitPath(World, *Civ, FruitPath);
		const float Curious = XWAIUtility::GetTendency(World, King, ETendency::Curiosity);
		const float Order = 0.5f * (XWAIUtility::GetTendency(World, King, ETendency::Deference) + XWAIUtility::GetTendency(World, King, ETendency::Rationality));
		const float Ambition = XWAIUtility::GetTendency(World, King, ETendency::Ambition);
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
			const bool bInstitutionOrPolicy = Node->Unlocks.ContainsByPredicate([](const FProgressUnlock& U) { return U.Type == EUnlockType::Institution || U.Type == EUnlockType::Policy; });
			C.Inputs.Add(TEXT("LeanCurious"), Node->Era == TEXT("Forbidden") ? Curious : 50.0f);
			C.Inputs.Add(TEXT("LeanOrder"), Node->Tree == EProgressTree::Civic && bInstitutionOrPolicy ? Order : 50.0f);
			C.Inputs.Add(TEXT("LeanAmbition"), (Node->Era == TEXT("Gods") || FruitPath.Contains(Node->Id)) ? Ambition : 50.0f);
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
			// 这条树干没在研究才挑，双效用抽签（每条树干一个子键；星座志向 D2-3 删，抽牌 B6-14 删）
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
			const float V = FMath::Max(T.Get(TEXT("Hatred")), T.Get(TEXT("Hatred")) >= XWParams::Get<FBondsParams>().NemesisHatred || T.HasLabel(TEXT("BloodFeud")) ? 100.0f : 0.0f);   // 宿敌不另存，读恨到线（2.0 落地 B4-3）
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
	if (Decision == ResearchDecision.ToString()) { bDid = RunResearch(World, Obs, Civ, Out); }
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
