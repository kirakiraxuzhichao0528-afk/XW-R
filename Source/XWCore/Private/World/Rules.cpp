// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rules.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "HAL/PlatformTime.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/ProgressTree.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/AIRules.h"
#include "World/DistrictAdjacency.h"
#include "World/ProductionQueue.h"
#include "World/Projects.h"
#include "World/TradeRoutes.h"
#include "World/Wonders.h"
#include "World/YieldTypes.h"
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
			DecideGovernor(World, CityObs, World.GetSimulationStream(), Orders);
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

	// ---------------- 城主（c3） ----------------

	FCivilizationHandle Obs_Civ(const FXWWorld& World, const FCityObservation& Obs)
	{
		const FCity* City = World.GetCities().Find(Obs.City);
		return City ? City->Civilization : FCivilizationHandle();
	}

	float YieldValue(const FYields& Y)
	{
		float V = 0.0f;
		for (int32 T = 0; T < (int32)EYieldType::Num; ++T) { V += Y.Get((EYieldType)T) * XWAIRules::GetWeight(TEXT("产出权重"), FName(GetYieldName((EYieldType)T)), 0.0f); }
		return V;
	}

	/** 排产：队列空了才排一项（用户定甲）。修复固定高分；建筑、区域、神迹按价值 ÷ 生产力花费 */
	void DecideProduction(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TArray<FXWCommand>& Out)
	{
		if (Obs.Queue.Num() > 0) { return; }
		FXWCommand Best;
		float BestScore = -1.0f;
		FString BestWhy;
		auto Consider = [&](const FXWCommand& C, float Score, const FString& Why)
		{
			if (Score > BestScore) { Best = C; BestScore = Score; BestWhy = Why; }
		};

		const float RepairScore = XWAIRules::GetThreshold(TEXT("修复分"));
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb == ECommandVerb::EnqueueRepair) { Consider(C, RepairScore, TEXT("改良被破坏，先修")); }
		}

		const bool bHousingTight = Obs.Population >= Obs.Housing - 1.0f;
		const float HousingWeight = XWAIRules::GetThreshold(bHousingTight ? TEXT("住房紧张权重") : TEXT("住房宽松权重"));
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::EnqueueBuilding) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			if (!Def || Def->ProductionCost <= 0.0f) { continue; }
			float Value = YieldValue(Def->Yields) + Def->Housing * HousingWeight;
			FString Why = FString::Printf(TEXT("%s：产出与住房值 %.1f"), *Def->DisplayName, Value);
			if (bThreat && Def->WallDamageReductionPercent > 0.0f)
			{
				Value += XWAIRules::GetThreshold(TEXT("城墙加分"));
				Why += TEXT("；附近有敌人，要城墙");
			}
			if (bHousingTight && Def->Housing > 0.0f) { Why += FString::Printf(TEXT("；人口 %d 住房 %.0f，住房紧"), Obs.Population, Obs.Housing); }
			Consider(C, Value / Def->ProductionCost, Why);
		}

		const float DistrictCost = XWProduction::MakeDistrictItem(EDistrictType::HolySite, INDEX_NONE).ProductionCost;
		for (const FPlacementParts& Parts : Obs.DistrictSites)
		{
			const FName Id(GetDistrictTypeId(Parts.DistrictType));
			const float Base = XWAIRules::GetWeight(TEXT("排产区域"), Id, 0.0f);
			if (Base <= 0.0f || Parts.Tiles.Num() == 0) { continue; }
			// 格子挑相邻加成最高的（按产出权重折算），同分取格号小的
			int32 BestTile = INDEX_NONE;
			float BestAdj = -1.0f;
			TArray<int32> Tiles = Parts.Tiles;
			Tiles.Sort();
			for (int32 Tile : Tiles)
			{
				FDistrict Probe;
				Probe.Type = Parts.DistrictType;
				Probe.TileIndex = Tile;
				Probe.City = Obs.City;
				const float Adj = YieldValue(XWAdjacency::Compute(Probe, World.GetMap(), World.GetGrid(), World.GetDistricts()));
				if (Adj > BestAdj) { BestAdj = Adj; BestTile = Tile; }
			}
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueDistrict;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Id;
			C.Tile = BestTile;
			Consider(C, Base / FMath::Max(1.0f, DistrictCost), FString::Printf(TEXT("%s：基础分 %.0f，这格相邻加成值 %.1f"), GetDistrictTypeName(Parts.DistrictType), Base, BestAdj));
		}

		const float WonderBase = XWAIRules::GetThreshold(TEXT("构筑神迹分"));
		for (const FPlacementParts& Parts : Obs.WonderSites)
		{
			const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
			if (!Def || Parts.Tiles.Num() == 0) { continue; }
			TArray<int32> Tiles = Parts.Tiles;
			Tiles.Sort();
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueWonder;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Parts.Wonder;
			C.Tile = Tiles[0];
			Consider(C, WonderBase / FMath::Max(1.0f, Def->ProductionCost), FString::Printf(TEXT("构筑神迹%s"), *Def->DisplayName));
		}

		if (BestScore >= 0.0f) { Order(Out, Best, BestWhy); }
	}

	/** 购买：只在急的时候买（用户定甲）——6 格内看得见敌人，用金币买城墙 */
	void DecidePurchase(const FCityObservation& Obs, bool bThreat, TArray<FXWCommand>& Out)
	{
		if (!bThreat) { return; }
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::Purchase || C.Slot != (int32)EPurchaseCurrency::Gold) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			if (Def && Def->WallDamageReductionPercent > 0.0f)
			{
				Order(Out, C, FString::Printf(TEXT("附近有敌人，金币买%s"), *Def->DisplayName));
				return;
			}
		}
	}

	/** 项目（打造除外）：要花的那种货币 ≥ 花费 × 留钱倍数才挂 */
	void DecideProjects(const FXWWorld& World, const FCityObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const float Times = XWAIRules::GetThreshold(TEXT("项目留钱倍数"));
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::StartProject) { continue; }
			const FProjectDef* Def = XWProject::Find(C.Id);
			if (!Def) { continue; }
			const float Cost = Def->CostYield == EYieldType::Num ? 0.0f : XWProject::GetCostAmount(World, Obs_Civ(World, Obs), *Def);
			const float Have = Def->CostYield == EYieldType::Num ? 0.0f : Civ.Treasury.Get(Def->CostYield);
			if (Def->CostYield != EYieldType::Num && Have < Cost * Times) { continue; }
			Order(Out, C, FString::Printf(TEXT("%s：%s %.0f ≥ 花费 %.0f × %.0f"), *Def->DisplayName,
				Def->CostYield == EYieldType::Num ? TEXT("不花钱") : GetYieldName(Def->CostYield), Have, Cost, Times));
		}
	}

	/** 买地：每城每回合最多一格，地块价值最高的；够最低分、买完不低于留钱才买 */
	void DecideBuyTile(const FXWWorld& World, const FCityObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Obs_Civ(World, Obs));
		if (!Knowledge) { return; }
		const float Reserve = XWAIRules::GetThreshold(TEXT("买地留钱"));
		const float MinValue = XWAIRules::GetThreshold(TEXT("买地最低分"));
		const float ResourceBonus = XWAIRules::GetThreshold(TEXT("资源加分"));
		const float Gold = Civ.Treasury.Get(EYieldType::Gold);
		const FXWCommand* Best = nullptr;
		float BestValue = -1.0f, BestCost = 0.0f;
		for (int32 I = 0; I < Obs.Actions.Num(); ++I)
		{
			const FXWCommand& C = Obs.Actions[I];
			if (C.Verb != ECommandVerb::BuyTile) { continue; }
			const float* Cost = Obs.ActionCosts.Find(I);
			if (!Cost || Gold - *Cost < Reserve) { continue; }
			const FObservedTile* Seen = Obs.Tiles.FindByPredicate([&C](const FObservedTile& T) { return T.Tile == C.Tile; });
			float Value = YieldValue(FYieldTable::GetPlaceholder().ComputeTileYields(Knowledge->GetBelievedMap(), C.Tile, &Civ.Progress));
			if (Seen && !Seen->Resource.IsNone()) { Value += ResourceBonus; }
			if (Value > BestValue) { Best = &C; BestValue = Value; BestCost = *Cost; }
		}
		if (Best && BestValue >= MinValue)
		{
			Order(Out, *Best, FString::Printf(TEXT("地块价值 %.1f，花 %.0f 金币，还剩 %.0f"), BestValue, BestCost, Gold - BestCost));
		}
	}

	/** 信仰动荡：信新神的人不超过人口的一定比例就杀光（保住城），否则迁徙（用户定甲） */
	void DecideUnrest(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, TArray<FXWCommand>& Out)
	{
		if (!Obs.UnrestGod.IsSet() || Obs.Population <= 0) { return; }
		int32 Converted = 0;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->BelievedGod == Obs.UnrestGod) { ++Converted; }
		}
		const float Ratio = (float)Converted / Obs.Population;
		const bool bPurge = Ratio <= XWAIRules::GetThreshold(TEXT("杀光上限比例"));
		const FXWCommand* C = Obs.Actions.FindByPredicate([bPurge](const FXWCommand& X) { return X.Verb == (bPurge ? ECommandVerb::Purge : ECommandVerb::Migrate); });
		if (C)
		{
			Order(Out, *C, FString::Printf(TEXT("信新神的 %d / %d 人，%s"), Converted, Obs.Population, bPurge ? TEXT("不过半，杀光保城") : TEXT("过半，迁徙")));
		}
	}

	/** 开商路：照搬原来的自动规划（用户定甲）——人口够才派；国际优先；国际路线按渗透倾向掷骰。只从认识的城里挑 */
	void DecideTradeRoute(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, FRandomStream& Rand, TArray<FXWCommand>& Out)
	{
		if (City.GetPopulation() < World.TradeParams.MinPopulationToSend) { return; }
		const FXWCommand* Best = nullptr;
		bool bBestInternational = false;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::OpenTradeRoute || C.bFlag) { continue; }   // 先只看「不渗透」那一条，渗透下面掷
			const FCity* To = World.GetCities().Find(C.TargetCity);
			const bool bInternational = To && To->Civilization != City.Civilization;
			if (!Best || (bInternational && !bBestInternational)) { Best = &C; bBestInternational = bInternational; }
		}
		if (!Best) { return; }
		FXWCommand C = *Best;
		C.bFlag = bBestInternational && Rand.FRand() < World.TradeParams.PenetrationTendency;
		Order(Out, C, FString::Printf(TEXT("%s路线%s"), bBestInternational ? TEXT("国际") : TEXT("国内"), C.bFlag ? TEXT("，渗透") : TEXT("")));
	}
}

