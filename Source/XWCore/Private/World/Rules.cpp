// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rules.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "HAL/PlatformTime.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/ProgressTree.h"
#include "World/AIRules.h"
#include "World/Diplomacy.h"
#include "World/Observation.h"
#include "World/XWWorld.h"

namespace XWRules
{

namespace
{
	void Issue(FXWWorld& World, FCivilizationHandle Civ, const TArray<FXWCommand>& Orders)
	{
		FRuleStats& Stats = World.RuleStats.FindOrAdd(Civ);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
		for (FXWCommand Order : Orders)
		{
			Order.Source = ECommandSource::Rule;
			const FCommandResult R = XWCommand::Issue(World, Order);
			++Stats.Issued;
			if (R.bOk) { ++Stats.Succeeded; }
			if (Stats.ByVerb.IsValidIndex((int32)Order.Verb)) { ++Stats.ByVerb[(int32)Order.Verb]; }
		}
	}
}

void RunTurn(FXWWorld& World)
{
	if (!World.AIParams.bRuleAI) { return; }

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
	for (FCivilizationHandle Civ : Civs)
	{
		if (!World.GetEntities().FindCivilization(Civ)) { continue; }

		// 王先下：城主看得到王这回合刚下的令（城主局面的 kingOrders）
		double Start = FPlatformTime::Seconds();
		const FCivObservation CivObs = XWObserve::ObserveCivilization(World, Civ);
		World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
		if (CivObs.Issuer.IsSet())
		{
			TArray<FXWCommand> Orders;
			DecideKing(World, CivObs, Orders);
			Issue(World, Civ, Orders);
		}

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle City : Cities)
		{
			if (!World.GetCities().Find(City)) { continue; }   // 前面的指令可能让城没了（摧毁、迁徙易主）
			Start = FPlatformTime::Seconds();
			const FCityObservation CityObs = XWObserve::ObserveCity(World, City);
			World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
			if (!CityObs.Issuer.IsSet()) { continue; }
			TArray<FXWCommand> Orders;
			DecideGovernor(World, CityObs, Orders);
			Issue(World, Civ, Orders);
		}
	}
	++World.RuleTurns;
}

namespace
{
	/** 候选里有没有这一条（同动词、同对象国） */
	const FXWCommand* FindAction(const TArray<FXWCommand>& Actions, ECommandVerb Verb, FCivilizationHandle Target)
	{
		return Actions.FindByPredicate([Verb, Target](const FXWCommand& C) { return C.Verb == Verb && C.TargetCiv == Target; });
	}

	void Order(TArray<FXWCommand>& Out, const FXWCommand& Candidate, const FString& Reason)
	{
		FXWCommand C = Candidate;
		C.Reason = Reason;
		Out.Add(C);
	}

	/** 研究：每棵空着的树挑分最高的节点。分 = 解锁物分之和 ÷ 实际花费（同分花费低的先，再按候选顺序） */
	void DecideResearch(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		for (int32 Tree = 0; Tree < Obs.Research.Num(); ++Tree)
		{
			if (!Obs.Research[Tree].IsNone()) { continue; }   // 正在研究的不换
			const FXWCommand* Best = nullptr;
			float BestScore = -1.0f, BestCost = 0.0f;
			FString BestWhy;
			for (const FXWCommand& C : Obs.Actions)
			{
				if (C.Verb != ECommandVerb::SetResearch) { continue; }
				const FProgressNode* Node = World.GetTrees().FindNode(C.Id);
				if (!Node || (int32)Node->Tree != Tree) { continue; }
				float Value = 0.0f;
				FString Why;
				for (const FProgressUnlock& U : Node->Unlocks)
				{
					const float W = XWAIRules::GetWeight(TEXT("研究解锁"), FName(GetUnlockTypeName(U.Type)), 0.0f)
						+ XWAIRules::GetWeight(TEXT("研究加分"), U.Id, 0.0f);
					Value += W;
					if (W > 0.0f) { Why += FString::Printf(TEXT(" %s %s"), GetUnlockTypeName(U.Type), *U.Id.ToString()); }
				}
				const float Cost = FMath::Max(1.0f, XWProgress::GetEffectiveCost(*Node, Civ.Progress, World.ProgressParams, World.GetWorldEra()));
				const float Score = Value / Cost;
				if (!Best || Score > BestScore || (Score == BestScore && Cost < BestCost))
				{
					Best = &C;
					BestScore = Score;
					BestCost = Cost;
					BestWhy = Why;
				}
			}
			if (Best)
			{
				Order(Out, *Best, FString::Printf(TEXT("解锁%s；花费 %.0f"), BestWhy.IsEmpty() ? TEXT("（无）") : *BestWhy, BestCost));
			}
		}
	}