void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(Observation.Civ);
	if (!Civ) { return; }
	DecideResearch(World, Observation, *Civ, OutOrders);
	DecideDiplomacy(Observation, *Civ, World.DiplomacyParams.DelegationGold, OutOrders);
	// 政体、政令：系统自动处理（PickBestGovernment + AutoFillSlots），王不管（用户 2026-10-04 定甲）
	// 图纸提前：第一版不动（用户 2026-10-04 定乙，等第 e 步装术式的规则一起考虑）
}

void DecideGovernor(const FXWWorld& World, const FCityObservation& Obs, FRandomStream& Rand, TArray<FXWCommand>& OutOrders)
{
	const FCity* City = World.GetCities().Find(Obs.City);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!City || !Civ) { return; }
	const bool bThreat = Obs.People.ContainsByPredicate([](const FObservedPerson& P) { return P.bHostile && !P.bDowned; });
	DecideProduction(World, Obs, *City, bThreat, OutOrders);
	DecidePurchase(Obs, bThreat, OutOrders);
	DecideProjects(World, Obs, *Civ, OutOrders);
	DecideBuyTile(World, Obs, *Civ, OutOrders);
	DecideUnrest(World, Obs, *City, OutOrders);
	DecideTradeRoute(World, Obs, *City, Rand, OutOrders);
	// 打造（第 e 步）、城出手与摧毁（第 f 步）不在这里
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