	/** 政令：只往空槽插卡（用户定甲），卡的分查表，没写的算 1 分；同分按卡的顺序；同一回合一张卡不插两次 */
	void DecidePolicies(const FCivObservation& Obs, TArray<FXWCommand>& Out)
	{
		TSet<FName> Used;
		for (const FPolicySlotParts& Parts : Obs.PolicyParts)
		{
			if (!Obs.PolicySlots.IsValidIndex(Parts.Slot) || !Obs.PolicySlots[Parts.Slot].Card.IsNone()) { continue; }
			FName Best;
			float BestScore = -1.0f;
			for (FName Card : Parts.Cards)
			{
				if (Used.Contains(Card)) { continue; }
				const float Score = XWAIRules::GetWeight(TEXT("政令卡"), Card, 1.0f);
				if (Score > BestScore) { Best = Card; BestScore = Score; }
			}
			if (Best.IsNone()) { continue; }
			Used.Add(Best);
			FXWCommand C;
			C.Verb = ECommandVerb::SlotPolicy;
			C.Issuer = Obs.Issuer;
			C.Id = Best;
			C.Slot = Parts.Slot;
			Order(Out, C, FString::Printf(TEXT("空槽 %d，这张卡 %.1f 分"), Parts.Slot, BestScore));
		}
	}

	/**
	 * 外交第一版（用户 2026-10-04 定）：不宣战、不戒备；交战中厌战过线就提议和；
	 * 对方提议和：不是自己宣的仗就同意，自己宣的厌战过线才同意，否则拒绝；
	 * 能派代表团就派（派完国库留够钱）；交易不主动提，别人提的一律拒绝。
	 */
	void DecideDiplomacy(const FCivObservation& Obs, const FCivilization& Civ, float DelegationGold, TArray<FXWCommand>& Out)
	{
		const float Line = XWAIRules::GetThreshold(TEXT("议和厌战线"));
		const bool bWeary = Civ.WarWeariness >= Line;
		for (const FObservedCiv& Other : Obs.Others)
		{
			if (Other.bTheyOfferPeace)
			{
				const bool bAccept = !Other.bWeDeclared || bWeary;
				if (const FXWCommand* C = FindAction(Obs.Actions, bAccept ? ECommandVerb::AcceptPeace : ECommandVerb::RejectPeace, Other.Handle))
				{
					Order(Out, *C, bAccept ? (Other.bWeDeclared ? FString::Printf(TEXT("厌战 %.1f 过线"), Civ.WarWeariness) : FString(TEXT("不是我们宣的仗")))
						: FString::Printf(TEXT("我们宣的仗，厌战 %.1f 没到 %.1f"), Civ.WarWeariness, Line));
				}
			}
			else if (bWeary && !Other.bWeOfferPeace)
			{
				if (const FXWCommand* C = FindAction(Obs.Actions, ECommandVerb::ProposePeace, Other.Handle))
				{
					Order(Out, *C, FString::Printf(TEXT("厌战 %.1f 过线"), Civ.WarWeariness));
				}
			}
		}

		// 代表团：按候选顺序派，派完国库至少留够
		const float Reserve = XWAIRules::GetThreshold(TEXT("代表团留钱"));
		float Gold = Civ.Treasury.Get(EYieldType::Gold);
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::SendDelegation) { continue; }
			const float Cost = DelegationGold;
			if (Gold - Cost < Reserve) { break; }
			Gold -= Cost;
			Order(Out, C, FString::Printf(TEXT("和平、认识，派完还剩 %.0f 金币"), Gold));
		}

		// 交易：别人提的一律拒绝（第一版不做估值）
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb == ECommandVerb::AnswerDeal && !C.bFlag) { Order(Out, C, TEXT("第一版不做交易估值，一律拒绝")); }
		}
	}
}

void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(Observation.Civ);
	if (!Civ) { return; }
	DecideResearch(World, Observation, *Civ, OutOrders);
	DecidePolicies(Observation, OutOrders);
	DecideDiplomacy(Observation, *Civ, World.DiplomacyParams.DelegationGold, OutOrders);
	// 图纸提前：第一版不动（用户 2026-10-04 定乙，等第 e 步装术式的规则一起考虑）
}

void DecideGovernor(const FXWWorld& World, const FCityObservation& Observation, TArray<FXWCommand>& OutOrders)
{
	// c1：骨架，不做决定（c3 填：排产、购买、项目、买地、动荡下令、开商路）
}

void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines)
{
	if (!World.AIParams.bRuleAI)
	{
		OutLines.Add(TEXT("规则兜底：关着"));
		return;
	}
	OutLines.Add(FString::Printf(TEXT("规则兜底：跑了 %d 回合，观察层平均每回合 %.1f 毫秒"),
		World.RuleTurns, World.RuleTurns > 0 ? World.RuleObserveSeconds * 1000.0 / World.RuleTurns : 0.0));
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FRuleStats* Stats = World.RuleStats.Find(Civ);
		FString Verbs;
		if (Stats)
		{
			for (int32 V = 0; V < Stats->ByVerb.Num(); ++V)
			{
				if (Stats->ByVerb[V] > 0) { Verbs += FString::Printf(TEXT(" %s %d"), GetCommandVerbName((ECommandVerb)V), Stats->ByVerb[V]); }
			}
		}
		OutLines.Add(FString::Printf(TEXT("规则兜底「%s」：下令 %d 条，成 %d 条%s%s"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Issued : 0, Stats ? Stats->Succeeded : 0, Verbs.IsEmpty() ? TEXT("") : TEXT("｜"), *Verbs));
	}
}

} // namespace XWRules
