// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rules.h"
#include "World/AIDecisions.h"
#include "World/Edicts.h"
#include "World/ErrandPlans.h"
#include "World/Disasters.h"
#include "World/Assassination.h"
#include "World/Market.h"
#include "Core/XWDiag.h"
#include "World/Governor.h"
#include "World/Era.h"
#include "Entity/LifeStage.h"
#include "World/BattleState.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "HAL/PlatformTime.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Progress/StarDraw.h"
#include "Entity/BuildingTypes.h"
#include "World/BuildingModifiers.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/SpecialistTypes.h"
#include "World/CityYields.h"
#include "Algo/StableSort.h"
#include "Vision/CivilizationKnowledge.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "Movement/MapOccupancy.h"
#include "World/AIRules.h"
#include "World/Bonds.h"
#include "World/Loyalty.h"
#include "Entity/SequenceTable.h"
#include "World/AITactics.h"
#include "World/BehaviorTree.h"
#include "World/BattleZones.h"
#include "World/CivilizationBirth.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Errands.h"
#include "World/Memorials.h"
#include "World/MoveOrders.h"
#include "World/Combat.h"
#include "World/DistrictAdjacency.h"
#include "World/ProductionQueue.h"
#include "World/Projects.h"
#include "World/ProjectTypes.h"
#include "World/Exploration.h"
#include "World/Missionary.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Offices.h"
#include "World/Aging.h"
#include "World/Tastes.h"
#include "World/Church.h"
#include "World/Monsters.h"
#include "World/Equipping.h"
#include "World/ResourceTypes.h"
#include "World/AppeasementKinds.h"
#include "World/EquipmentTypes.h"
#include "World/AppeasementTypes.h"
#include "World/Crafting.h"
#include "World/SequencePromotion.h"
#include "World/SignatureSkills.h"
#include "World/NeutralSkillPool.h"
#include "World/Sequence.h"
#include "World/SkillSlots.h"
#include "World/SkillResearch.h"
#include "World/LandmarkTypes.h"
#include "World/Items.h"
#include "World/WorldEvents.h"
#include "World/TradeRoutes.h"
#include "World/Wonders.h"
#include "World/GodSpecials.h"
#include "World/YieldTypes.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/BuildingPosts.h"
#include "World/Spatial.h"
#include "World/Serenity.h"
#include "World/Observation.h"
#include "World/Authority.h"
#include "World/CityPlans.h"
#include "World/Obedience.h"
#include "World/Revenue.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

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
			if (Order.Source != ECommandSource::Model) { Order.Source = ECommandSource::Rule; }   // 决策点照大模型的答案下的令保持「大模型」（g5）
			const FCommandResult R = Order.Issuer.IsSet() && Order.Issuer == World.GetRulerOf(Civ) ? XWAIDecisions::IssueAsKing(World, Order) : XWCommand::Issue(World, Order);   // 王下的令被过审驳了会施压、强行（L8c5）
			if (Order.Source == ECommandSource::Model) { ++Stats.ModelIssued; if (R.bOk) { ++Stats.ModelSucceeded; } }   // g5c
			++Stats.Issued;
			if (R.bOk) { ++Stats.Succeeded; }
			if (Stats.ByVerb.IsValidIndex((int32)Order.Verb)) { ++Stats.ByVerb[(int32)Order.Verb]; }
		}
	}
}

namespace
{
	void RunPeople(FXWWorld& World, FCivilizationHandle Civ, const FRuleSkip& Skip);
	void RunBattles(FXWWorld& World, const FRuleSkip& Skip);
}

void RunTurn(FXWWorld& World)
{
	RunTurn(World, FRuleSkip());
}

void ContinueBattles(FXWWorld& World)
{
	if (!World.AIParams.bRuleAI || World.bRuleAIPending) { return; }
	RunBattles(World, FRuleSkip());
}

namespace
{
	/** 这回合规则兜底照的那份答案（L8b-2：大模型在决策点上挑的）；不在跑规则时是空 */
	const FRuleSkip*& ActiveSkip() { static const FRuleSkip* S = nullptr; return S; }
	TMap<FString, TSet<int32>>& PicksUsed() { static TMap<FString, TSet<int32>> M; return M; }

	int32 PickFromModel(const FXWWorld& World, FPersonHandle Actor, FName Decision, const TArray<FAIScored>& Candidates)
	{
		const FRuleSkip* Skip = ActiveSkip();
		const FString Key = ModelPickKey(Actor, Decision);
		const TArray<FString>* Picks = Skip ? Skip->Picks.Find(Key) : nullptr;
		if (!Picks || Picks->Num() == 0) { return INDEX_NONE; }
		TSet<int32>& Used = PicksUsed().FindOrAdd(Key);
		for (int32 N = 0; N < Picks->Num(); ++N)   // 先后里第一个还没用、对得上这回合候选的（外交态度一国一次地挑，下敕令一道一道地挑）
		{
			if (Used.Contains(N)) { continue; }
			const FString& Want = (*Picks)[N];
			const int32 I = Candidates.IndexOfByPredicate([&Want](const FAIScored& S) { return XWAIUtility::CandidateKey(S.Candidate) == Want; });
			if (I != INDEX_NONE) { Used.Add(N); return I; }
		}
		if (Used.Num() < Picks->Num()) { return INDEX_NONE; }   // 还有没用上的（对象不在这次的候选里）：这次照规则兜底
		return Candidates.IndexOfByPredicate([](const FAIScored& S) { return S.Candidate.Option == TEXT("Nothing"); });   // 全用完了：大模型说的就这些，不再下
	}

	struct FModelPickerHook { FModelPickerHook() { XWAIUtility::SetModelPicker(&PickFromModel); } } GModelPickerHook;
}

namespace
{
	const FName MethodDecision(TEXT("Errand.Method"));

	/** 办敕令挑做法的候选（L8b-3）：承办人在办、等挑做法的那桩差事，这个子目标里没败露过、钱够的做法 */
	void MethodCandidates(const FXWWorld& World, FPersonHandle Actor, FName, TArray<FAICandidate>& Out)
	{
		const FErrand* E = XWErrands::FindActiveOf(World, Actor);
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (!E || !P || E->Leader != Actor || !XWErrands::NeedsMethod(World, E->Id)) { return; }
		const FErrandPlanDef* Plan = XWErrandPlans::Find(E->Kind);
		const FErrandNodeDef* Node = Plan ? XWErrandPlans::FindNode(*Plan, E->PlanNode) : nullptr;
		const FErrandKindDef* Kind = XWErrands::FindKind(E->Kind);
		if (!Node || !Kind) { return; }
		const float Bold = XWAIUtility::GetTendency(World, Actor, ETendency::Boldness) / 100.0f;
		for (const FErrandMethodDef& M : Node->Methods)
		{
			if (!XWErrands::CanUseMethod(World, E->Id, M.Id)) { continue; }
			const TArray<EAttribute>& Attrs = M.Attributes.Num() > 0 ? M.Attributes : Kind->Attributes;
			float Sum = 0.0f;
			for (EAttribute A : Attrs) { Sum += P->GetEffectiveAttribute(A); }
			FAICandidate C;
			C.Option = TEXT("Method");
			C.Id = M.Id;
			C.Label = M.DisplayName;
			C.Inputs.Add(TEXT("Power"), FMath::Clamp(Attrs.Num() > 0 ? Sum / Attrs.Num() / 20.0f : 0.5f, 0.0f, 1.0f));
			C.Inputs.Add(TEXT("Fit"), FMath::Clamp(0.5f + 0.5f * M.Bold * (2.0f * Bold - 1.0f), 0.0f, 1.0f));
			Out.Add(MoveTemp(C));
		}
	}

	FXWAIOptionRegistrar GMethodOption(TEXT("Errand.Method"), TEXT("Method"), &MethodCandidates);

	/** 每回合：等挑做法的差事，承办人挑一种（所有国的，犹格文明的人也是自己挑；L8b-3） */
	void PickErrandMethods(FXWWorld& World)
	{
		TArray<int32> Ids;
		for (const FErrand& E : World.Errands.List) { if (XWErrands::NeedsMethod(World, E.Id)) { Ids.Add(E.Id); } }
		for (int32 Id : Ids)
		{
			const FErrand* E = XWErrands::Find(World, Id);
			if (!E || !World.GetEntities().FindPerson(E->Leader)) { continue; }
			FAIScored Picked;
			if (XWAIUtility::PickAmong(World, E->Leader, MethodDecision, [](const FAICandidate&) { return true; }, (uint32)Id, Picked)) { XWErrands::SetMethod(World, Id, Picked.Candidate.Id); }
		}
	}
}

void RunTurn(FXWWorld& World, const FRuleSkip& Skip)
{
	if (!World.AIParams.bRuleAI) { return; }
	TGuardValue<const FRuleSkip*> SkipGuard(ActiveSkip(), Skip.Picks.Num() > 0 ? &Skip : nullptr);   // 大模型挑的（L8b-2）
	PicksUsed().Reset();
	PickErrandMethods(World);   // 办敕令挑做法（L8b-3）

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
	for (FCivilizationHandle Civ : Civs)
	{
		if (!World.GetEntities().FindCivilization(Civ)) { continue; }

		// 王先下：城主看得到王这回合刚下的令（城主局面的 kingOrders）
		double Start = FPlatformTime::Seconds();
		const FCivObservation CivObs = XWObserve::ObserveCivilization(World, Civ);
		World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
		const bool bPlayer = World.IsPlayerControlled(Civ);   // 玩家操控的犹格文明（A-2）：王和城主等玩家下令
		if (CivObs.Issuer.IsSet() && !Skip.Kings.Contains(Civ) && !bPlayer)   // 大模型管了的王不再替他下（g2）
		{
			TArray<FXWCommand> Orders;
			XW_TICK(DecideKing(World, CivObs, Orders, &Skip));
			XW_TICK(Issue(World, Civ, Orders));
			XW_TICK(XWAIDecisions::RunCourt(World, Civ));   // 外交态度、朱批、敕令（第一版落地 L8c5：别国的王用主角那一套）
		}

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle City : Cities)
		{
			if (!World.GetCities().Find(City)) { continue; }   // 前面的指令可能让城没了（摧毁、迁徙易主）
			if (Skip.Governors.Contains(City) || (bPlayer && !World.bAutopilot && World.GetCities().Find(City)->bIsCapital)) { continue; }   // 托管长跑（L8c5b）：首都也照城主树排   // 大模型管了的城主（g2）、主角的城（就是首都，玩家排产；犹格别的城城主排，第一版落地 L4-7）
			Start = FPlatformTime::Seconds();
			const FCityObservation CityObs = XWObserve::ObserveCity(World, City);
			World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
			if (!CityObs.Issuer.IsSet()) { continue; }
			TArray<FXWCommand> Orders;
			XW_TICK(DecideGovernor(World, CityObs, World.GetRandom(EXWRandom::Rules), Orders, &Skip));
			XW_TICK(Issue(World, Civ, Orders));
		}

		// 普通人最后：看得到王和城主这回合下的令（AI 第 d 步）
		const double PeopleStart = FPlatformTime::Seconds();
		XW_TICK(RunPeople(World, Civ, Skip));
		XW_TICK(XWAIDecisions::RunGoals(World, Civ));   // 个人目标（第一版落地 L8c4）
		XW_TICK(XWAssassins::RunPrivatePlots(World, Civ));   // 私下暗害（第一版落地 L8c6-8：年头，复仇对着的人恨到线就自己雇人）
		World.RuleObserveSeconds += FPlatformTime::Seconds() - PeopleStart;
	}

	// 交战区域里轮到本文明的人：替他出手或撤（f1）；所有文明的普通人都动完以后统一跑
	const double BattleStart = FPlatformTime::Seconds();
	XW_TICK(RunBattles(World, Skip));
	World.RuleObserveSeconds += FPlatformTime::Seconds() - BattleStart;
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

	/**
	 * 献祭（玩家介入 D-2c / D-3d）：王 / 城主从自己管的候选里挑，一个主持者、一个祭品各一场。
	 * 先做手上的神谕：能推进它、国库神性（减去本国进行中的仪式还要付的）够付全程的，挑到够数为止；
	 * 节制牌献本国的人要先挑人口超住房的城（本国都不超才随便哪座）。
	 * 再照常：够祈愿全程 ×「祈愿留钱倍数」就祈愿（那座城安宁度不够需求选安宁，否则产出），否则血饲；血饲没开时祈愿够付全程也献。
	 * 本国的人、供品只在神谕要时献；不带奇珍。不献的倒下的敌人照旧由普通人处决
	 */
	void DecideSacrifice(const FXWWorld& World, const TArray<FXWCommand>& Actions, FCivilizationHandle CivHandle, TArray<FXWCommand>& Out)
	{
		// 献上（第一版落地 L5b）：手上的主线神谕要献上时，从候选里献一个（倒下的敌人、怪物先，档 1~2 也可以献库里的东西；不献本国的人）
		bool bPerson = false;
		if (!XWOracles::WantsOffer(World, CivHandle, &bPerson)) { return; }
		const FXWCommand* Pick = nullptr;
		for (const FXWCommand& C : Actions)
		{
			if (C.Verb != ECommandVerb::Sacrifice) { continue; }
			if (C.Target.IsSet()) { Pick = &C; break; }
			if (!bPerson && !Pick) { Pick = &C; }
		}
		if (Pick) { Order(Out, *Pick, XWText::Str(TEXT("Rule.Why.ForOracle"))); }
	}


	/**
	 * 外交第一版（用户 2026-10-04 定）：不宣战、不戒备；交战中厌战过线就提议和；
	 * 对方提议和：不是自己宣的仗就同意，自己宣的厌战过线才同意，否则拒绝；
	 * 能派代表团就派（派完国库留够钱）；交易不主动提，别人提的按估价答（玩家介入 E-4a：收到 − 给出够门槛就同意，索要一律拒绝）。
	 */
	void DecideDiplomacy(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, float DelegationGold, TArray<FXWCommand>& Out)
	{
		const float Line = XWAIRules::GetThreshold(TEXT("PeaceWarWeariness"));
		const bool bWeary = Obs.WarWeariness >= Line;   // 本国的人悲痛 + 绝望的平均（重做落地 1g-2）
		for (const FObservedCiv& Other : Obs.Others)
		{
			if (Other.bTheyOfferPeace)
			{
				const bool bTerms = XWPacts::GetPeaceTermsCost(World, Other.Handle, Obs.Civ) > 0.0f;   // 议和带条款（L7a-7）：要我割地赔款的，厌战过线才答应
				const bool bAccept = bTerms ? bWeary : (!Other.bWeDeclared || bWeary);
				if (const FXWCommand* C = FindAction(Obs.Actions, bAccept ? ECommandVerb::AcceptPeace : ECommandVerb::RejectPeace, Other.Handle))
				{
					Order(Out, *C, bAccept ? (Other.bWeDeclared ? XWText::Fmt(TEXT("Rule.Why.WarWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1)) : XWText::Str(TEXT("Rule.Why.NotOurWar")))
						: XWText::Fmt(TEXT("Rule.Why.OurWarNotWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1), TEXT("Line"), XWText::Num(Line, 1)));
				}
			}
			else if (bWeary && !Other.bWeOfferPeace)
			{
				if (const FXWCommand* C = FindAction(Obs.Actions, ECommandVerb::ProposePeace, Other.Handle))
				{
					Order(Out, *C, XWText::Fmt(TEXT("Rule.Why.WarWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1)));
				}
			}
		}

		// 代表团：按候选顺序派，派完国库至少留够
		const float Reserve = XWAIRules::GetThreshold(TEXT("DelegationGoldReserve"));
		float Gold = XWHoldings::Get(World, FHolder::Treasury(Obs.Civ), EYieldType::Gold);
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::SendDelegation) { continue; }
			const float Cost = DelegationGold;
			if (Gold - Cost < Reserve) { break; }
			Gold -= Cost;
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Delegation"), TEXT("Gold"), XWText::Num(Gold)));
		}

		// 交易：别人提的按估价答（E-4a）
		for (const TPair<FCivilizationHandle, FDealOffer>& Offer : Obs.OffersToMe)
		{
			const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Obs.Civ, Offer.Key, Offer.Value.Gives, Offer.Value.Wants, Offer.Value.bDemand);
			const FXWCommand* C = Obs.Actions.FindByPredicate([&](const FXWCommand& X) { return X.Verb == ECommandVerb::AnswerDeal && X.TargetCiv == Offer.Key && X.bFlag == V.bAccept; });
			if (!C && V.bAccept) { C = Obs.Actions.FindByPredicate([&](const FXWCommand& X) { return X.Verb == ECommandVerb::AnswerDeal && X.TargetCiv == Offer.Key && !X.bFlag; }); }   // 同意过不了检查就拒绝
			if (C) { Order(Out, *C, V.Why); }
		}
	}

	// ---------------- 城主（c3） ----------------

	FCivilizationHandle Obs_Civ(const FXWWorld& World, const FCityObservation& Obs)
	{
		const FCity* City = World.GetCities().Find(Obs.City);
		return City ? City->Civilization : FCivilizationHandle();
	}

	/** 产出按本国的产出权重折算（定了方针就按方针调，g5d） */
	float YieldValue(const FYields& Y, const FCivilization* Civ) { return XWAIRules::WeightedYield(Y, Civ); }

	/** 排产：队列空了才排一项（用户定甲）。修复固定高分；建筑、区域、神迹按价值 ÷ 生产力花费 */
	/** 排产的候选与估分（城主排产、营建献策共用，L4-8 从排产里拆出来）：按先后交给 Consider */
	void ForEachProductionOption(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TFunctionRef<void(const FXWCommand&, float, const FString&)> Consider)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);
		const float RepairScore = XWAIRules::GetThreshold(TEXT("RepairScore"));
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb == ECommandVerb::EnqueueRepair) { Consider(C, RepairScore, XWText::Str(TEXT("Rule.Why.RepairFirst"))); }
		}

		const bool bHousingTight = Obs.Population >= Obs.Housing - 1.0f;
		const float HousingWeight = XWAIRules::GetThreshold(bHousingTight ? TEXT("HousingTightWeight") : TEXT("HousingLooseWeight"));
		const FCityMorale Morale = XWSerenity::ComputeCityMorale(Obs.City, World);
		const bool bUneasy = Morale.Level >= ESerenityLevel::Uneasy;   // 城不安（缺安宁）：安宁、娱乐类的建筑加分（第一版落地 L8c6-3，B8）
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::EnqueueBuilding) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			if (!Def || Def->ProductionCost <= 0.0f) { continue; }
			float Value = YieldValue(XWBuildingModifiers::GetOwnYields(Def->Id), Civ) + XWBuildingModifiers::GetOwnValue(Def->Id, TEXT("Housing")) * HousingWeight;
			FString Why = XWText::Fmt(TEXT("Rule.Why.BuildingValue"), TEXT("Building"), FText::FromString(Def->DisplayName), TEXT("Value"), XWText::Num(Value, 1));
			if (bThreat && XWBuildingModifiers::GetOwnValue(Def->Id, TEXT("WallReduction")) > 0.0f)
			{
				Value += XWAIRules::GetThreshold(TEXT("WallBonus"), Civ);
				Why += XWText::Str(TEXT("Rule.Why.NeedWalls"));
			}
			if (bHousingTight && XWBuildingModifiers::GetOwnValue(Def->Id, TEXT("Housing")) > 0.0f) { Why += XWText::Fmt(TEXT("Rule.Why.HousingTight"), TEXT("Population"), XWText::Int(Obs.Population), TEXT("Housing"), XWText::Num(Obs.Housing)); }
			if (const float Calm = XWBuildingModifiers::GetOwnValue(Def->Id, TEXT("Serenity")); bUneasy && Calm > 0.0f)
			{
				Value += Calm * XWAIRules::GetThreshold(TEXT("UnrestSerenityWeight"), Civ);
				Why += XWText::Fmt(TEXT("Rule.Why.CityUneasy"), TEXT("Level"), FText::FromString(GetSerenityLevelName(Morale.Level)));
			}
			Consider(C, Value / Def->ProductionCost, Why);
		}

		const float DistrictCost = XWProduction::MakeDistrictItem(EDistrictType::HolySite, INDEX_NONE).ProductionCost;
		for (const FPlacementParts& Parts : Obs.DistrictSites)
		{
			const FName Id(GetDistrictTypeId(Parts.DistrictType));
			const float Base = XWAIRules::GetWeight(TEXT("DistrictPriority"), Id, 0.0f, Civ);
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
				const float Adj = YieldValue(XWAdjacency::Compute(Probe, World.GetMap(), World.GetGrid(), World.GetDistricts()), Civ);
				if (Adj > BestAdj) { BestAdj = Adj; BestTile = Tile; }
			}
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueDistrict;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Id;
			C.Tile = BestTile;
			Consider(C, Base / FMath::Max(1.0f, DistrictCost), XWText::Fmt(TEXT("Rule.Why.District"), TEXT("District"), FText::FromString(GetDistrictTypeName(Parts.DistrictType)), TEXT("Base"), XWText::Num(Base), TEXT("Adjacency"), XWText::Num(BestAdj, 1)));
		}

		const float WonderBase = XWAIRules::GetThreshold(TEXT("WonderScore"), Civ);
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
			Consider(C, WonderBase / FMath::Max(1.0f, Def->ProductionCost), XWText::Fmt(TEXT("Rule.Why.Wonder"), TEXT("Wonder"), FText::FromString(Def->DisplayName)));
		}
	}

	/** 城主照不照建城规划（L4-8，N5a 甲）：按意愿（含集权项）——照做档照；讨价还价档这一年拨过款才照；推脱、抗旨档不照 */
	bool FollowsPlan(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, City);
		if (!Governor.IsSet() || Governor == World.GetRulerOf(City.Civilization)) { return true; }
		const FObedienceParams& Pa = XWParams::Get<FObedienceParams>();
		const float Will = XWAuthority::GetWill(World, Governor, City.Civilization) + Pa.CentralizationWill * (XWRegime::GetCentralization(World, City.Civilization) - 0.5f);
		if (Will >= Pa.ObeyLine) { return true; }
		if (Will < Pa.BargainLine) { return false; }
		const FCityRevenue* R = XWRevenue::Find(World, CityHandle);
		return R && R->LastSubsidyTurn != INDEX_NONE && World.GetCurrentTurn() - R->LastSubsidyTurn < FMath::Max(1, World.AgingParams.TurnsPerYear);
	}

	/** 规划里第一项现在能排的（区域、神迹要那一格还能放）；排上了返回 true */
	bool OrderFromPlan(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, TArray<FXWCommand>& Out)
	{
		const FCityPlan* Plan = XWCityPlans::Find(World, Obs.City);
		if (!Plan || Plan->Items.Num() == 0 || !FollowsPlan(World, Obs.City, City)) { return false; }
		for (const FCityPlanItem& I : Plan->Items)
		{
			FXWCommand C;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = I.Id;
			C.Tile = I.Tile;
			bool bCan = false;
			if (I.Kind == ECityPlanKind::Building)
			{
				const FXWCommand* A = Obs.Actions.FindByPredicate([&I](const FXWCommand& X) { return X.Verb == ECommandVerb::EnqueueBuilding && X.Id == I.Id; });
				if (A) { C = *A; bCan = true; }
			}
			else if (I.Kind == ECityPlanKind::District)
			{
				C.Verb = ECommandVerb::EnqueueDistrict;
				bCan = Obs.DistrictSites.ContainsByPredicate([&I](const FPlacementParts& P) { return FName(GetDistrictTypeId(P.DistrictType)) == I.Id && P.Tiles.Contains(I.Tile); });
			}
			else if (I.Kind == ECityPlanKind::Wonder)
			{
				C.Verb = ECommandVerb::EnqueueWonder;
				bCan = Obs.WonderSites.ContainsByPredicate([&I](const FPlacementParts& P) { return P.Wonder == I.Id && P.Tiles.Contains(I.Tile); });
			}
			if (bCan)
			{
				Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Plan"), TEXT("Item"), FText::FromString(XWCityPlans::Describe(I))));
				return true;
			}
		}
		return false;
	}

	void DecideProduction(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TArray<FXWCommand>& Out)
	{
		if (Obs.Queue.Num() > 0) { return; }
		if (OrderFromPlan(World, Obs, City, Out)) { return; }   // 王定的建城规划先排（L4-8）
		FXWCommand Best;
		float BestScore = -1.0f;
		FString BestWhy;
		ForEachProductionOption(World, Obs, City, bThreat, [&](const FXWCommand& C, float Score, const FString& Why)
		{
			if (Score > BestScore) { Best = C; BestScore = Score; BestWhy = Why; }
		});
		if (BestScore >= 0.0f) { Order(Out, Best, BestWhy); }
	}

	/** 营建献策：城主按自己的估分排一份规划（区域、建筑、神迹，高的先，同分按先后） */
	void SuggestPlan(const FXWWorld& World, FCityHandle CityHandle, TArray<FCityPlanItem>& Out)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FCityObservation Obs = XWObserve::ObserveCity(World, CityHandle);
		TArray<TPair<FCityPlanItem, float>> All;
		ForEachProductionOption(World, Obs, *City, false, [&All](const FXWCommand& C, float Score, const FString&)
		{
			FCityPlanItem I;
			I.Id = C.Id;
			I.Tile = C.Tile;
			if (C.Verb == ECommandVerb::EnqueueBuilding) { I.Kind = ECityPlanKind::Building; I.Tile = INDEX_NONE; }
			else if (C.Verb == ECommandVerb::EnqueueDistrict) { I.Kind = ECityPlanKind::District; }
			else if (C.Verb == ECommandVerb::EnqueueWonder) { I.Kind = ECityPlanKind::Wonder; }
			else { return; }   // 修复不进规划
			All.Add({ I, Score });
		});
		Algo::StableSortBy(All, [](const TPair<FCityPlanItem, float>& X) { return -X.Value; });
		const int32 Max = FMath::Max(1, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("PlanSuggestItems"))));
		for (int32 I = 0; I < All.Num() && Out.Num() < Max; ++I) { Out.Add(All[I].Key); }
	}
	struct FPlanSuggesterHook { FPlanSuggesterHook() { XWCityPlans::SetSuggester(&SuggestPlan); } } GPlanSuggesterHook;

	/** 购买：只在急的时候买（用户定甲）——6 格内看得见敌人，用金币买城墙 */
	void DecidePurchase(const FCityObservation& Obs, bool bThreat, TArray<FXWCommand>& Out)
	{
		if (!bThreat) { return; }
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::Purchase || C.Slot != (int32)EPurchaseCurrency::Gold) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			if (Def && XWBuildingModifiers::GetOwnValue(Def->Id, TEXT("WallReduction")) > 0.0f)
			{
				Order(Out, C, XWText::Fmt(TEXT("Rule.Why.BuyUnderThreat"), TEXT("Item"), FText::FromString(Def->DisplayName)));
				return;
			}
		}
	}

	/** 这卷图在不在这个文明的城里（探查要求图在本文明城里） */
	bool IsMapOf(const FXWWorld& World, FItemHandle Map, FCivilizationHandle Civ)
	{
		const FItemInstance* Item = World.Items.Find(Map);
		if (!Item || Item->Where.Place != EItemPlace::City) { return false; }
		const FCity* City = World.GetCities().Find(Item->Where.City);
		return City && City->Civilization == Civ;
	}

	/** 本文明手里没探的图 + 各城正在做的「秘藏神启」项目（d5：城主挂这个项目的限量） */
	int32 HeldMapCount(const FXWWorld& World, FCivilizationHandle Civ)
	{
		int32 Count = 0;
		for (const FLeafSite& Site : World.Exploration.Leaves) { if (Site.Map.IsSet() && IsMapOf(World, Site.Map, Civ)) { ++Count; } }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle H : Cities)
		{
			if (const FCity* C = World.GetCities().Find(H))
			{
				for (const FActiveProject& P : C->Projects) { if (P.ProjectId == TEXT("HiddenOracle")) { ++Count; } }
			}
		}
		return Count;
	}

	/** 项目（打造除外）：要花的那种货币 ≥ 花费 × 留钱倍数才挂；「秘藏神启」手里的图够了就不挂 */
	bool WantsAppeasement(const FXWWorld& World, FCivilizationHandle CivHandle);

	void DecideProjects(const FXWWorld& World, const FCityObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::StartProject) { continue; }
			const FProjectDef* Def = XWProject::Find(C.Id);
			if (!Def) { continue; }
			if (C.Id == TEXT("HiddenOracle") && HeldMapCount(World, Obs_Civ(World, Obs)) >= (int32)XWAIRules::GetThreshold(TEXT("TreasureMapStockCap"))   // 图够了先探（d5）
				&& (HeldMapCount(World, Obs_Civ(World, Obs)) >= (int32)(XWAIRules::GetThreshold(TEXT("TreasureMapStockCap")) + XWAIRules::GetThreshold(TEXT("PromoteNeedExtraMaps"))) || !WantsAppeasement(World, Obs_Civ(World, Obs)))) { continue; }   // 有人晋升差安抚物：多挂几张（L8c6-5）
			const float Cost = Def->CostYield == EYieldType::Num ? 0.0f : XWProject::GetCostAmount(World, Obs_Civ(World, Obs), *Def);
			const float Have = Def->CostYield == EYieldType::Num ? 0.0f : XWHoldings::Get(World, FHolder::OfCity(Obs.City), Def->CostYield);   // 本城的库（L4-1）
			if (Def->CostYield != EYieldType::Num && Have < Cost * Times) { continue; }
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Project"), TEXT("Project"), FText::FromString(Def->DisplayName),
				TEXT("Yield"), FText::FromString(Def->CostYield == EYieldType::Num ? XWText::Str(TEXT("Rule.Why.Free")) : FString(GetYieldName(Def->CostYield))), TEXT("Have"), XWText::Num(Have), TEXT("Cost"), XWText::Num(Cost), TEXT("Times"), XWText::Num(Times)));
		}
	}

	/** 买地：每城每回合最多一格，地块价值最高的；够最低分、买完不低于留钱才买 */
	void DecideBuyTile(const FXWWorld& World, const FCityObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Obs_Civ(World, Obs));
		if (!Knowledge) { return; }
		const float Reserve = XWAIRules::GetThreshold(TEXT("BuyTileGoldReserve"), &Civ);
		const float MinValue = XWAIRules::GetThreshold(TEXT("BuyTileMinScore"));
		const float ResourceBonus = XWAIRules::GetThreshold(TEXT("ResourceBonus"));
		const float Gold = XWHoldings::Get(World, FHolder::OfCity(Obs.City), EYieldType::Gold);   // 本城的库（L4-1）
		const FXWCommand* Best = nullptr;
		float BestValue = -1.0f, BestCost = 0.0f;
		for (int32 I = 0; I < Obs.Actions.Num(); ++I)
		{
			const FXWCommand& C = Obs.Actions[I];
			if (C.Verb != ECommandVerb::BuyTile) { continue; }
			const float* Cost = Obs.ActionCosts.Find(I);
			if (!Cost || Gold - *Cost < Reserve) { continue; }
			const FObservedTile* Seen = Obs.Tiles.FindByPredicate([&C](const FObservedTile& T) { return T.Tile == C.Tile; });
			float Value = YieldValue(FYieldTable::GetPlaceholder().ComputeTileYields(Knowledge->GetBelievedMap(), C.Tile, &Civ.Progress), &Civ);
			if (Seen && !Seen->Resource.IsNone()) { Value += ResourceBonus; }
			if (Value > BestValue) { Best = &C; BestValue = Value; BestCost = *Cost; }
		}
		if (Best && BestValue >= MinValue)
		{
			Order(Out, *Best, XWText::Fmt(TEXT("Rule.Why.BuyTile"), TEXT("Value"), XWText::Num(BestValue, 1), TEXT("Cost"), XWText::Num(BestCost), TEXT("Left"), XWText::Num(Gold - BestCost)));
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
			if (P && P->MainGod == Obs.UnrestGod) { ++Converted; }
		}
		const float Ratio = (float)Converted / Obs.Population;
		const bool bPurge = Ratio <= XWAIRules::GetThreshold(TEXT("PurgeMaxRatio"));
		const FXWCommand* C = Obs.Actions.FindByPredicate([bPurge](const FXWCommand& X) { return X.Verb == (bPurge ? ECommandVerb::Purge : ECommandVerb::Migrate); });
		if (C)
		{
			Order(Out, *C, XWText::Fmt(TEXT("Rule.Why.Unrest"), TEXT("Converted"), XWText::Int(Converted), TEXT("Population"), XWText::Int(Obs.Population), TEXT("Choice"), FText::FromString(bPurge ? XWText::Str(TEXT("Rule.Why.Purge")) : XWText::Str(TEXT("Rule.Why.Migrate")))));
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
		Order(Out, C, XWText::Str(bBestInternational ? (C.bFlag ? TEXT("Rule.Why.RouteInternationalInfiltrate") : TEXT("Rule.Why.RouteInternational")) : (C.bFlag ? TEXT("Rule.Why.RouteDomesticInfiltrate") : TEXT("Rule.Why.RouteDomestic"))));
	}
}

namespace
{
	/** 选方略与教义（5c 起，取代选信条）：每一组（种类 + 组 + 时代）能选的里取 `AIWeight` 最高的，同分按表序；一回合能选几组就选几组 */
	void DecideMethods(const FCivObservation& Obs, TArray<FXWCommand>& Out)
	{
		TArray<const FXWCommand*> Best;   // 每组一条，按第一次出现的组的顺序
		TArray<const FRegimeMethodDef*> BestDef;
		for (const FXWCommand& C : Obs.Actions)   // 候选按方略表顺序：确定
		{
			if (C.Verb != ECommandVerb::ChooseMethod) { continue; }
			const FRegimeMethodDef* Def = XWRegime::FindMethod(C.Id);
			if (!Def) { continue; }
			const int32 Slot = BestDef.IndexOfByPredicate([Def](const FRegimeMethodDef* X) { return X->Kind == Def->Kind && X->Group == Def->Group && X->Era == Def->Era; });
			if (Slot == INDEX_NONE) { Best.Add(&C); BestDef.Add(Def); continue; }
			if (Def->AIWeight > BestDef[Slot]->AIWeight) { Best[Slot] = &C; BestDef[Slot] = Def; }
		}
		for (int32 I = 0; I < Best.Num(); ++I)
		{
			Order(Out, *Best[I], XWText::Fmt(TEXT("Rule.Why.Method"), TEXT("Name"), FText::FromString(BestDef[I]->DisplayName), TEXT("Score"), XWText::Num(BestDef[I]->AIWeight, 1)));
		}
		// 国策 L8c5 起走敕令「立国策」（King.Edict，分按王的倾向拉开，B2）
	}
}

namespace
{
	// ---- 王那棵树的叶子（AI g3d：原来 DecideKing 依次调的 3 段，顺序由 Content/XW/Data/AI/King.json 定） ----

	/** 决策点有大模型的答案就照答案下令（来源「大模型」，理由没写的补上答案的理由），返回 true；没有返回 false（g5a） */
	bool ApplyModelAnswer(const FRuleSkip* Skip, const FString& Key, TArray<FXWCommand>& Out)
	{
		const FModelAnswer* Answer = Skip ? Skip->Answers.Find(Key) : nullptr;
		if (!Answer) { return false; }
		for (FXWCommand Command : Answer->Commands)
		{
			Command.Source = ECommandSource::Model;
			if (Command.Reason.IsEmpty()) { Command.Reason = Answer->Reason; }
			Out.Add(MoveTemp(Command));
		}
		return true;
	}

	/** 王树的上下文：一个文明这回合 */
	struct FKingTreeContext
	{
		const FXWWorld& World;
		const FCivObservation& Obs;
		const FCivilization& Civ;
		TArray<FXWCommand>& Out;
		/** 大模型的答案（g5；没有就全走规则） */
		const FRuleSkip* Skip = nullptr;
	};

	/**
	 * 王每年送一次礼（补完 C3b-1，用户定）：本国城主、有职位的人里对王忠诚最低、且低于 `Tastes.AiGiftLoyaltyBelow` 的那个，
	 * 先送他喜欢的、国库有 `AiGiftLuxuryKeep` 份以上的奇珍，没有就送能补上他需求的东西；都没有不送
	 */
	void DecideGift(const FXWWorld& World, FCivilizationHandle CivHandle, TArray<FXWCommand>& Out)
	{
		if (!XWAging::IsNewYear(World)) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!King.IsSet() || !Civ) { return; }
		const FTasteParams& P = XWParams::Get<FTasteParams>();
		TArray<FPersonHandle> Candidates;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle C : Cities) { if (const FCity* City = World.GetCities().Find(C)) { Candidates.AddUnique(XWGovernor::GetGovernor(World, *City)); } }
		for (FPersonHandle H : Civ->People) { if (XWOffices::GetOffice(World, H)) { Candidates.AddUnique(H); } }   // 人员表序：确定性
		FPersonHandle Target;
		float Lowest = P.AiGiftLoyaltyBelow;
		for (FPersonHandle H : Candidates)
		{
			const FPerson* Q = World.GetEntities().FindPerson(H);
			if (!H.IsSet() || H == King || !Q || Q->IsMonster()) { continue; }
			const float Loyalty = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Loyalty"), FNetNode::Of(King));
			if (Loyalty < Lowest) { Lowest = Loyalty; Target = H; }
		}
		if (!Target.IsSet()) { return; }
		TArray<FGiftOption> Options;
		XWTastes::GetGiftOptions(World, King, Target, Options);
		const FGiftOption* Pick = Options.FindByPredicate([&P, Civ](const FGiftOption& O)
		{
			return !O.Luxury.IsNone() && (O.Tier == ETasteTier::Like || O.Tier == ETasteTier::Love) && Civ->ResourceStockpile.FindRef(O.Luxury) >= P.AiGiftLuxuryKeep;
		});
		if (!Pick) { Pick = Options.FindByPredicate([](const FGiftOption& O) { return O.Luxury.IsNone() && O.bFillsNeed; }); }
		if (!Pick) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::Gift;
		C.Issuer = King;
		C.Target = Target;
		C.Id = Pick->Luxury;
		C.Item = Pick->Item;
		C.Reason = XWText::Fmt(TEXT("Rule.Why.Gift"), TEXT("Loyalty"), XWText::Num(Lowest));
		Out.Add(C);
	}

	/** 王树的叶子：外交、信条是原来那一段原样调用；方针、研究 L8c4 起走效用选择节点（`XWAIDecisions`）；「做成」= 这一步多出了要下的令 */
	struct FKingLeaves
	{
		FKingLeaves()
		{
			auto Add = [](const TCHAR* Name, TFunction<void(FKingTreeContext&)> Fn, const TCHAR* Note)
			{
				XWAITree::RegisterLeaf(EAITreeKind::King, Name, EAITreeNodeType::Action, [Fn = MoveTemp(Fn)](void* C)
				{
					FKingTreeContext& X = *static_cast<FKingTreeContext*>(C);
					const int32 Before = X.Out.Num();
					Fn(X);
					return X.Out.Num() > Before;
				}, Note);
			};
			Add(TEXT("Diplomacy"), [](FKingTreeContext& X) { DecideDiplomacy(X.World, X.Obs, X.Civ, X.World.DiplomacyParams.DelegationGold, X.Out); }, TEXT("AITree.King.Diplomacy"));
			Add(TEXT("Methods"), [](FKingTreeContext& X) { DecideMethods(X.Obs, X.Out); }, TEXT("AITree.King.Methods"));
			Add(TEXT("Sacrifice"), [](FKingTreeContext& X) { DecideSacrifice(X.World, X.Obs.Actions, X.Obs.Civ, X.Out); }, TEXT("AITree.King.Sacrifice"));
			Add(TEXT("Gift"), [](FKingTreeContext& X) { DecideGift(X.World, X.Obs.Civ, X.Out); }, TEXT("AITree.King.Gift"));
		}
	};
	FKingLeaves GKingLeaves;

	/** 王树的决策点：按「王 + 文明 + 决策点」找大模型的答案（g5a） */
	struct FKingDecisions
	{
		FKingDecisions()
		{
			XWAITree::RegisterDecisionHandler(EAITreeKind::King, [](void* C, const FString& Decision)
			{
				const FKingTreeContext& X = *static_cast<FKingTreeContext*>(C);
				return ApplyModelAnswer(X.Skip, XWRules::ModelAnswerKey(EAITreeKind::King, X.Obs.Civ, Decision), X.Out);
			});
		}
	};
	FKingDecisions GKingDecisions;

	/** 王树的效用选择节点（第一版落地 L8c4）：方针、研究按游戏设计总纲重做，在 `XWAIDecisions` */
	struct FKingUtility
	{
		FKingUtility()
		{
			XWAITree::RegisterUtilityHandler(EAITreeKind::King, [](void* C, const FString& Decision)
			{
				FKingTreeContext& X = *static_cast<FKingTreeContext*>(C);
				return XWAIDecisions::RunKing(X.World, X.Obs, X.Civ, Decision, X.Out);
			});
		}
	};
	FKingUtility GKingUtility;
}

void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(Observation.Civ);
	if (!Civ) { return; }
	// 跑王那棵树（g3d，Content/XW/Data/AI/King.json）。
	// 政体、政令：系统自动处理（PickBestGovernment + AutoFillSlots），王不管（用户 2026-10-04 定甲）；
	// 图纸提前：不动，按系统原来的顺序研究（用户 2026-10-04 定：c2 乙、e 甲）
	FKingTreeContext Context{ World, Observation, *Civ, OutOrders, Skip };
	XWAITree::Run(EAITreeKind::King, &Context);
}

namespace
{
	/** 首都库里给下一次晋升留的安抚物（e4，用户定甲；重做落地 3c 按标签）：凡人 → 信徒那一份——配本文明主神途径（首项属性是主属性）、各不相同、品级正好的（句柄序） */
	TSet<FItemHandle> ReservedForPromotion(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock);

	/** 集市不挂给晋升留的安抚物（三级交易，L8c6b） */
	void HoldBackForPromotion(const FXWWorld& World, FCityHandle CityHandle, TArray<FItemHandle>& InOut)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const TSet<FItemHandle> Reserved = ReservedForPromotion(World, City->Civilization, InOut);
		InOut.RemoveAll([&Reserved](FItemHandle H) { return Reserved.Contains(H); });
	}
	struct FMarketHoldBackHook { FMarketHoldBackHook() { XWMarket::SetHoldBack(&HoldBackForPromotion); } } GMarketHoldBackHook;

	TSet<FItemHandle> ReservedForPromotion(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock)
	{
		TSet<FItemHandle> Out;
		const FName Pathway = XWRegime::GetGodPathwayOf(World, Civ);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Mortal);
		if (Pathway.IsNone() || !Cost) { return Out; }
		TSet<FName> Used;
		for (FItemHandle H : Stock)
		{
			if (Out.Num() >= Cost->Count) { break; }
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def || Def->Category != XWItems::GetAppeasementCategory() || It->Tier != (uint8)Cost->Tier) { continue; }
			if (!XWSequence::FitsPathway(Pathway, It->DefId) || Used.Contains(It->DefId)) { continue; }
			Used.Add(It->DefId);
			Out.Add(H);
		}
		return Out;
	}

	/** 本国有没有人下一次晋升要这一档的安抚物（打造挑安抚物，L8c6-6） */
	bool TierWantedForPromotion(const FXWWorld& World, const FCivilization& Civ, EAppeasementTier Tier)
	{
		for (FPersonHandle H : Civ.People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || World.GetPathwayOf(H).IsNone() || P->Rank >= ESequenceRank::QuasiGod) { continue; }
			const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
			if (Cost && Cost->Tier == Tier) { return true; }
		}
		return false;
	}

	float EquipValue(const FXWWorld& World, FItemHandle Item);

	/** 他在集市上买得起的、这一格最好的那件（三级交易，L8c6b）：金币 ≥ 价钱 ×「项目留钱倍数」；没有返回空 */
	FItemHandle BestBuyable(const FXWWorld& World, FPersonHandle H, EEquipSlot Slot, float* OutPrice = nullptr)
	{
		const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
		const FCityHandle City = Gold > 0.0f ? XWMarket::GetMarketOf(World, H) : FCityHandle();   // 没钱的不看集市
		if (!City.IsSet()) { return FItemHandle(); }
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));
		TArray<FItemHandle> Listed;
		XWMarket::GetListed(World, City, Listed);
		FItemHandle Best;
		float BestValue = 0.0f;
		for (FItemHandle Item : Listed)
		{
			const FItemInstance* It = World.Items.Find(Item);
			const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
			if (!Def || Def->Slot != Slot || EquipValue(World, Item) <= BestValue) { continue; }
			const float Price = XWMarket::GetPrice(World, City, Item, H);
			if (Price < 0.0f || Gold < Price * Times || !XWMarket::CheckBuy(World, H, Item).bOk) { continue; }
			Best = Item;
			BestValue = EquipValue(World, Item);
			if (OutPrice) { *OutPrice = Price; }
		}
		return Best;
	}

	/** 自己出钱打造的人（个人持有，第一版落地 L8c6-6，题 5 甲）：这座城里自己的金币够、这一格没穿或穿的比这件差的人里最有钱的；个人目标「敛财」的不出 */
	FPersonHandle PickPatron(const FXWWorld& World, const FCity& City, const FEquipmentDef& Def, float Gold, float Value)
	{
		FPersonHandle Best;
		float BestGold = Gold;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
			const float Have = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
			if (Have < BestGold) { continue; }
			const FItemHandle Worn = P->EquipSlots[(int32)Def.Slot];
			const FItemInstance* It = Worn.IsSet() ? World.Items.Find(Worn) : nullptr;
			float WornValue = 0.0f;
			if (It) { for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { WornValue += It->EquipmentBonus[A]; } }
			if (WornValue >= Value) { continue; }
			if (const FItemHandle Ready = BestBuyable(World, H, Def.Slot); Ready.IsSet() && EquipValue(World, Ready) >= Value) { continue; }   // 集市上有现成的就去买，不打（L8c6b）
			if (Have > BestGold || !Best.IsSet()) { Best = H; BestGold = Have; }
		}
		return Best;
	}

	/**
	 * 打造（e4）：观察层给了打造部件（有闲着的打造楼）才考虑；首都库没人穿的装备 ≥「装备存量上限」就不打。
	 * 解锁的装备里材料凑得齐（安抚物先扣掉给晋升留的；几件同一档、从高往低挑，无暇以上本国有人晋升要的留着，L8c6-6）、
	 * 出钱的人（城里自己出得起的人，否则国库）金币 ≥ 装备价 ×「项目留钱倍数」、过打造检查的，挑底值四维加值总和最高的（同分按装备表顺序）。奇珍：存量最多的
	 */
	void DecideCraft(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const FCraftParts& Parts = Obs.Craft;
		if (!Parts.bListed) { return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(City.Civilization);
		TArray<FItemHandle> Stock;
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Stock); }
		Stock.Sort();
		int32 Unworn = 0;
		for (FItemHandle H : Stock)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (It && XWEquipment::Find(It->DefId)) { ++Unworn; }
		}
		if (Unworn >= (int32)XWAIRules::GetThreshold(TEXT("EquipmentStockCap"), &Civ)) { return; }
		const TSet<FItemHandle> Reserved = ReservedForPromotion(World, City.Civilization, Stock);
		FDistrictHandle District;
		XWProject::CanStart(World, Obs.City, Parts.Project, &District);
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));

		const FEquipmentDef* BestDef = nullptr;
		FCraftOrder BestOrder;
		float BestValue = -1.0f;
		for (FName Id : Parts.Equipment)   // 装备表顺序
		{
			const FEquipmentDef* Def = XWEquipment::Find(Id);
			if (!Def) { continue; }
			float Value = 0.0f;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Value += Def->Bonus[A]; }
			if (Value <= BestValue) { continue; }
			// 谁出钱：城里有人自己出得起就他出（个人持有，L8c6-6），否则国库
			const FPersonHandle Patron = PickPatron(World, City, *Def, XWCrafting::GetGoldCost(Id) * Times, Value);
			if (!Patron.IsSet() && XWHoldings::Get(World, FHolder::Treasury(Obs_Civ(World, Obs)), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) * Times) { continue; }

			// 安抚物（第一版落地 L8c6-6）：按标签，几件同一档，从高档往低挑；无暇以上本国有人晋升要这一档的留给晋升；给晋升留的那几件不动（第 4 步 4c）
			FCraftOrder Craft;
			Craft.Equipment = Id;
			Craft.Patron = Patron;
			bool bOk = false;
			for (int32 Tier = (int32)EAppeasementTier::Num - 1; Tier >= (int32)EAppeasementTier::Common && !bOk; --Tier)
			{
				if (Tier >= (int32)EAppeasementTier::Flawless && TierWantedForPromotion(World, Civ, (EAppeasementTier)Tier)) { continue; }
				Craft.Appeasements.Reset();
				bOk = true;
				for (int32 Piece = 0; Piece < Def->Appeasements && bOk; ++Piece)
				{
					const EAttribute Want = XWEquipment::GetPieceAttribute(*Def, Piece);
					FItemHandle Pick;
					for (FItemHandle H : Parts.Appeasements)
					{
						if (Reserved.Contains(H) || Craft.Appeasements.Contains(H)) { continue; }
						const FItemInstance* It = World.Items.Find(H);
						if (It && XWEquipment::GetLeadAttribute(It->DefId) == Want && (int32)It->Tier == Tier) { Pick = H; break; }
					}
					if (Pick.IsSet()) { Craft.Appeasements.Add(Pick); } else { bOk = false; }
				}
			}
			if (!bOk) { continue; }

			// 奇珍：存量最多的（同量按部件顺序；套 6g-1 删了）
			FName Lux;
			float LuxStock = -1.0f;
			for (FName L : Parts.Luxuries)
			{
				const float Have = Civ.GetStockpile(L);
				if (Have < Def->LuxuryUnits) { continue; }
				if (Lux.IsNone() || Have > LuxStock) { Lux = L; LuxStock = Have; }
			}
			if (Lux.IsNone()) { continue; }
			Craft.Luxury = Lux;
			if (XWCrafting::Check(World, Obs.City, District, Craft) != ECraftCheck::Ok) { continue; }
			BestDef = Def;
			BestOrder = Craft;
			BestValue = Value;
		}
		if (!BestDef) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::StartProject;
		C.Issuer = Obs.Issuer;
		C.City = Obs.City;
		C.Id = Parts.Project;
		C.Ids = { BestOrder.Equipment, BestOrder.Luxury };
		C.Items = BestOrder.Appeasements;
		C.Target = BestOrder.Patron;
		const FPerson* Patron = World.GetEntities().FindPerson(BestOrder.Patron);
		Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Craft"), TEXT("Item"), FText::FromString(BestDef->Name), TEXT("Value"), XWText::Num(BestValue, 1),
			TEXT("Tier"), FText::FromString(GetGearTierName(XWCrafting::GetGearTier(World, BestOrder))))
			+ (Patron ? XWText::Fmt(TEXT("Rule.Why.CraftPatron"), TEXT("Name"), FText::FromString(Patron->Name)) : FString()));
	}
}

namespace
{
	/** 城出手打谁（f3）：候选里目标格上站着的敌人，看得到血的少的先，否则离市中心近的先，再按格号 */
	const FXWCommand* PickCityAttack(const FXWWorld& World, const FCityObservation& Obs)
	{
		const FCity* City = World.GetCities().Find(Obs.City);
		if (!City) { return nullptr; }
		const FXWCommand* Best = nullptr;
		float BestBlood = TNumericLimits<float>::Max();
		int32 BestDist = MAX_int32;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::CityAttack || C.Tile == INDEX_NONE) { continue; }
			const FObservedPerson* Target = Obs.People.FindByPredicate([&C](const FObservedPerson& O) { return O.Tile == C.Tile && O.bHostile && !O.bDowned; });
			if (!Target) { continue; }
			const float Blood = Target->bDivinityKnown ? Target->Divinity : TNumericLimits<float>::Max();
			const int32 Dist = World.GetGrid().GetDistance(City->CenterTile, C.Tile);
			if (Blood < BestBlood || (Blood == BestBlood && Dist < BestDist)) { Best = &C; BestBlood = Blood; BestDist = Dist; }
		}
		return Best;
	}
}

namespace
{
	// ---- 城主那棵树的叶子（AI g3c：原来 DecideGovernor 依次调的 8 段，顺序由 Content/XW/Data/AI/Governor.json 定） ----

	/** 城主树的上下文：一座城这回合 */
	struct FGovernorTreeContext
	{
		const FXWWorld& World;
		const FCityObservation& Obs;
		const FCity& City;
		const FCivilization& Civ;
		FRandomStream& Rand;
		TArray<FXWCommand>& Out;
		/** 大模型的答案（g5；没有就全走规则） */
		const FRuleSkip* Skip = nullptr;
		/** 城的局面里看不看得见站着的敌人：第一个要用的叶子再算（原来在开头算一次，排产和购买都用） */
		TOptional<bool> Threat;

		bool HasThreat()
		{
			if (!Threat.IsSet()) { Threat = Obs.People.ContainsByPredicate([](const FObservedPerson& P) { return P.bHostile && !P.bDowned; }); }
			return Threat.GetValue();
		}
	};

	/** 城主树的 8 个叶子：每个都是原来那一段原样调用；「做成」= 这一步多出了要下的令 */
	struct FGovernorLeaves
	{
		FGovernorLeaves()
		{
			auto Add = [](const TCHAR* Name, TFunction<void(FGovernorTreeContext&)> Fn, const TCHAR* Note)
			{
				XWAITree::RegisterLeaf(EAITreeKind::Governor, Name, EAITreeNodeType::Action, [Fn = MoveTemp(Fn)](void* C)
				{
					FGovernorTreeContext& X = *static_cast<FGovernorTreeContext*>(C);
					const int32 Before = X.Out.Num();
					Fn(X);
					return X.Out.Num() > Before;
				}, Note);
			};
			Add(TEXT("Production"), [](FGovernorTreeContext& X) { DecideProduction(X.World, X.Obs, X.City, X.HasThreat(), X.Out); }, TEXT("AITree.Governor.Production"));
			Add(TEXT("Purchase"), [](FGovernorTreeContext& X) { DecidePurchase(X.Obs, X.HasThreat(), X.Out); }, TEXT("AITree.Governor.Purchase"));
			Add(TEXT("Projects"), [](FGovernorTreeContext& X) { DecideProjects(X.World, X.Obs, X.Civ, X.Out); }, TEXT("AITree.Governor.Projects"));
			Add(TEXT("BuyTile"), [](FGovernorTreeContext& X) { DecideBuyTile(X.World, X.Obs, X.Civ, X.Out); }, TEXT("AITree.Governor.BuyTile"));
			Add(TEXT("UnrestOrders"), [](FGovernorTreeContext& X) { DecideUnrest(X.World, X.Obs, X.City, X.Out); }, TEXT("AITree.Governor.UnrestOrders"));
			Add(TEXT("TradeRoute"), [](FGovernorTreeContext& X) { DecideTradeRoute(X.World, X.Obs, X.City, X.Rand, X.Out); }, TEXT("AITree.Governor.TradeRoute"));
			Add(TEXT("Craft"), [](FGovernorTreeContext& X) { DecideCraft(X.World, X.Obs, X.City, X.Civ, X.Out); }, TEXT("AITree.Governor.Craft"));
			Add(TEXT("CityAttack"), [](FGovernorTreeContext& X)
			{
				if (const FXWCommand* Shot = PickCityAttack(X.World, X.Obs)) { Order(X.Out, *Shot, XWText::Str(TEXT("Rule.Why.CityShoots"))); }
			}, TEXT("AITree.Governor.CityAttack"));
		}
	};
	FGovernorLeaves GGovernorLeaves;

	/** 城主树的决策点：按「城主 + 城 + 决策点」找大模型的答案（g5a） */
	struct FGovernorDecisions
	{
		FGovernorDecisions()
		{
			XWAITree::RegisterDecisionHandler(EAITreeKind::Governor, [](void* C, const FString& Decision)
			{
				FGovernorTreeContext& X = *static_cast<FGovernorTreeContext*>(C);
				return ApplyModelAnswer(X.Skip, XWRules::ModelAnswerKey(EAITreeKind::Governor, X.Obs.City, Decision), X.Out);
			});
		}
	};
	FGovernorDecisions GGovernorDecisions;
}

void DecideGovernor(const FXWWorld& World, const FCityObservation& Obs, FRandomStream& Rand, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip)
{
	const FCity* City = World.GetCities().Find(Obs.City);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!City || !Civ) { return; }
	// 跑城主那棵树（g3c，Content/XW/Data/AI/Governor.json）；摧毁不在这里（f5：规则从来不下）
	FGovernorTreeContext Context{ World, Obs, *City, *Civ, Rand, OutOrders, Skip, {} };
	XWAITree::Run(EAITreeKind::Governor, &Context);
}


// ---------------- 普通人（第 d 步） ----------------

namespace
{
	bool IsTradeMerchant(const FXWWorld& World, FPersonHandle Person)
	{
		return World.TradeRoutes.ContainsByPredicate([Person](const FTradeRoute& R) { return R.Merchant == Person; });
	}

	/**
	 * 朝目标走一步：只在见过的格里寻路（用户 2026-10-04 定甲：见过的格地形已知，不读没去过的地方），
	 * 按本人移动规则、不穿城、不进不让进的领土、控制区同 `PlanPath`；
	 * 然后在这回合的「移动」候选里挑路上最远的那一格。走不了返回 false
	 */
	/**
	 * 收工原因（日语版 T-5d）：Code 是英文，进长跑读数「jobs ended」和日志；Text 是给人看的句子（文字表 `Rule.JobEnd.<Code>`），
	 * 跟着回城那条指令的理由进指令日志（主角「读心」看得见）。带内层原因的，Code 写成 `外层(内层)`
	 */
	struct FJobEnd
	{
		FString Code;
		FString Text;

		void Set(const TCHAR* InCode)
		{
			Code = InCode;
			Text = XWText::Str(*(FString(TEXT("Rule.JobEnd.")) + InCode));
		}
		void SetWith(const TCHAR* InCode, const FJobEnd& Inner)
		{
			Code = FString::Printf(TEXT("%s(%s)"), InCode, *Inner.Code);
			Text = XWText::Fmt(*(FString(TEXT("Rule.JobEnd.")) + InCode), TEXT("Why"), FText::FromString(Inner.Text));
		}
		void SetCount(const TCHAR* InCode, int32 Count)
		{
			Code = FString::Printf(TEXT("%s(%d)"), InCode, Count);
			Text = XWText::Fmt(*(FString(TEXT("Rule.JobEnd.")) + InCode), TEXT("Count"), XWText::Int(Count));
		}
	};

	bool MoveToward(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, int32 Goal, const FString& Why, TArray<FXWCommand>& Out, FJobEnd* OutFail = nullptr)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(P.Civilization);
		if (!Knowledge || !World.GetGrid().IsValidIndex(Goal)) { return false; }
		const FHexPathfinder Pathfinder(World.GetGrid(), World.GetMap());
		FPathRequest Request;
		Request.StartTile = P.TileIndex;
		Request.GoalTile = Goal;
		Request.CostParams = World.GetMovementParamsFor(Handle);
		Request.IsBlocked.BindLambda([&World, Knowledge, Handle, Goal, Start = P.TileIndex](int32 Tile)
		{
			if (Tile != Goal && World.IsCityCenter(Tile)) { return true; }
			if (!Knowledge->IsExplored(Tile)) { return true; }
			if (!XWDiplomacy::MayEnterTerritory(World, Handle, Tile)) { return true; }
			return Tile != Start && !(Tile == Goal && World.IsCityCenter(Tile)) && !World.CanStandAt(Handle, Tile);   // 现在站不进去的格（被占）绕开；目标是城中心时是去进城，不看
		});
		if (XWBattleState::IsNonCombatant(World, Handle)) { Request.IsInEnemyZoC.BindLambda([](int32) { return false; }); }
		else
		{
			Request.IsInEnemyZoC.BindLambda([&World, Handle](int32 Tile)
			{
				const FPerson* Viewer = World.GetEntities().FindPerson(Handle);
				return Viewer && XWMoveOrders::IsInHostileZoneOfControl(World, Tile, *Viewer);   // 含哨堡（L2a-5b）
			});
		}
		const FPathResult Path = Pathfinder.FindPath(Request);
		if (!Path.bSuccess) { if (OutFail) { OutFail->Set(TEXT("NoPath")); } return false; }
		for (int32 I = Path.Tiles.Num() - 1; I > 0; --I)
		{
			const FXWCommand* Move = Obs.Actions.FindByPredicate([Tile = Path.Tiles[I]](const FXWCommand& C) { return C.Verb == ECommandVerb::Move && C.Tile == Tile; });
			if (Move) { Order(Out, *Move, Why); return true; }
		}
		if (OutFail) { OutFail->Set(Path.Tiles.Num() > 1 && !Obs.Actions.ContainsByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::Move; }) ? TEXT("CannotMoveThisTurn") : TEXT("PathBlocked")); }
		return false;
	}

	/** 回最近的本国城：挨着就进城，否则朝它走 */
	void ReturnHome(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, const FString& Why, TArray<FXWCommand>& Out)
	{
		if (const FXWCommand* Enter = Obs.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::EnterCity; }))
		{
			Order(Out, *Enter, Why);
			return;
		}
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(P.Civilization, Cities);
		const FCity* Nearest = nullptr;
		int32 Best = MAX_int32;
		for (FCityHandle H : Cities)   // 注册表序：同距离取先登记的
		{
			const FCity* C = World.GetCities().Find(H);
			const int32 D = C ? World.GetGrid().GetDistance(C->CenterTile, P.TileIndex) : MAX_int32;
			if (D < Best) { Best = D; Nearest = C; }
		}
		if (Nearest) { MoveToward(World, Handle, P, Obs, Nearest->CenterTile, XWText::Fmt(TEXT("Rule.Why.GoHome"), TEXT("Why"), FText::FromString(Why), TEXT("City"), FText::FromString(Nearest->Name)), Out); }
	}

	bool DoImprove(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool DoFoundCity(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool DoExplore(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool DoPreach(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool DoTrial(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool EnoughToFight(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Enemy, int32 EnemyTile);
	bool TryExecute(FXWWorld& World, FPersonHandle H, FRuleStats& Stats);
	bool DoExpedition(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	FPersonHandle FindTargetNear(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, int32* OutTile);
	bool TryCapture(FXWWorld& World, FPersonHandle H, FRuleStats& Stats);
	bool DoRescue(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool TryFight(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, bool& bOutAttacked, const FBattleIntent* Intent = nullptr);

	// ---- 普通人那棵树的叶子（AI g3a：原来的 DecidePerson 原样拆成五段，顺序由 Content/XW/Data/AI/Person.json 定） ----

	/** 普通人树的上下文：一个地图上的人这回合 */
	struct FPersonTreeContext
	{
		FXWWorld& World;
		FPersonHandle Handle;
		const FPerson& P;
		FRuleStats& Stats;
		TArray<FXWCommand>& Out;
		/** 局面：第一个要用的叶子再算，之后复用（默认顺序下和原来一样，在处决、占城都没做成之后算） */
		TOptional<FPersonObservation> Obs;

		const FPersonObservation& GetObs()
		{
			if (!Obs.IsSet()) { Obs.Emplace(XWObserve::ObservePerson(World, Handle)); }
			return Obs.GetValue();
		}
	};

	/** 叶子「遇敌应对」：这么近看得见站着的敌人、又没在交战时——出征的人附近人够就打、不够接着走（不算做成）；别的人附近人够就打，不够放下工作回城 */
	bool PersonOnThreat(FPersonTreeContext& C)
	{
		FXWWorld& World = C.World;
		const FPerson& P = C.P;
		const FPersonObservation& Obs = C.GetObs();
		FPersonJob* Job = World.PersonJobs.Find(C.Handle);

		// 遇敌回撤：这么近看得见站着的敌人、又没在交战，就放下工作回城（第 d 步不打仗）
		const int32 Danger = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"));
		// 威胁：站着的敌对的人或怪物；无国籍的凡人（营地里的族人）不打人，不算（2026-10-26 用户定甲）
		auto IsThreat = [](const FObservedPerson& O) { return O.bHostile && !O.bDowned && (O.bMonster || O.Civilization.IsSet()); };
		const bool bThreat = Obs.People.ContainsByPredicate([&World, &P, Danger, &IsThreat](const FObservedPerson& O)
		{
			return IsThreat(O) && World.GetGrid().GetDistance(O.Tile, P.TileIndex) <= Danger;
		});
		if (bThreat && Job && Job->Kind == EPersonJobKind::Expedition)
		{
			// 出征的人不撤（f4 用户定甲）：路上碰到别的敌人，附近人够就打，不够就接着按出征走
			int32 TargetTile = INDEX_NONE;
			const FPersonHandle Target = FindTargetNear(World, P.Civilization, Job->TargetTile, &TargetTile);
			const FObservedPerson* Other = nullptr;
			for (const FObservedPerson& O : Obs.People)
			{
				if (!IsThreat(O) || O.Handle == Target || World.GetGrid().GetDistance(O.Tile, P.TileIndex) > Danger) { continue; }
				if (!Other || World.GetGrid().GetDistance(O.Tile, P.TileIndex) < World.GetGrid().GetDistance(Other->Tile, P.TileIndex)) { Other = &O; }
			}
			if (Other && EnoughToFight(World, P.Civilization, Other->Handle, Other->Tile))
			{
				bool bAttacked = false;
				if (TryFight(World, C.Handle, C.Stats, bAttacked)) { return true; }
			}
			return false;
		}
		if (!bThreat) { return false; }
		// 附近本国人够打最近那个敌人（按它的档，f1 用户定乙）就不撤，直接打；工作留着
		const FObservedPerson* Nearest = nullptr;
		for (const FObservedPerson& O : Obs.People)
		{
			if (!IsThreat(O)) { continue; }
			if (!Nearest || World.GetGrid().GetDistance(O.Tile, P.TileIndex) < World.GetGrid().GetDistance(Nearest->Tile, P.TileIndex)) { Nearest = &O; }
		}
		if (Nearest && EnoughToFight(World, P.Civilization, Nearest->Handle, Nearest->Tile))
		{
			bool bAttacked = false;
			if (TryFight(World, C.Handle, C.Stats, bAttacked)) { ++C.Stats.StoodGround; return true; }
		}
		if (Job) { World.PersonJobs.Remove(C.Handle); ++C.Stats.Retreated; }
		ReturnHome(World, C.Handle, P, Obs, XWText::Str(TEXT("Rule.Why.EnemyNearGoHome")), C.Out);
		return true;
	}

	/** 叶子「按工作做」：有工作就按工作做；做完或做不了就放下工作回城（都算做成）。没工作不算做成 */
	/** 这座城还缺多少驻军强度（城里没人心向别国就不缺） */
	float GarrisonShortfall(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCityGarrison G = XWLoyalty::GetGarrison(CityHandle, World);
		return G.Leaning > 0 ? XWAIRules::GetThreshold(TEXT("GarrisonStrengthPerLeaning")) * (float)G.Leaning - G.Strength : 0.0f;
	}

	/** 驻守（1e-2c-3）：往要驻守的城走，到城边就进城；城不是本国的了、或不缺驻军了就收工 */
	bool DoGarrison(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutEnd)
	{
		const FCity* City = World.GetCities().Find(Job.TargetCity);
		if (!City || City->Civilization != P.Civilization) { OutEnd.Set(TEXT("ClaimedByOther")); return false; }
		if (GarrisonShortfall(World, Job.TargetCity) <= 0.0f) { OutEnd.Set(TEXT("GarrisonEnough")); return false; }
		if (World.GetGrid().GetDistance(P.TileIndex, City->CenterTile) <= 1)
		{
			if (const FXWCommand* Enter = Obs.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::EnterCity; }))
			{
				Order(Out, *Enter, XWText::Str(TEXT("Rule.Why.Garrison")));
				return true;
			}
			OutEnd.Set(TEXT("PathBlocked"));
			return false;
		}
		return MoveToward(World, Handle, P, Obs, City->CenterTile, XWText::Str(TEXT("Rule.Why.Garrison")), Out, &OutEnd);
	}

	bool DoScout(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);

	bool PersonDoJob(FPersonTreeContext& C)
	{
		FXWWorld& World = C.World;
		const FPersonHandle Handle = C.Handle;
		const FPerson& P = C.P;
		FRuleStats& Stats = C.Stats;
		TArray<FXWCommand>& Out = C.Out;
		FPersonJob* Job = World.PersonJobs.Find(Handle);
		if (!Job) { return false; }
		const FPersonObservation& Obs = C.GetObs();
		const EPersonJobKind Job_KindCopy = Job->Kind;
		bool bHandled = false;
		FJobEnd WhyEnd;
		WhyEnd.Set(TEXT("NotImplemented"));
		switch (Job->Kind)
		{
		case EPersonJobKind::Improve:   bHandled = DoImprove(World, Handle, P, Obs, *Job, Out, WhyEnd); break;
		case EPersonJobKind::FoundCity: bHandled = DoFoundCity(World, Handle, P, Obs, *Job, Out, WhyEnd); break;
		case EPersonJobKind::Explore:   bHandled = DoExplore(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); break;
		case EPersonJobKind::Preach:    bHandled = DoPreach(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); break;
		case EPersonJobKind::Trial:     bHandled = DoTrial(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); break;
		case EPersonJobKind::Rescue:    bHandled = DoRescue(World, Handle, P, Obs, *Job, Out, WhyEnd); break;
		case EPersonJobKind::Expedition: bHandled = DoExpedition(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); break;
		case EPersonJobKind::Garrison:  bHandled = DoGarrison(World, Handle, P, Obs, *Job, Out, WhyEnd); break;
		case EPersonJobKind::Scout:     bHandled = DoScout(World, Handle, P, Obs, *Job, Out, WhyEnd); break;   // 探路（L8c6-4：别国也派）
		default: break;   // 其余工作 d3 起逐种加
		}
		if (bHandled) { return true; }
		World.PersonJobs.Remove(Handle);   // 做完或做不了：放下工作回城
		++Stats.JobEnds.FindOrAdd(FString::Printf(TEXT("%s: %s"), GetPersonJobKindId(Job_KindCopy), *WhyEnd.Code));
		ReturnHome(World, Handle, P, Obs, WhyEnd.Text, Out);
		return true;
	}

	// ---------------- 托管（玩家介入 A-7d） ----------------

	/** 自动探索的边缘：见过、不是水、挨着没探索过的格 */
	bool IsScoutFrontier(const FXWWorld& World, const FCivilizationKnowledge& Known, int32 Tile)
	{
		if (Tile == INDEX_NONE || !Known.IsExplored(Tile) || World.GetMap().GetTile(Tile).IsWater()) { return false; }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(Tile, Around);
		return Around.ContainsByPredicate([&Known](int32 N) { return !Known.IsExplored(N); });
	}

	/** 「自动探索最远」格以内的边缘，近的在前（同距离按格序）；最多 16 个 */
	TArray<int32> ScoutCandidates(const FXWWorld& World, const FPerson& P, int32 Exclude)
	{
		TArray<int32> Out;
		const FCivilizationKnowledge* Known = World.GetKnowledge(P.Civilization);
		if (!Known || !P.IsOnMap()) { return Out; }
		const int32 Radius = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("AutoScoutMaxDistance")));
		for (int32 R = 1; R <= Radius && Out.Num() < 16; ++R)
		{
			TArray<int32> Ring;
			World.GetGrid().GetRing(P.TileIndex, R, Ring);
			Ring.Sort();
			for (int32 Tile : Ring) { if (Tile != Exclude && IsScoutFrontier(World, *Known, Tile) && Out.Num() < 16) { Out.Add(Tile); } }
		}
		return Out;
	}

	/** 自动探索这一回合：目标还是边缘就接着走；否则从近到远挑一个走得到的边缘（断崖上的高台走不上去就换下一个）；一个都走不到就停 */
	bool DoScout(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		if (P.MovementLeft <= 0.0f) { return true; }
		const FCivilizationKnowledge* Known = World.GetKnowledge(P.Civilization);
		if (!Known) { OutWhyEnd.Set(TEXT("NoKnowledge")); return false; }
		if (Job.TargetTile != P.TileIndex && IsScoutFrontier(World, *Known, Job.TargetTile)
			&& MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Str(TEXT("Rule.Why.AutoScout")), Out)) { return true; }
		for (int32 Tile : ScoutCandidates(World, P, P.TileIndex))
		{
			if (MoveToward(World, Handle, P, Obs, Tile, XWText::Str(TEXT("Rule.Why.AutoScout")), Out)) { Job.TargetTile = Tile; return true; }
		}
		OutWhyEnd.Set(TEXT("NothingToScout"));
		return false;
	}

	/** 托管的人遇险：「遇敌回撤距离」以内（也在观察半径内）正看着的格上有站着的敌人。托管途中停下、下令托管那一刻都看这一条（A-7d） */
	bool DelegateThreatNear(const FXWWorld& World, FPersonHandle Handle, const FPerson& P)
	{
		const FCivilizationKnowledge* Known = World.GetKnowledge(P.Civilization);
		if (!Known || !P.IsOnMap()) { return false; }
		const int32 Danger = FMath::Min((int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")), World.AIParams.ObsRadius);
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(P.TileIndex, Danger, Disk);
		for (int32 Tile : Disk)
		{
			if (!Known->IsVisible(Tile)) { continue; }
			for (FPersonHandle Other : World.GetOccupancy().GetPeopleAt(Tile))
			{
				const FPerson* O = World.GetEntities().FindPerson(Other);
				if (Other != Handle && O && !O->IsIncapacitated() && XWRelations::AreHostile(World, P, *O)) { return true; }
			}
		}
		return false;
	}

	/** 托管的人这回合做什么：遇险或做完一件就放下工作、原地停下（不回城、不打），等玩家 */
	void RunDelegated(FXWWorld& World, FPersonHandle Handle, const FPerson& P, FRuleStats& Stats, TArray<FXWCommand>& Out)
	{
		FPersonJob* Job = World.PersonJobs.Find(Handle);
		if (!Job) { return; }
		const FPersonObservation Obs = XWObserve::ObservePerson(World, Handle);
		const bool bThreat = DelegateThreatNear(World, Handle, P);
		FJobEnd WhyEnd;
		bool bGoing = false;
		if (bThreat) { WhyEnd.Set(TEXT("ThreatNearby")); }
		else
		{
			const FPersonJob& J = *Job;
			auto DoneEvent = [&World, Handle, &J](EWorldEventKind Kind) -> const FWorldEvent*
			{
				return World.RecentEvents.FindByPredicate([Handle, &J, Kind](const FWorldEvent& E)
				{
					return E.Kind == Kind && E.Person == Handle && E.Turn >= J.SinceTurn && (Kind != EWorldEventKind::TrialDone || E.Id == J.Id);
				});
			};
			switch (Job->Kind)
			{
			case EPersonJobKind::Scout: bGoing = DoScout(World, Handle, P, Obs, *Job, Out, WhyEnd); break;
			case EPersonJobKind::Explore:   // 挖宝：那一处结算了（站在那格上、藏宝点没了）就停
				if (P.TileIndex == Job->TargetTile && !World.Exploration.Leaves.ContainsByPredicate([&J](const FLeafSite& S) { return S.Tile == J.TargetTile; })) { WhyEnd.Set(TEXT("ExploredOne")); }
				else { bGoing = DoExplore(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); }
				break;
			case EPersonJobKind::Preach:    // 传教：判定一次就停（AI 会接着传，托管不接着传）
				if (const FWorldEvent* E = DoneEvent(EWorldEventKind::PreachDone)) { WhyEnd.SetCount(TEXT("PreachChecked"), E->Count); }
				else { bGoing = DoPreach(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); }
				break;
			case EPersonJobKind::Trial:     // 闯神迹：闯一次就停（只他一个人）
				if (const FWorldEvent* E = DoneEvent(EWorldEventKind::TrialDone)) { WhyEnd.Set(E->Count == 2 ? TEXT("TriedCleared") : E->Count == 1 ? TEXT("TriedPassedStage") : TEXT("TriedFailed")); }
				else { bGoing = DoTrial(World, Handle, P, Obs, *Job, Stats, Out, WhyEnd); }
				break;
			case EPersonJobKind::Rescue:    // 救人：那一格没有倒下的本国人了（救回或死了）就停
				bGoing = DoRescue(World, Handle, P, Obs, *Job, Out, WhyEnd);
				break;
			default: WhyEnd.Set(TEXT("DelegateNotImplemented")); break;
			}
		}
		if (bGoing) { return; }
		const EPersonJobKind Kind = Job->Kind;
		World.PersonJobs.Remove(Handle);
		++Stats.JobEnds.FindOrAdd(FString::Printf(TEXT("Delegated %s: %s"), GetPersonJobKindId(Kind), *WhyEnd.Code));
		UE_LOG(LogTemp, Log, TEXT("[XW] %s delegated job %s stopped: %s"), *P.Name, GetPersonJobKindId(Kind), *WhyEnd.Code);
	}

	/** 普通人树的五个叶子（g3a）：名字就是树文件里写的 Leaf */
	struct FPersonLeaves
	{
		FPersonLeaves()
		{
			auto Ctx = [](void* C) -> FPersonTreeContext& { return *static_cast<FPersonTreeContext*>(C); };
			XWAITree::RegisterLeaf(EAITreeKind::Person, TEXT("Execute"), EAITreeNodeType::Action,
				[Ctx](void* C) { FPersonTreeContext& X = Ctx(C); return TryExecute(X.World, X.Handle, X.Stats); },
				TEXT("AITree.Person.Execute"));
			XWAITree::RegisterLeaf(EAITreeKind::Person, TEXT("CaptureCity"), EAITreeNodeType::Action,
				[Ctx](void* C) { FPersonTreeContext& X = Ctx(C); return TryCapture(X.World, X.Handle, X.Stats); },
				TEXT("AITree.Person.CaptureCity"));
			XWAITree::RegisterLeaf(EAITreeKind::Person, TEXT("OnEnemyNear"), EAITreeNodeType::Action,
				[Ctx](void* C) { return PersonOnThreat(Ctx(C)); },
				TEXT("AITree.Person.OnEnemyNear"));
			XWAITree::RegisterLeaf(EAITreeKind::Person, TEXT("DoJob"), EAITreeNodeType::Action,
				[Ctx](void* C) { return PersonDoJob(Ctx(C)); },
				TEXT("AITree.Person.DoJob"));
			XWAITree::RegisterLeaf(EAITreeKind::Person, TEXT("ReturnToCity"), EAITreeNodeType::Action,
				[Ctx](void* C) { FPersonTreeContext& X = Ctx(C); ReturnHome(X.World, X.Handle, X.P, X.GetObs(), XWText::Str(TEXT("Rule.Why.NoJob")), X.Out); return true; },
				TEXT("AITree.Person.ReturnToCity"));
		}
	};
	FPersonLeaves GPersonLeaves;

	/** 一个地图上的人这回合做什么：跑普通人那棵树（`Content/XW/Data/AI/Person.json`；默认顺序 处决 → 占城 → 遇敌应对 → 按工作做 → 回城） */
	void DecidePerson(FXWWorld& World, FPersonHandle Handle, const FPerson& P, FRuleStats& Stats, TArray<FXWCommand>& Out)
	{
		if (const FErrand* E = XWErrands::FindActiveOf(World, Handle))   // 正在办差事的人不调走，办完才有新安排（L2a-5b；修改良的人离开那一格就放弃）
		{
			const FErrandKindDef* Kind = XWErrands::FindKind(E->Kind);
			if (!Kind || !Kind->bWalks || E->Kind == TEXT("Assassinate")) { return; }   // 传教、出征的差事由外派工作带着走（L3b-6）；刺客由刺杀带着走（L7b）
			if (E->Kind == TEXT("Explore")) { World.PersonJobs.Remove(Handle); return; }   // 探索的队由探索带着走、按章推进（L5d）：派他去的那份工作到此为止
		}
		FPersonTreeContext Context{ World, Handle, P, Stats, Out, {} };
		XWAITree::Run(EAITreeKind::Person, &Context);
	}

	/** 普通人下一条令：来源记「规则」，记统计；返回成没成 */
	bool IssueOne(FXWWorld& World, FRuleStats& Stats, FXWCommand Order)
	{
		Order.Source = ECommandSource::Rule;
		bool bCapture = false;   // 挨着交战国城防空了的城，「进城」就是占城（f5）
		if (Order.Verb == ECommandVerb::EnterCity) { World.CanEnterCity(Order.Issuer, nullptr, &bCapture); }
		const FCommandResult R = XWCommand::Issue(World, Order);
		++Stats.Issued;
		if (R.bOk) { ++Stats.Succeeded; }
		if (Stats.ByVerb.IsValidIndex((int32)Order.Verb)) { ++Stats.ByVerb[(int32)Order.Verb]; }
		if (R.bOk && Order.Verb == ECommandVerb::EnterCity) { ++(bCapture ? Stats.Captures : Stats.Returned); }
		return R.bOk;
	}

	/** 别人的工作已经占了哪些目标格（同一格不派两个人） */
	TSet<int32> TakenTargets(const FXWWorld& World, FPersonHandle Except)
	{
		TSet<int32> Taken;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			if (J.Key != Except && J.Value.TargetTile != INDEX_NONE) { Taken.Add(J.Value.TargetTile); }
		}
		return Taken;
	}

	bool PathExists(const FXWWorld& World, const FCivilizationKnowledge& Knowledge, const FMovementCostParams& Params, int32 From, int32 To, FPersonHandle Walker = FPersonHandle());

	/** 派一个人出城做这份工作：出城那一格挑离目标最近的；成了就记上工作 */
	/** 外派工作对应的差事种类（传教、出征；L3b-6）：别的工作不开差事 */
	FName JobErrandKind(EPersonJobKind Kind)
	{
		switch (Kind)
		{
		case EPersonJobKind::Preach:     return TEXT("Preach");
		case EPersonJobKind::Expedition: return TEXT("Expedition");
		default:                         return NAME_None;
		}
	}

	/** 派出去传教、出征时开一桩差事：差事记期限、进展、结果，走路还是这里的外派工作带着（L3b-6） */
	void StartJobErrand(FXWWorld& World, FPersonHandle Who, const FPersonJob& Job)
	{
		const FName Kind = JobErrandKind(Job.Kind);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (Kind.IsNone() || !P || XWErrands::IsBusy(World, Who)) { return; }
		FErrandOrder Order;
		Order.Kind = Kind;
		Order.Issuer = FNetNode::Of(World.GetRulerOf(P->Civilization));
		Order.Beneficiary = FHolder::Treasury(P->Civilization);
		Order.Leader = Who;
		Order.Target = Job.TargetCity.IsSet() ? FNetNode::Of(Job.TargetCity) : FNetNode();
		Order.TargetTile = Job.TargetTile;
		Order.Goal = Job.Id;
		XWErrands::Start(World, Order);
	}

	/** 出城那一格：从那里走得到目标的里面，挑离目标最近的（没有返回 false） */
	bool FindExit(const FXWWorld& World, FPersonHandle Who, int32 TargetTile, FXWCommand& OutLeave)
	{
		const FPersonObservation Obs = XWObserve::ObservePerson(World, Who);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		const FCivilizationKnowledge* Knowledge = P ? World.GetKnowledge(P->Civilization) : nullptr;
		const FMovementCostParams Walk = World.GetMovementParamsFor(Who);
		const FXWCommand* Best = nullptr;
		int32 BestDist = MAX_int32;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::LeaveCity || !World.GetGrid().IsValidIndex(C.Tile)) { continue; }
			const int32 D = World.GetGrid().GetDistance(C.Tile, TargetTile);
			if (D >= BestDist) { continue; }
			if (C.Tile != TargetTile && (!Knowledge || !PathExists(World, *Knowledge, Walk, C.Tile, TargetTile))) { continue; }
			Best = &C;
			BestDist = D;
		}
		if (!Best) { return false; }
		OutLeave = *Best;
		return true;
	}

	/** 派一个人出城做这份工作（不过敕令）：成了就记上工作 */
	bool SendOutNow(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who, const FPersonJob& Job, const FString& Why)
	{
		FXWCommand C;
		if (!FindExit(World, Who, Job.TargetTile, C)) { return false; }
		C.Reason = Why;
		if (!IssueOne(World, Stats, C)) { return false; }
		World.PersonJobs.Add(Who, Job);
		StartJobErrand(World, Who, Job);   // 传教、出征是一桩差事（第一版落地 L3b-6，用户定乙）
		++Stats.Dispatched;
		return true;
	}

	// ---- 差遣外派（第一版落地 L8c6-1，用户定 1 甲）：首都的人王直接派，别的城的人王下差遣敕令（过精力、听令） ----

	struct FSendEdictDef { EPersonJobKind Kind; const TCHAR* Edict; };
	const FSendEdictDef SendEdictDefs[] = {
		{ EPersonJobKind::FoundCity, TEXT("SendFoundCity") }, { EPersonJobKind::Explore, TEXT("SendExplore") }, { EPersonJobKind::Preach, TEXT("SendPreach") },
		{ EPersonJobKind::Trial, TEXT("SendTrial") }, { EPersonJobKind::Rescue, TEXT("SendRescue") }, { EPersonJobKind::Expedition, TEXT("SendExpedition") },
	};

	FName SendEdictOf(EPersonJobKind Kind)
	{
		for (const FSendEdictDef& D : SendEdictDefs) { if (D.Kind == Kind) { return D.Edict; } }
		return NAME_None;
	}

	EPersonJobKind SendJobOf(FName Edict)
	{
		for (const FSendEdictDef& D : SendEdictDefs) { if (Edict == D.Edict) { return D.Kind; } }
		return EPersonJobKind::Num;
	}

	/** 这个人派出去要不要王下差遣敕令：有王、不是王本人、家不在首都 */
	bool NeedsSendEdict(const FXWWorld& World, FPersonHandle Who, EPersonJobKind Kind)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P || !P->Civilization.IsSet() || SendEdictOf(Kind).IsNone()) { return false; }
		const FPersonHandle King = World.GetRulerOf(P->Civilization);
		if (!King.IsSet() || King == Who || !World.GetEntities().FindPerson(King)) { return false; }
		const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(Who));
		return Home && !Home->bIsCapital;
	}

	/** 差遣敕令的那一队：Actor 领头、People 同去，每人一份工作（目标格按 Tiles） */
	void SendTeamOf(const FXWWorld& World, const FXWCommand& C, TArray<FPersonHandle>& OutTeam, TArray<FPersonJob>& OutJobs)
	{
		OutTeam = { C.Actor };
		OutTeam.Append(C.People);
		for (int32 I = 0; I < OutTeam.Num(); ++I)
		{
			FPersonJob& Job = OutJobs.AddDefaulted_GetRef();
			Job.Kind = SendJobOf(C.Id);
			Job.Home = C.City.IsSet() ? C.City : World.GetCities().GetCityOf(OutTeam[I]);
			Job.TargetTile = C.Tiles.IsValidIndex(I) ? C.Tiles[I] : (C.Tiles.Num() > 0 ? C.Tiles[0] : INDEX_NONE);
			Job.TargetCity = C.TargetCity;
			Job.Id = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
			Job.SinceTurn = World.GetCurrentTurn();
		}
	}

	bool CheckSendEdict(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		TArray<FPersonHandle> Team;
		TArray<FPersonJob> Jobs;
		SendTeamOf(World, C, Team, Jobs);
		for (int32 I = 0; I < Team.Num(); ++I)
		{
			FXWCommand Leave;
			if (Jobs[I].Kind == EPersonJobKind::Num || World.PersonJobs.Contains(Team[I]) || !FindExit(World, Team[I], Jobs[I].TargetTile, Leave))
			{
				OutFail.bOk = false;
				OutFail.Code = TEXT("NoRoute");
				OutFail.Text = XWText::Str(TEXT("Command.EdictNoRoute"));
				return false;
			}
		}
		return true;
	}

	bool RunSendEdict(FXWWorld& World, const FXWCommand& C)
	{
		TArray<FPersonHandle> Team;
		TArray<FPersonJob> Jobs;
		SendTeamOf(World, C, Team, Jobs);
		const FPerson* Lead = World.GetEntities().FindPerson(C.Actor);
		if (!Lead) { return false; }
		FRuleStats& Stats = World.RuleStats.FindOrAdd(Lead->Civilization);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
		bool bLead = false;
		for (int32 I = 0; I < Team.Num(); ++I)
		{
			const bool bOk = SendOutNow(World, Stats, Team[I], Jobs[I], C.Reason);
			if (I == 0) { bLead = bOk; }
		}
		return bLead;
	}

	struct FRegisterSendEdicts
	{
		FRegisterSendEdicts()
		{
			XWEdicts::FEdictDispatch D;
			D.Check = &CheckSendEdict;
			D.Run = &RunSendEdict;
			for (const FSendEdictDef& Def : SendEdictDefs) { XWEdicts::SetDispatch(Def.Edict, D); }
		}
	} GRegisterSendEdicts;

	/**
	 * 派一队人出城做这份工作（Team[0] 领头）：首都的人直接派；别的城的人王下一道差遣敕令（领头的人听令，精力按一道算），
	 * 托管长跑里犹格文明的令以主角的名义、来源「玩家」下（讨价还价当场答）。返回领头的派没派成
	 */
	bool SendTeam(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why)
	{
		if (Team.Num() == 0 || Jobs.Num() != Team.Num()) { return false; }
		if (!NeedsSendEdict(World, Team[0], Jobs[0].Kind))
		{
			bool bLead = false;
			for (int32 I = 0; I < Team.Num(); ++I)
			{
				const bool bOk = SendOutNow(World, Stats, Team[I], Jobs[I], Why);
				if (I == 0) { bLead = bOk; }
			}
			return bLead;
		}
		const FPerson* P = World.GetEntities().FindPerson(Team[0]);
		FXWCommand E;
		E.Verb = ECommandVerb::IssueEdict;
		E.Id = SendEdictOf(Jobs[0].Kind);
		E.Issuer = World.GetRulerOf(P->Civilization);
		E.Source = World.IsPlayerControlled(P->Civilization) ? ECommandSource::Player : ECommandSource::Rule;
		E.Actor = Team[0];
		for (int32 I = 1; I < Team.Num(); ++I) { E.People.Add(Team[I]); }
		for (const FPersonJob& J : Jobs) { E.Tiles.Add(J.TargetTile); }
		E.City = Jobs[0].Home;
		E.TargetCity = Jobs[0].TargetCity;
		if (!Jobs[0].Id.IsNone()) { E.Ids.Add(Jobs[0].Id); }
		E.Reason = Why;
		FCommandResult R = XWAIDecisions::IssueAsKing(World, E);
		if (R.Code == TEXT("Bargain") && E.Source == ECommandSource::Player)   // 托管长跑：讨价还价当场答（答应了照原令办）
		{
			XWAIDecisions::AnswerBargainsAsPlayer(World);
			R.bOk = World.PersonJobs.Contains(Team[0]);
		}
		XWDiag::Count(TEXT("SendEdict"), FName(*(E.Id.ToString() + TEXT(".") + (R.bOk ? FString(TEXT("Ok")) : R.Code))), P->Civilization.Index);
		return R.bOk;
	}

	bool SendOut(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who, const FPersonJob& Job, const FString& Why)
	{
		return SendTeam(World, Stats, { Who }, { Job }, Why);
	}

	// ---- 建改良（d2） ----

	struct FImproveTarget
	{
		int32 Tile = INDEX_NONE;
		FName Id;
		float Score = -1.0f;
		float Gain = 0.0f;
		bool bWorked = false;
	};

	/** 从 From 走不走得到 To：只走见过的格、不穿城；给了 Walker 再按他的边界规则绕开不让进的领土（口径同 MoveToward，控制区、被占不算） */
	bool PathExists(const FXWWorld& World, const FCivilizationKnowledge& Knowledge, const FMovementCostParams& Params, int32 From, int32 To, FPersonHandle Walker)
	{
		const FHexPathfinder Pathfinder(World.GetGrid(), World.GetMap());
		FPathRequest Request;
		Request.StartTile = From;
		Request.GoalTile = To;
		Request.CostParams = Params;
		Request.IsBlocked.BindLambda([&World, &Knowledge, To, Walker](int32 Tile)
		{
			if ((Tile != To && World.IsCityCenter(Tile)) || !Knowledge.IsExplored(Tile)) { return true; }
			return Walker.IsSet() && !XWDiplomacy::MayEnterTerritory(World, Walker, Tile);
		});
		return Pathfinder.FindPath(Request).bSuccess;
	}

	/** 本文明的人一般怎么走：世界通用参数 + 解没解开近海涉水 */
	FMovementCostParams CivWalkParams(const FXWWorld& World, const FCivilization& Civ)
	{
		FMovementCostParams Walk = World.MovementParams;
		Walk.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"), Civ.Progress, World.GetTrees());
		Walk.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ.Progress, World.GetTrees());   // 攀岩（L2a-3）
		return Walk;
	}

	/** 这个人对这个文明是不是敌对的：怪物、失控者、交战国的人 */
	bool IsHostileTo(const FXWWorld& World, FCivilizationHandle CivHandle, const FPerson& O)
	{
		return O.IsMonster() || (O.Civilization.IsSet() && XWRelations::IsAtWar(World.GetEntities(), CivHandle, O.Civilization));
	}

	/** 这个文明现在看得见的、站着的敌对的人（怪物、失控者、交战国的人）：人和他站的格 */
	TArray<TPair<FPersonHandle, int32>> VisibleThreats(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		TArray<TPair<FPersonHandle, int32>> Out;
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Knowledge) { return Out; }
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
		{
			if (!O.IsOnMap() || !O.IsStanding() || !Knowledge->IsVisible(O.TileIndex)) { return; }
			if (IsHostileTo(World, CivHandle, O)) { Out.Add({ H, O.TileIndex }); }
		});
		return Out;
	}

	TArray<int32> VisibleThreatTiles(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		TArray<int32> Out;
		for (const TPair<FPersonHandle, int32>& T : VisibleThreats(World, CivHandle)) { Out.Add(T.Value); }
		return Out;
	}

	/**
	 * 本城领土里最值得建改良的一格：收益 = 建好后 − 现在（按产出权重），正被市民耕作的再乘「在耕加成」；
	 * 离看得见的敌人「遇敌回撤距离」+ 1 格以内的不去；人站不上去的（没解开近海涉水的水格）不去；从城中心走不到的（隔着断崖的高台）不去
	 */
	FImproveTarget FindImproveTarget(const FXWWorld& World, FCivilizationHandle CivHandle, const FCity& City, const TSet<int32>& Taken)
	{
		FImproveTarget Best;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Best; }
		TSet<int32> Worked;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments) { Worked.Add(W.Value); }
		const float WorkedBonus = XWAIRules::GetThreshold(TEXT("WorkedTileBonus"));
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		TArray<FImproveTarget> Candidates;
		// 人得站得上去才建得了（渔船在海岸、湖泊：没解开近海涉水就到不了）
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		// 出城是直接站到城周围一格，再从那里走：所以「走得到」= 从城周围某一格走得到（城中心不能穿过，周围的格可能在别的台子上）
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(City.CenterTile, Ring);
		Ring.RemoveAll([&World, &Walk](int32 T) { return !XWMovement::IsStandable(World.GetMap(), T, Walk); });
		TArray<int32> Tiles = City.OwnedTiles;
		Tiles.Sort();   // 同分取格号小的：确定
		for (int32 Tile : Tiles)
		{
			if (Taken.Contains(Tile) || !Knowledge->IsExplored(Tile)) { continue; }
			if (World.GetOccupancy().GetPeopleAt(Tile).Num() > 0) { continue; }   // 有人站着：现在站不进去
			if (Threats.ContainsByPredicate([&World, Tile, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Tile) <= SafeDistance; })) { continue; }
			if (!XWMovement::IsStandable(World.GetMap(), Tile, Walk)) { continue; }
			const FTile& Seen = Knowledge->GetBelievedMap().GetTile(Tile);
			const float Before = XWAIRules::WeightedYield(FYieldTable::GetPlaceholder().ComputeTileYields(Seen, &Civ->Progress), Civ);
			for (const FImprovementDef& Def : XWImprovements::GetAll())
			{
				if (XWImprove::CanBuildAt(World, CivHandle, Tile, Def.Id) != EImproveResult::Ok) { continue; }
				FTile After = Seen;
				After.Improvement = XWImprovements::FindId(Def.Id);
				After.bImprovementPillaged = false;
				const FYields AfterYields = FYieldTable::GetPlaceholder().ComputeTileYields(After, &Civ->Progress)
					+ FYieldTable::ComputeSameNeighborYields(Knowledge->GetBelievedMap(), Tile, After.Improvement);   // 同类改良相邻（L2a-5b）
				const float Gain = XWAIRules::WeightedYield(AfterYields, Civ) - Before;
				const bool bWorked = Worked.Contains(Tile);
				float Score = Gain * (bWorked ? WorkedBonus : 1.0f);
				if (!Def.Doctrine.IsNone())   // 教义的特色改良（5j）：产出之外还引导全城；改建别种教义的另加
				{
					Score += XWAIRules::GetThreshold(XWImprove::IsDoctrineConversion(World, Tile, Def.Id) ? TEXT("DoctrineConvertBonus") : TEXT("DoctrineSiteBonus"));
				}
				Candidates.Add({ Tile, Def.Id, Score, Gain, bWorked });
			}
		}
		// 分高的先；同分格号小的先。逐个试从城周围某一格走不走得到，取第一个走得到的
		Candidates.Sort([](const FImproveTarget& A, const FImproveTarget& B) { return A.Score != B.Score ? A.Score > B.Score : A.Tile < B.Tile; });
		for (const FImproveTarget& T : Candidates)
		{
			if (Ring.Contains(T.Tile) || Ring.ContainsByPredicate([&](int32 From) { return PathExists(World, *Knowledge, Walk, From, T.Tile); })) { return T; }
		}
		return Best;
	}

	FString ImproveWhy(const FXWWorld& World, const FImproveTarget& T, bool bShowGain = true)
	{
		const FImprovementDef* Def = XWImprovements::Find(T.Id);
		const FHexOffset O = World.GetGrid().ToOffset(T.Tile);
		return XWText::Fmt(bShowGain ? TEXT("Rule.Why.ImproveGo") : TEXT("Rule.Why.ImproveGoNoGain"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Improvement"), FText::FromString(Def ? Def->DisplayName : T.Id.ToString()), TEXT("Gain"), XWText::Num(T.Gain, 1), TEXT("Worked"), FText::FromString(T.bWorked ? XWText::Str(TEXT("Rule.Why.Worked")) : FString()));
	}

	/** 精英选了「留在城里」（g6b）：派人树的各个叶子不派他出去 */
	bool IsReserved(const FXWWorld& World, FPersonHandle H) { return World.RuleReserved.Contains(H); }

	/** 这个人做这类工作的倾向倍数（所在教派的教义，按信仰与忠诚加权；5j） */
	float JobLean(const FXWWorld& World, FPersonHandle H, EPersonJobKind Kind)
	{
		float Lean = XWChurch::GetJobLean(World, H, GetPersonJobKindId(Kind));
		const FName Goal = XWAIDecisions::GetGoal(World, H);   // 个人目标（L8c6-7，题 3 甲）：求知的先去探索、闯神迹，敬神的先去传教
		if ((Goal == TEXT("AimKnowledge") && (Kind == EPersonJobKind::Explore || Kind == EPersonJobKind::Trial)) || (Goal == TEXT("AimFaith") && Kind == EPersonJobKind::Preach))
		{
			Lean *= XWAIRules::GetThreshold(TEXT("GoalJobLean"));
		}
		return Lean;
	}

	/** 派谁出城：「耕作的那格产出最低」的市民，没分到格的优先；城主和王不派（用户 2026-10-04 定甲）；驻军不够时不派驻守要留的人（1e-2c-2）；教义倾向这类工作的人更先派（5j） */
	FPersonHandle PickWorker(const FXWWorld& World, const FCity& City, const FCivilization& Civ, FPersonHandle King, EPersonJobKind Kind)
	{
		FPersonHandle Pick;
		float PickValue = TNumericLimits<float>::Max();
		const FCityGarrison Garrison = City.Citizens.Num() > 0 ? XWLoyalty::GetGarrison(World.GetCities().GetCityOf(City.Citizens[0]), World) : FCityGarrison();
		const float GarrisonNeed = XWAIRules::GetThreshold(TEXT("GarrisonStrengthPerLeaning")) * (float)Garrison.Leaning;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == XWGovernor::GetGovernor(World, City) || H == King || IsReserved(World, H)) { continue; }   // 未成年不出城（2c）
			if (Garrison.Leaning > 0 && Garrison.Strength - GetSequenceGarrisonWeight(P->Rank) < GarrisonNeed) { continue; }   // 驻守要留的人
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }   // 专家不派出城（他名下没有地，不跳过会被当成闲人先派走）
			const int32* Work = City.WorkAssignments.Find(H);
			const float Raw = Work ? XWAIRules::WeightedYield(FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), *Work, &Civ.Progress), &Civ) : -1.0f;
			const float Lean = JobLean(World, H, Kind);
			const float Value = Raw >= 0.0f ? Raw / Lean : Raw * Lean;   // 越小越先派：倾向的人看起来更闲
			if (Value < PickValue) { Pick = H; PickValue = Value; }
		}
		return Pick;
	}

	/** 这座城还能再派几个人出去：⌊(城里 + 在外) ÷ 外派人口比⌋ − 在外，且城里至少留够；城边看得见敌人时不派（一出城就会回撤） */
	int32 DispatchRoom(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		const int32 Danger = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		if (VisibleThreatTiles(World, City.Civilization).ContainsByPredicate([&World, &City, Danger](int32 T) { return World.GetGrid().GetDistance(T, City.CenterTile) <= Danger; }))
		{
			return 0;
		}
		int32 Out = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs) { if (J.Value.Home == CityHandle) { ++Out; } }
		const int32 Ratio = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("OutworkPopulationRatio")));
		const int32 Pop = City.Citizens.Num();
		return FMath::Min((Pop + Out) / Ratio - Out, Pop - (int32)XWAIRules::GetThreshold(TEXT("MinStayInCity")));
	}

	// ---- 建城（d3） ----

	struct FSiteChoice
	{
		int32 Tile = INDEX_NONE;
		float Score = -1.0f;
		float Raw = 0.0f;
		int32 Distance = 0;
	};

	/** 这一格现在还能不能建城（同「建城」指令的检查：能建城的地形、不在任何城的领土里、离任何城 ≥ 最小间距） */
	bool IsFoundableNow(const FXWWorld& World, int32 Tile)
	{
		if (!World.GetCities().IsValidCitySite(Tile, World.GetMap(), World.GetGrid(), World.CityParams)) { return false; }
		if (World.GetCities().GetTileOwner(Tile).IsSet()) { return false; }
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All)
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && World.GetGrid().GetDistance(Tile, C->CenterTile) < World.CityParams.MinDistanceBetweenCities) { return false; }
		}
		return true;
	}

	/**
	 * 挑新城址（用户 2026-10-04 定）：Origin 周围「开拓最远距离」格内，见过的、现在能建城的、站得上去的、
	 * 离看得见的敌人「遇敌回撤距离」+ 1 格以外的格；分 = 按本文明认知算的城址分 × (1 − 折扣 × 距离)。
	 * 分高的先，逐个试从 Starts 里某一格走不走得到，取第一个走得到的
	 */
	TArray<FSiteChoice> CitySites(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker, int32 Max)
	{
		TArray<FSiteChoice> Found;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Found; }
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("SettleMaxDistance"));
		const float Discount = XWAIRules::GetThreshold(TEXT("SettleDistanceDiscount"));
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Origin, Range, Disk);
		TArray<FSiteChoice> Candidates;
		for (int32 Tile : Disk)
		{
			if (Taken.Contains(Tile) || !Knowledge->IsExplored(Tile) || !IsFoundableNow(World, Tile)) { continue; }
			if (!XWMovement::IsStandable(World.GetMap(), Tile, Walk)) { continue; }
			if (Threats.ContainsByPredicate([&World, Tile, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Tile) <= SafeDistance; })) { continue; }
			const int32 Distance = World.GetGrid().GetDistance(Origin, Tile);
			const float Raw = XWCivBirth::ScoreCitySiteSeenBy(Tile, World, CivHandle);
			Candidates.Add({ Tile, Raw * FMath::Max(0.0f, 1.0f - Discount * Distance), Raw, Distance });
		}
		Candidates.Sort([](const FSiteChoice& A, const FSiteChoice& B) { return A.Score != B.Score ? A.Score > B.Score : A.Tile < B.Tile; });
		const float MinScore = XWAIRules::GetThreshold(TEXT("SettleMinScore"));
		for (const FSiteChoice& S : Candidates)
		{
			if (S.Score < MinScore || Found.Num() >= Max) { break; }
			if (Starts.Contains(S.Tile) || Starts.ContainsByPredicate([&](int32 From) { return PathExists(World, *Knowledge, Walk, From, S.Tile, Walker); })) { Found.Add(S); }
		}
		return Found;
	}

	/** 同上，取第一个走得到的 */
	FSiteChoice FindCitySite(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker)
	{
		const TArray<FSiteChoice> Found = CitySites(World, CivHandle, Origin, Starts, Taken, Walker, 1);
		return Found.Num() > 0 ? Found[0] : FSiteChoice();
	}

	FString SiteWhy(const FXWWorld& World, const FSiteChoice& S)
	{
		const FHexOffset O = World.GetGrid().ToOffset(S.Tile);
		return XWText::Fmt(TEXT("Rule.Why.FoundCityGo"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Raw"), XWText::Num(S.Raw, 1), TEXT("Distance"), XWText::Int(S.Distance), TEXT("Score"), XWText::Num(S.Score, 1));
	}

	/** 派人去建城：律令解开、本文明在外准备建城的人没到上限；从人口最多、人口够的城派（同样受外派上限约束） */
	void DispatchSettler(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("FoundMoreCities"), Civ->Progress, World.GetTrees())) { return; }
		if (World.IsPlayerControlled(CivHandle) && !World.bAutopilot) { return; }   // 犹格派谁去建城由玩家下令（建城的个人指令）；托管长跑照别国派（L8c5b，用户定 4 甲）
		if (XWRegime::ForbidsNewCity(World, CivHandle)) { return; }   // 禅让制只能攻占（5d-1）
		int32 Settlers = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (P && P->Civilization == CivHandle && J.Value.Kind == EPersonJobKind::FoundCity) { ++Settlers; }
		}
		if (Settlers >= (int32)XWAIRules::GetThreshold(TEXT("MaxSettlers"), Civ)) { return; }

		const int32 MinPop = (int32)XWAIRules::GetThreshold(TEXT("SettleMinPopulation"), Civ);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		const FCity* From = nullptr;
		FCityHandle FromHandle;
		for (FCityHandle H : Cities)   // 人口最多的；同人口取先登记的
		{
			const FCity* C = World.GetCities().Find(H);
			if (!C || C->Citizens.Num() < MinPop || DispatchRoom(World, H, *C) <= 0) { continue; }
			if (!From || C->Citizens.Num() > From->Citizens.Num()) { From = C; FromHandle = H; }
		}
		if (!From) { return; }

		FPersonHandle Pick = XWOffices::PickSettler(World, FromHandle);   // 世袭贵族制：家主的子女去开新城（5i）
		if (!Pick.IsSet()) { Pick = PickWorker(World, *From, *Civ, World.GetKingOf(CivHandle), EPersonJobKind::FoundCity); }
		if (!Pick.IsSet()) { return; }
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(From->CenterTile, Ring);
		const FSiteChoice Site = FindCitySite(World, CivHandle, From->CenterTile, Ring, TakenTargets(World, FPersonHandle()), Pick);
		if (Site.Tile == INDEX_NONE) { return; }
		FPersonJob Job;
		Job.Kind = EPersonJobKind::FoundCity;
		Job.Home = FromHandle;
		Job.TargetTile = Site.Tile;
		Job.SinceTurn = World.GetCurrentTurn();
		SendOut(World, Stats, Pick, Job, SiteWhy(World, Site));
	}

	/** 准备建城的人这回合做什么：目标还能建、到了就建城；目标不能建了就从当前位置重挑；没到就走 */
	bool DoFoundCity(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		if (!IsFoundableNow(World, Job.TargetTile))
		{
			const FSiteChoice Next = FindCitySite(World, P.Civilization, P.TileIndex, { P.TileIndex }, TakenTargets(World, Handle), Handle);
			if (Next.Tile == INDEX_NONE) { OutWhyEnd.Set(TEXT("NoSiteNearby")); return false; }
			Job.TargetTile = Next.Tile;
			Job.SinceTurn = World.GetCurrentTurn();
		}
		if (P.TileIndex == Job.TargetTile)
		{
			if (const FXWCommand* Found = Obs.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::FoundCity; }))
			{
				Order(Out, *Found, XWText::Str(TEXT("Rule.Why.FoundCityHere")));
				return true;
			}
			OutWhyEnd.Set(TEXT("CannotFoundHere"));
			return false;
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		FJobEnd Fail;
		FSiteChoice Shown;
		Shown.Tile = Job.TargetTile;
		const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
		if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.FoundCityWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
		if (World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }
		OutWhyEnd.SetWith(TEXT("NoPathToSite"), Fail);
		return false;
	}

	/**
	 * 按城派工作（用户 2026-10-04 定甲）：外派没满、城里留够人、这座城在外建改良的人没到上限，
	 * 而且有收益够的格，就从城里挑一个人出城去建。挑「耕作的那格产出最低」的市民，没分到格的优先；城主和王不派
	 */
	void DispatchJobs(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const int32 BuilderCap = (int32)XWAIRules::GetThreshold(TEXT("BuildersPerCity"));
		const float MinGain = XWAIRules::GetThreshold(TEXT("ImproveMinGain"));
		const FPersonHandle King = World.GetKingOf(CivHandle);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			int32 Builders = 0;
			for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
			{
				if (J.Value.Home == CityHandle && J.Value.Kind == EPersonJobKind::Improve) { ++Builders; }
			}
			if (DispatchRoom(World, CityHandle, *City) <= 0 || Builders >= BuilderCap) { continue; }

			const FImproveTarget Target = FindImproveTarget(World, CivHandle, *City, TakenTargets(World, FPersonHandle()));
			if (Target.Tile == INDEX_NONE || Target.Score < MinGain) { continue; }
			if (!XWImprove::IsDoctrineConversion(World, Target.Tile, Target.Id)
				&& XWHoldings::Get(World, FHolder::OfCity(Target.Tile != INDEX_NONE ? World.GetCities().GetTileOwner(Target.Tile) : CityHandle), EYieldType::Gold) < XWImprove::GetGoldCost(World, Target.Id)) { continue; }   // 那一格所属的城的库不够修这一档就不派（L2a-5b 按档，L4-1 改城库）

			const FPersonHandle Pick = PickWorker(World, *City, *Civ, King, EPersonJobKind::Improve);
			if (!Pick.IsSet()) { continue; }

			FPersonJob Job;
			Job.Kind = EPersonJobKind::Improve;
			Job.Home = CityHandle;
			Job.TargetTile = Target.Tile;
			Job.Id = Target.Id;
			Job.SinceTurn = World.GetCurrentTurn();
			SendOut(World, Stats, Pick, Job, ImproveWhy(World, Target));
		}
	}

	/** 建改良的人这回合做什么：目标没了就同一趟找本城下一块（用户定甲）；到了就开工（差事办成才建好，L2a-5b）；没到就走。干不了返回 false */
	bool DoImprove(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const FCity* Home = World.GetCities().Find(Job.Home);
		if (!Home || Home->Civilization != P.Civilization) { OutWhyEnd.Set(TEXT("HomeCityLost")); return false; }
		if (XWErrands::IsBusy(World, Handle)) { return true; }   // 正在修：待着，修完这一格建不了了再找下一块
		if (XWImprove::CanBuildAt(World, P.Civilization, Job.TargetTile, Job.Id) != EImproveResult::Ok)
		{
			const FImproveTarget Next = FindImproveTarget(World, P.Civilization, *Home, TakenTargets(World, Handle));
			if (Next.Tile == INDEX_NONE || Next.Score < XWAIRules::GetThreshold(TEXT("ImproveMinGain"))) { OutWhyEnd.Set(TEXT("NothingWorthBuilding")); return false; }
			Job.TargetTile = Next.Tile;
			Job.Id = Next.Id;
			Job.SinceTurn = World.GetCurrentTurn();   // 换目标：等待从这回合重新算
		}
		if (P.TileIndex == Job.TargetTile)
		{
			// 走到了却没钱（A-7b，用户定甲）：结束这件工作，人回去照常安排，不占着人干等
			if (XWImprove::CanStart(Handle, Job.Id, World) == EImproveResult::NotEnoughGold) { OutWhyEnd.Set(TEXT("NoGold")); return false; }
			if (const FXWCommand* Build = Obs.Actions.FindByPredicate([&Job](const FXWCommand& C) { return C.Verb == ECommandVerb::Improve && C.Id == Job.Id; }))
			{
				const FImprovementDef* Def = XWImprovements::Find(Job.Id);
				Order(Out, *Build, XWText::Fmt(TEXT("Rule.Why.ImproveHere"), TEXT("Improvement"), FText::FromString(Def ? Def->DisplayName : Job.Id.ToString())));
			}
			return true;   // 建不了（比如这回合没候选）就原地等
		}
		if (P.MovementLeft <= 0.0f) { return true; }   // 这回合走不动了
		FImproveTarget Shown;
		Shown.Tile = Job.TargetTile;
		Shown.Id = Job.Id;
		FJobEnd Fail;
		if (MoveToward(World, Handle, P, Obs, Job.TargetTile, ImproveWhy(World, Shown, /*bShowGain*/ false), Out, &Fail)) { return true; }
		// 一时走不了（被人堵着）先原地等；从派出或换目标起等够「工作最多等」回合才放弃
		if (World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }
		OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
		return false;
	}

	// ---- 探查藏宝点（d5） ----

	struct FExploreChoice
	{
		int32 Tile = INDEX_NONE;
		FItemHandle Map;
		int32 Distance = 0;
	};

	/** 落叶之地是哪一种（宝图上写着；看地形定，第一版落地 L5d） */
	FName GuessKind(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		(void)Civ;
		if (const FLeafSite* S = World.Exploration.Leaves.FindByPredicate([Tile](const FLeafSite& X) { return X.Tile == Tile; })) { return S->Kind; }
		return XWExploration::GetLeafKindAt(World, Tile);
	}

	/** 这个人去探这一种合不合适：那一种判定看的四维平均；没过要掉神性的（冰隙、崖巢）不派神性太低的。不合适返回负数 */
	float ExplorerScore(const FPerson& P, FName Kind)
	{
		const FFallenLeafKindDef* Def = XWExploration::FindLeafKind(Kind);
		const TArray<EAttribute> All = { EAttribute::Strength, EAttribute::Endurance, EAttribute::Intelligence, EAttribute::Agility };
		const TArray<EAttribute>& Attrs = Def ? Def->Attributes : All;
		if (Def && Def->FailDivinity > 0.0f && P.GetHeldDivinity() <= XWAIRules::GetThreshold(TEXT("HillExploreMinDivinity"))) { return -1.0f; }
		float Sum = 0.0f;
		for (EAttribute A : Attrs) { Sum += P.GetEffectiveAttribute(A); }
		return Attrs.Num() > 0 ? Sum / Attrs.Num() : 0.0f;
	}

	/**
	 * 离 Origin「探查最远距离」格内、能去的落叶之地，从近到远（不查走不走得到）：图在本文明城里、这个文明见过那一格、
	 * 本文明的人站得上去、没有别人站着、离看得见的敌人「遇敌回撤距离」+ 1 格以外、没被别的工作占着、没别人在探
	 */
	TArray<FExploreChoice> ExploreCandidates(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TSet<int32>& Taken, FPersonHandle Walker)
	{
		TArray<FExploreChoice> Candidates;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Candidates; }
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("ExploreMaxDistance"));
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		for (const FLeafSite& Site : World.Exploration.Leaves)   // 生成序：确定
		{
			if (!Site.Map.IsSet() || !IsMapOf(World, Site.Map, CivHandle) || Taken.Contains(Site.Tile) || !Knowledge->IsExplored(Site.Tile)) { continue; }
			if (Site.Explorer.IsSet() && Site.Explorer != Walker && World.GetEntities().FindPerson(Site.Explorer)) { continue; }
			const int32 Distance = World.GetGrid().GetDistance(Origin, Site.Tile);
			if (Distance > Range || !XWMovement::IsStandable(World.GetMap(), Site.Tile, Walk)) { continue; }
			if (World.GetOccupancy().GetPeopleAt(Site.Tile).ContainsByPredicate([Walker](FPersonHandle H) { return H != Walker; })) { continue; }   // 有别人站着：站不进去
			if (Threats.ContainsByPredicate([&World, &Site, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Site.Tile) <= SafeDistance; })) { continue; }
			Candidates.Add({ Site.Tile, Site.Map, Distance });
		}
		Algo::StableSortBy(Candidates, [](const FExploreChoice& C) { return C.Distance; });
		return Candidates;
	}

	/** 从 Starts 里任一格走不走得到（带上本人：不进不让进的领土） */
	bool ReachableFrom(const FXWWorld& World, FCivilizationHandle CivHandle, const TArray<int32>& Starts, int32 Tile, FPersonHandle Walker)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return false; }
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		return Starts.Contains(Tile) || Starts.ContainsByPredicate([&](int32 From) { return PathExists(World, *Knowledge, Walk, From, Tile, Walker); });
	}

	/** 同上，取第一个走得到的（同一趟找下一处用） */
	FExploreChoice FindExploreSite(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker)
	{
		for (const FExploreChoice& C : ExploreCandidates(World, CivHandle, Origin, Taken, Walker))
		{
			if (ReachableFrom(World, CivHandle, Starts, C.Tile, Walker)) { return C; }
		}
		return FExploreChoice();
	}

	FString ExploreWhy(const FXWWorld& World, const FExploreChoice& C)
	{
		const FHexOffset O = World.GetGrid().ToOffset(C.Tile);
		return XWText::Fmt(TEXT("Rule.Why.ExploreGo"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Distance"), XWText::Int(C.Distance));
	}

	/** 派人去探查：本文明在外探查的没到上限；每座还能外派的城看离它最近的能去的点，挑属性最合适的人（按地形猜类型） */
	void DispatchExplorers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const int32 Cap = (int32)XWAIRules::GetThreshold(TEXT("MaxExplorers"));
		const FPersonHandle King = World.GetKingOf(CivHandle);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			int32 Explorers = 0;
			for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
			{
				const FPerson* P = World.GetEntities().FindPerson(J.Key);
				if (J.Value.Kind == EPersonJobKind::Explore && P && P->Civilization == CivHandle) { ++Explorers; }
			}
			if (Explorers >= Cap) { return; }
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City || DispatchRoom(World, CityHandle, *City) <= 0) { continue; }
			TArray<int32> Ring;
			World.GetGrid().GetNeighbors(City->CenterTile, Ring);
			FExploreChoice Site;
			FPersonHandle Pick;
			float Best = -1.0f;
			for (const FExploreChoice& C : ExploreCandidates(World, CivHandle, City->CenterTile, TakenTargets(World, FPersonHandle()), FPersonHandle()))
			{
				// 派谁：按地形猜的类型挑判定属性最高的；城主、王、专家、倒下的不派；同分按市民名单序
				const FName Guess = GuessKind(World, CivHandle, C.Tile);
				FPersonHandle Who;
				float Score = -1.0f;
				for (FPersonHandle H : City->Citizens)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || !P->IsStanding() || H == XWGovernor::GetGovernor(World, *City) || H == King || IsReserved(World, H)) { continue; }
					if (World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
					const float Raw = ExplorerScore(*P, Guess);
					const float S = Raw >= 0.0f ? Raw * JobLean(World, H, EPersonJobKind::Explore) : Raw;
					if (S > Score) { Score = S; Who = H; }
				}
				if (!Who.IsSet() || Score < 0.0f) { continue; }
				if (!ReachableFrom(World, CivHandle, Ring, C.Tile, Who)) { continue; }   // 带上本人查：不让进的领土绕不过去就换下一处
				Site = C;
				Pick = Who;
				Best = Score;
				break;
			}
			if (Site.Tile == INDEX_NONE) { continue; }

			FPersonJob Job;
			Job.Kind = EPersonJobKind::Explore;
			Job.Home = CityHandle;
			Job.TargetTile = Site.Tile;
			Job.SinceTurn = World.GetCurrentTurn();
			SendOut(World, Stats, Pick, Job, ExploreWhy(World, Site) + XWText::Fmt(TEXT("Rule.Why.ExploreScore"), TEXT("Score"), XWText::Num(Best, 1)));
		}
	}

	/** 探查的人这回合做什么：那一处结算了就记结果、同一趟找下一处；到了就下令探查、然后站着等；没到就走 */
	bool DoExplore(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const FLeafSite* Site = World.Exploration.Leaves.FindByPredicate([&Job](const FLeafSite& S) { return S.Tile == Job.TargetTile && S.Map.IsSet(); });
		const bool bMine = Site && Site->Explorer == Handle;
		if (!Site || !IsMapOf(World, Site->Map, P.Civilization)
			|| (Site->Explorer.IsSet() && !bMine && World.GetEntities().FindPerson(Site->Explorer)))
		{
			if (!Site && P.TileIndex == Job.TargetTile)   // 站在那一格上、那一处没了：是自己探完结算了
			{
				++Stats.Explored;
				const bool bGot = World.RecentEvents.ContainsByPredicate([Handle, &Job](const FWorldEvent& E)
				{
					return E.Kind == EWorldEventKind::ExploreDone && E.Person == Handle && E.Tile == Job.TargetTile && E.Count > 0;
				});
				if (bGot) { ++Stats.ExploreGot; }
				++Stats.JobEnds.FindOrAdd(bGot ? TEXT("Explore: Done(Found)") : TEXT("Explore: Done(Nothing)"));
			}
			// 同一趟找离自己最近的下一处
			const FExploreChoice Next = FindExploreSite(World, P.Civilization, P.TileIndex, { P.TileIndex }, TakenTargets(World, Handle), Handle);
			if (Next.Tile == INDEX_NONE) { OutWhyEnd.Set(TEXT("NothingToExplore")); return false; }
			Job.TargetTile = Next.Tile;
			Job.SinceTurn = World.GetCurrentTurn();   // 换目标：等待从这回合重新算
			Site = World.Exploration.Leaves.FindByPredicate([&Job](const FLeafSite& S) { return S.Tile == Job.TargetTile && S.Map.IsSet(); });
		}
		if (P.TileIndex == Job.TargetTile)
		{
			if (Site && Site->Explorer == Handle) { return true; }   // 在探：站着等结算
			if (const FXWCommand* Explore = Obs.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::Explore; }))
			{
				Order(Out, *Explore, XWText::Str(TEXT("Rule.Why.ExploreHere")));
			}
			return true;   // 这回合下不了（比如没候选）就原地等
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
		FJobEnd Fail;
		if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.ExploreWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
		if (World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }
		OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
		return false;
	}

	// ---- 传教（d6） ----

	struct FPreachChoice
	{
		FCityHandle City;
		int32 Spot = INDEX_NONE;   // 站在城周围哪一格
		int32 Distance = 0;
	};

	/** 这个人能不能去传（信本文明主神、有布道、所在教派的教义许他传；5c 起一次传教只给信仰度加点，不再看能不能当场转人） */
	bool CanPreachFor(const FXWWorld& World, FPersonHandle H, const FPerson& P, const FCivilization& Civ)
	{
		return Civ.PrimaryGod.IsSet() && P.MainGod == Civ.PrimaryGod
			&& XWMissionary::GetPreach(World, H) > 0.0f && XWChurch::MayPreach(World, H);
	}

	/**
	 * 离 Origin「传教最远距离」格内、能去传的别国城，从近到远取第一个有落脚格的：这个文明见过那座城；不跳过的话，
	 * 正在交战的国家（第 f 步）、本文明承诺过不对它传教的国家都不去。落脚格 = 城周围一格里见过的、站得上去的、没别人站着的、
	 * 离看得见的敌人「遇敌回撤距离」+ 1 格以外的、带上本人从 Starts 走得到的（不让进的领土走不进去）
	 */
	TArray<FPreachChoice> PreachTargets(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, FPersonHandle Walker, FCityHandle Except, int32 Max)
	{
		TArray<FPreachChoice> Found;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Found; }
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("PreachMaxDistance"));
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		TArray<FPreachChoice> Candidates;
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All)   // 注册表序：同距离取先登记的
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || H == Except || !City->Civilization.IsSet() || City->Civilization == CivHandle) { continue; }
			if (!Knowledge->IsExplored(City->CenterTile)) { continue; }
			if (XWRelations::IsAtWar(World.GetEntities(), CivHandle, City->Civilization)) { continue; }   // 打仗归第 f 步
			const FCivilizationHandle Owner = City->Civilization;
			if (XWDiplomacy::HasAgreement(World, CivHandle, Owner, EDealItemKind::NoPreachPromise)) { continue; }   // 承诺过不传：去了就违约
			const int32 Distance = World.GetGrid().GetDistance(Origin, City->CenterTile);
			if (Distance > Range) { continue; }
			Candidates.Add({ H, INDEX_NONE, Distance });
		}
		Algo::StableSortBy(Candidates, [](const FPreachChoice& C) { return C.Distance; });
		for (FPreachChoice& C : Candidates)
		{
			if (Found.Num() >= Max) { break; }
			const FCity* City = World.GetCities().Find(C.City);
			TArray<int32> Ring;
			World.GetGrid().GetNeighbors(City->CenterTile, Ring);
			Algo::StableSortBy(Ring, [&World, Origin](int32 T) { return World.GetGrid().GetDistance(Origin, T); });   // 离自己近的落脚格先试
			for (int32 Spot : Ring)
			{
				if (Spot == INDEX_NONE || !Knowledge->IsExplored(Spot) || World.IsCityCenter(Spot) || !XWMovement::IsStandable(World.GetMap(), Spot, Walk)) { continue; }
				if (World.GetOccupancy().GetPeopleAt(Spot).ContainsByPredicate([Walker](FPersonHandle P) { return P != Walker; })) { continue; }
				if (Threats.ContainsByPredicate([&World, Spot, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Spot) <= SafeDistance; })) { continue; }
				if (Walker.IsSet() && !XWDiplomacy::MayEnterTerritory(World, Walker, Spot)) { continue; }
				if (!ReachableFrom(World, CivHandle, Starts, Spot, Walker)) { continue; }
				C.Spot = Spot;
				Found.Add(C);
				break;
			}
		}
		return Found;
	}

	/** 同上，取第一个 */
	FPreachChoice FindPreachTarget(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, FPersonHandle Walker, FCityHandle Except)
	{
		const TArray<FPreachChoice> Found = PreachTargets(World, CivHandle, Origin, Starts, Walker, Except, 1);
		return Found.Num() > 0 ? Found[0] : FPreachChoice();
	}

	FString PreachWhy(const FXWWorld& World, const FPreachChoice& C)
	{
		const FCity* City = World.GetCities().Find(C.City);
		return XWText::Fmt(TEXT("Rule.Why.PreachGo"), TEXT("City"), FText::FromString(City ? City->Name : FString(TEXT("?"))), TEXT("Distance"), XWText::Int(C.Distance));
	}

	/** 派人去传教：解开秘传、有主神、本文明在外传教的没到上限；在各座还能外派的城里，取离目标城最近的那一对派（城里布道最高的人） */
	void DispatchPreachers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ || !Civ->PrimaryGod.IsSet() || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Missionary"), Civ->Progress, World.GetTrees())) { return; }
		int32 Preachers = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Preach && P && P->Civilization == CivHandle) { ++Preachers; }
		}
		if (Preachers >= (int32)XWAIRules::GetThreshold(TEXT("MaxPreachers"), Civ)) { return; }

		const FPersonHandle King = World.GetKingOf(CivHandle);
		FCityHandle BestCity;
		FPersonHandle BestWho;
		FPreachChoice Best;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：同距离取先登记的
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City || DispatchRoom(World, CityHandle, *City) <= 0) { continue; }
			// 派谁：信本文明主神、布道最高的；城主、王、专家、倒下的不派；同分按市民名单序
			FPersonHandle Who;
			float WhoPreach = -1.0f;
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsStanding() || H == XWGovernor::GetGovernor(World, *City) || H == King || IsReserved(World, H)) { continue; }
				if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || !CanPreachFor(World, H, *P, *Civ)) { continue; }
				const float Preach = XWMissionary::GetPreach(World, H) * JobLean(World, H, EPersonJobKind::Preach);
				if (Preach > WhoPreach) { WhoPreach = Preach; Who = H; }
			}
			if (!Who.IsSet()) { continue; }
			TArray<int32> Ring;
			World.GetGrid().GetNeighbors(City->CenterTile, Ring);
			const FPreachChoice C = FindPreachTarget(World, CivHandle, City->CenterTile, Ring, Who, FCityHandle());
			if (C.City.IsSet() && (!Best.City.IsSet() || C.Distance < Best.Distance)) { Best = C; BestCity = CityHandle; BestWho = Who; }
		}
		if (!Best.City.IsSet()) { return; }
		FPersonJob Job;
		Job.Kind = EPersonJobKind::Preach;
		Job.Home = BestCity;
		Job.TargetCity = Best.City;
		Job.TargetTile = Best.Spot;
		Job.SinceTurn = World.GetCurrentTurn();
		SendOut(World, Stats, BestWho, Job, PreachWhy(World, Best) + XWText::Fmt(TEXT("Rule.Why.PreachScore"), TEXT("Preach"), XWText::Num(XWMissionary::GetPreach(World, BestWho), 1)));
	}

	/**
	 * 传教的人这回合做什么：正在传就站着等；上一次判定结束了就记结果——一个都没转过来就换附近下一座城；
	 * 挨着目标城就下令传教；没到就走（落脚格被占了就换一格）
	 */
	bool DoPreach(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(P.Civilization);
		if (!Civ || !CanPreachFor(World, Handle, P, *Civ)) { OutWhyEnd.Set(TEXT("FaithChanged")); return false; }
		if (P.PreachCity == Job.TargetCity && !P.bPreachPaused) { return true; }   // 在传：站着等判定

		// 上一次判定的结果（从下令那回合起的「传教完成」）：记统计；一个都没转过来就换城
		bool bSwitch = false;
		for (const FWorldEvent& E : World.RecentEvents)
		{
			if (E.Kind != EWorldEventKind::PreachDone || E.Person != Handle || E.Turn < Job.SinceTurn) { continue; }
			++Stats.Preached;
			Stats.Converted += E.Count;
			if (E.Count == 0) { bSwitch = true; }
			Job.SinceTurn = World.GetCurrentTurn();   // 这一次记过了
		}
		const FCity* Target = World.GetCities().Find(Job.TargetCity);
		const FCivilizationHandle Owner = Target ? Target->Civilization : FCivilizationHandle();
		const bool bInvalid = !Target || !Owner.IsSet() || Owner == P.Civilization || XWRelations::IsAtWar(World.GetEntities(), P.Civilization, Owner)
			|| XWDiplomacy::HasAgreement(World, P.Civilization, Owner, EDealItemKind::NoPreachPromise);
		if (bSwitch || bInvalid)
		{
			const FPreachChoice Next = FindPreachTarget(World, P.Civilization, P.TileIndex, { P.TileIndex }, Handle, Job.TargetCity);
			if (!Next.City.IsSet()) { OutWhyEnd.Set(bSwitch ? TEXT("NoOtherCity") : TEXT("TargetCityClosed")); return false; }
			Job.TargetCity = Next.City;
			Job.TargetTile = Next.Spot;
			Job.SinceTurn = World.GetCurrentTurn();
			Target = World.GetCities().Find(Job.TargetCity);
		}

		if (World.GetGrid().GetDistance(P.TileIndex, Target->CenterTile) == 1)
		{
			if (const FXWCommand* Preach = Obs.Actions.FindByPredicate([&Job](const FXWCommand& C) { return C.Verb == ECommandVerb::Preach && C.City == Job.TargetCity; }))
			{
				Order(Out, *Preach, XWText::Fmt(TEXT("Rule.Why.PreachHere"), TEXT("City"), FText::FromString(Target->Name)));
				Job.SinceTurn = World.GetCurrentTurn();   // 从这回合起等这一次的判定
			}
			return true;   // 这回合下不了（比如行动用完）就原地等
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		if (World.GetOccupancy().GetPeopleAt(Job.TargetTile).ContainsByPredicate([Handle](FPersonHandle O) { return O != Handle; }))
		{
			const FPreachChoice Again = FindPreachTarget(World, P.Civilization, P.TileIndex, { P.TileIndex }, Handle, FCityHandle());
			if (Again.City == Job.TargetCity) { Job.TargetTile = Again.Spot; }   // 同一座城换一格落脚
		}
		FJobEnd Fail;
		if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.PreachWalk"), TEXT("City"), FText::FromString(Target->Name)), Out, &Fail)) { return true; }
		if (World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }
		OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
		return false;
	}

	// ---- 闯神迹（d7） ----

	/** 一个看见过的神迹：种类与它在认知地图上的格 */
	struct FSeenLandmark
	{
		FName Id;
		TArray<int32> Tiles;
	};

	// 探索神迹（第一版落地 L5d，原闯神迹）：规则兜底照原来的配队、落脚，到了由队长下「探索」令开一桩差事，之后探索带着走、按章推进；Job.Id 记神迹 Id
	const FExploreSite* TrialSite(const FXWWorld& World, FName Landmark) { return XWExploration::FindWonderSite(World, Landmark); }
	/** 难度（守卫的档、判定扣的） */
	int32 TrialTier(const FXWWorld& World, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return S ? S->Difficulty : 0; }
	/** 本国过了几章 */
	int32 TrialStage(const FXWWorld& World, FCivilizationHandle Civ, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return S ? XWExploration::GetProgress(*S, Civ).Chapter : 0; }
	/** 配队时挑人看的四维（章节的选择各考各的，配队时轮着挑，队里四维齐全） */
	EAttribute TrialAttribute(int32 Index) { static const EAttribute Order[] = { EAttribute::Strength, EAttribute::Agility, EAttribute::Intelligence, EAttribute::Endurance }; return Order[FMath::Abs(Index) % 4]; }
	/** 对本国结束了：探完了（谁探完都关闭）、本国还没发现 */
	bool TrialDoneFor(const FXWWorld& World, FCivilizationHandle Civ, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return !S || S->bDone || !XWExploration::IsKnownBy(*S, Civ); }
	/** 这一队这一章掷出线索以上的几率（估的） */
	float TrialChance(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return S ? XWExploration::EstimateChance(World, S->Id, Team) : 0.0f; }
	/** 神性不多于这么多的人不派（坏事掉的那一截） */
	float TrialRisk(const FXWWorld& World, FName Landmark) { return XWExploration::GetParams().BadDivinityPerDifficulty * TrialTier(World, Landmark); }

	/** Center 周围 Radius 格内、这个文明认知地图上的神迹（见过的格、本国发现了的探索点），按种类归在一起；Only 不空就只要这一种。顺序 = 螺旋序（确定） */
	TArray<FSeenLandmark> SeenLandmarks(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Center, int32 Radius, FName Only = NAME_None)
	{
		TArray<FSeenLandmark> Out;
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Knowledge) { return Out; }
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Center, Radius, Disk);
		for (int32 T : Disk)
		{
			if (!Knowledge->IsExplored(T)) { continue; }
			const FLandmarkDef* Def = XWLandmarks::FindAt(Knowledge->GetBelievedMap(), T);
			if (!Def || (!Only.IsNone() && Def->Id != Only)) { continue; }
			const FExploreSite* Site = XWExploration::FindWonderSite(World, Def->Id);
			if (!Site || !XWExploration::IsKnownBy(*Site, CivHandle)) { continue; }
			FSeenLandmark* L = Out.FindByPredicate([Def](const FSeenLandmark& X) { return X.Id == Def->Id; });
			if (!L) { L = &Out.AddDefaulted_GetRef(); L->Id = Def->Id; }
			L->Tiles.Add(T);
		}
		return Out;
	}

	/** 这个神迹挨着的、能落脚的格：神迹格本身或挨着的格里见过的、站得上去的、没别人站着的、离看得见的敌人远的；按离 Origin 近的排 */
	TArray<int32> TrialSpots(const FXWWorld& World, FCivilizationHandle CivHandle, const FSeenLandmark& Inst, int32 Origin, const TSet<int32>& Taken, FPersonHandle Except)
	{
		TArray<int32> Out;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return Out; }
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		TSet<int32> Seen;
		for (int32 Tile : Inst.Tiles)
		{
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(Tile, Around);
			Around.Insert(Tile, 0);
			for (int32 T : Around)
			{
				if (T == INDEX_NONE || Seen.Contains(T)) { continue; }
				Seen.Add(T);
				if (Taken.Contains(T) || !Knowledge->IsExplored(T) || World.IsCityCenter(T) || !XWMovement::IsStandable(World.GetMap(), T, Walk)) { continue; }
				if (World.GetOccupancy().GetPeopleAt(T).ContainsByPredicate([Except](FPersonHandle H) { return H != Except; })) { continue; }
				if (Threats.ContainsByPredicate([&World, T, SafeDistance](int32 X) { return World.GetGrid().GetDistance(X, T) <= SafeDistance; })) { continue; }
				Out.Add(T);
			}
		}
		Algo::StableSortBy(Out, [&World, Origin](int32 T) { return World.GetGrid().GetDistance(Origin, T); });
		return Out;
	}

	/** 本文明闯这个神迹的队伍（挂着同一个神迹「闯神迹」工作的人，按句柄排；第一个是领队） */
	TArray<FPersonHandle> TrialTeam(const FXWWorld& World, FCivilizationHandle CivHandle, FName Landmark)
	{
		TArray<FPersonHandle> Team;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Trial && J.Value.Id == Landmark && P && P->Civilization == CivHandle) { Team.Add(J.Key); }
		}
		Team.Sort();
		return Team;
	}

	/**
	 * 闯神迹配队（d7）：最多 Room 人，第 i 个挑「第 Stage + i 关（剩下几关里轮着）考的属性」最高的（城主、王、专家、倒下的、
	 * 神性不多于 档 × 10 的、选了留在城里的精英不挑）；落脚格按人分（带上本人从 Ring 查走得到）。Forced（大模型选的精英，g6b）排第一个
	 */
	void BuildTrialTeam(const FXWWorld& World, FCivilizationHandle CivHandle, const FCity* City, FPersonHandle King, const FSeenLandmark& Inst, int32 Room,
		int32 Origin, const TArray<int32>& Ring, FPersonHandle Forced, TArray<FPersonHandle>& Team, TArray<int32>& Spots)
	{
		const float Risk = TrialRisk(World, Inst.Id);
		TSet<int32> TakenSpots;
		for (int32 I = 0; I < Room; ++I)
		{
			FPersonHandle Who;
			if (I == 0 && Forced.IsSet()) { Who = Forced; }
			else if (City)
			{
				const EAttribute Attr = TrialAttribute(I);
				float Best = -1.0f;
				for (FPersonHandle H : City->Citizens)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || Team.Contains(H) || !P->IsStanding() || H == XWGovernor::GetGovernor(World, *City) || H == King || IsReserved(World, H)) { continue; }
					if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || P->GetHeldDivinity() <= Risk || XWErrands::IsBusy(World, H)) { continue; }
					const float V = P->GetEffectiveAttribute(Attr) * JobLean(World, H, EPersonJobKind::Trial);
					if (V > Best) { Best = V; Who = H; }
				}
			}
			if (!Who.IsSet()) { break; }
			int32 Spot = INDEX_NONE;
			for (int32 T : TrialSpots(World, CivHandle, Inst, Origin, TakenSpots, FPersonHandle()))
			{
				if (XWDiplomacy::MayEnterTerritory(World, Who, T) && ReachableFrom(World, CivHandle, Ring, T, Who)) { Spot = T; break; }
			}
			if (Spot == INDEX_NONE) { break; }
			Team.Add(Who);
			Spots.Add(Spot);
			TakenSpots.Add(Spot);
		}
	}

	/**
	 * 派一队去闯神迹：本文明在外的队没到「同时闯关队数」；每座还能外派的城看「闯神迹最远距离」格内见过、没通关的神迹，从近到远：
	 * 队伍最多 3 人（名额不够就少派），按接下来几关考的属性分头挑（城主、王、专家、倒下的、神性不多于 档 × 10 的不挑），
	 * 这一关预计成功率 ≥「闯关最低成功率」、每人都有走得到的落脚格才派
	 */
	void DispatchTrialTeam(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return; }
		TSet<FName> Teams;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Trial && P && P->Civilization == CivHandle) { Teams.Add(J.Value.Id); }
		}
		int32 Running = 0;   // 已经在探的队（差事办着）也算
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			const FErrand* E = S.Errand != INDEX_NONE ? XWErrands::Find(World, S.Errand) : nullptr;
			const FPerson* L = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
			if (L && L->Civilization == CivHandle) { ++Running; }
		}
		if (Teams.Num() + Running >= (int32)XWAIRules::GetThreshold(TEXT("MaxTrialTeams"), Civ)) { return; }
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("TrialMaxDistance"), Civ);
		const float MinChance = XWAIRules::GetThreshold(TEXT("TrialMinSuccessRate"));
		const FPersonHandle King = World.GetKingOf(CivHandle);

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			const int32 Room = City ? FMath::Min(3, DispatchRoom(World, CityHandle, *City)) : 0;
			if (Room <= 0) { continue; }
			TArray<int32> Ring;
			World.GetGrid().GetNeighbors(City->CenterTile, Ring);

			const TArray<FSeenLandmark> Landmarks = SeenLandmarks(World, CivHandle, City->CenterTile, Range);   // 螺旋序：从近到远
			for (const FSeenLandmark& Inst : Landmarks)
			{
				const int32 Tier = TrialTier(World, Inst.Id);
				const int32 Stage = TrialStage(World, CivHandle, Inst.Id);
				const FExploreSite* Site = TrialSite(World, Inst.Id);
				if (Teams.Contains(Inst.Id) || TrialDoneFor(World, CivHandle, Inst.Id) || (Site && Site->Errand != INDEX_NONE)) { continue; }   // 没探完、本国发现了、没人在探的才去
				TArray<FPersonHandle> Team;
				TArray<int32> Spots;
				BuildTrialTeam(World, CivHandle, City, King, Inst, Room, City->CenterTile, Ring, FPersonHandle(), Team, Spots);
				if (Team.Num() == 0) { continue; }
				int32 BestRank = 0;   // 难度不超过队里最强那人的序列 + 1（L5d）
				for (FPersonHandle H : Team) { if (const FPerson* X = World.GetEntities().FindPerson(H)) { BestRank = FMath::Max(BestRank, (int32)X->Rank); } }
				if (Tier > BestRank + 1) { continue; }
				const float Chance = TrialChance(World, Team, Inst.Id);
				if (Chance < MinChance) { continue; }

				const FLandmarkDef* Def = XWLandmarks::Find(Inst.Id);
				TArray<FPersonJob> Jobs;
				for (int32 I = 0; I < Team.Num(); ++I)
				{
					FPersonJob& Job = Jobs.AddDefaulted_GetRef();
					Job.Kind = EPersonJobKind::Trial;
					Job.Home = CityHandle;
					Job.TargetTile = Spots[I];
					Job.Id = Inst.Id;
					Job.SinceTurn = World.GetCurrentTurn();
				}
				SendTeam(World, Stats, Team, Jobs, XWText::Fmt(TEXT("Rule.Why.TrialGo"),
					TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Inst.Id.ToString()), TEXT("Tier"), XWText::Int(Tier), TEXT("Stage"), XWText::Int(Stage + 1), TEXT("Team"), XWText::Int(Team.Num()), TEXT("Chance"), XWText::Num(Chance * 100.0f)));
				return;   // 一回合派一队
			}
		}
	}

	/**
	 * 闯神迹的人这回合做什么。领队（队里句柄最小的）：读上一次闯关的结果（没过记连败）；通关、连败到上限、或有人神性不多于 档 × 10
	 * 就整队散掉；人到齐（或等满「工作最多等」回合）就带上已到的人下令闯关。队员：没到就走，到了站着等；领队散了就回城
	 */
	bool DoTrial(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const float Risk = TrialRisk(World, Job.Id);
		const TArray<FPersonHandle> Team = TrialTeam(World, P.Civilization, Job.Id);
		const bool bLeader = Team.Num() > 0 && Team[0] == Handle;
		auto Disband = [&World, &Team, Handle]()
		{
			for (FPersonHandle H : Team) { if (H != Handle) { World.PersonJobs.Remove(H); } }   // 整队回城（他们下回合没工作就回城）
		};

		if (bLeader)
		{
			for (const FWorldEvent& E : World.RecentEvents)   // 上一次闯关（下令那回合起）的结果
			{
				if (E.Kind != EWorldEventKind::TrialDone || E.Person != Handle || E.Id != Job.Id || E.Turn < Job.SinceTurn) { continue; }
				++Stats.TrialTries;
				if (E.Count > 0) { ++Stats.TrialPassed; Job.Misses = 0; } else { ++Job.Misses; }
				if (E.Count == 2) { ++Stats.TrialCleared; }
				Job.SinceTurn = World.GetCurrentTurn();
			}
		}
		if (TrialDoneFor(World, P.Civilization, Job.Id))
		{
			const FExploreSite* Done = TrialSite(World, Job.Id);
			OutWhyEnd.Set(Done && Done->DoneBy == P.Civilization ? TEXT("Cleared") : TEXT("ClaimedByOther"));
			if (bLeader) { Disband(); }
			return false;
		}
		if (!Team.Contains(Handle) || (!bLeader && !World.PersonJobs.Contains(Team[0]))) { OutWhyEnd.Set(TEXT("TeamBroken")); return false; }
		if (bLeader && Job.Misses >= (int32)XWAIRules::GetThreshold(TEXT("TrialMaxLossStreak"))) { OutWhyEnd.Set(TEXT("LossStreak")); Disband(); return false; }

		const TArray<FSeenLandmark> Found = SeenLandmarks(World, P.Civilization, Job.TargetTile, 4, Job.Id);   // 落脚格挨着神迹，4 格内够找全它的格
		const FSeenLandmark* Inst = Found.Num() > 0 ? &Found[0] : nullptr;
		auto IsNear = [&World, Inst](const FPerson& X)
		{
			return Inst && X.IsOnMap() && Inst->Tiles.ContainsByPredicate([&World, &X](int32 T) { return World.GetGrid().GetDistance(T, X.TileIndex) <= 1; });
		};

		if (IsNear(P))
		{
			if (!bLeader) { return true; }   // 队员：站着等领队下令
			TArray<FPersonHandle> Here;
			bool bAll = true;
			for (FPersonHandle H : Team)
			{
				const FPerson* X = World.GetEntities().FindPerson(H);
				if (X && IsNear(*X)) { Here.Add(H); } else { bAll = false; }
			}
			for (FPersonHandle H : Here)
			{
				const FPerson* X = World.GetEntities().FindPerson(H);
				if (X && X->GetHeldDivinity() <= Risk) { OutWhyEnd.Set(TEXT("DivinityTooLow")); Disband(); return false; }
			}
			if (!bAll && World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }   // 等人到齐
			const FExploreSite* Site = TrialSite(World, Job.Id);
			if (const FXWCommand* Trial = Site ? Obs.Actions.FindByPredicate([Site](const FXWCommand& C) { return C.Verb == ECommandVerb::ExploreSite && C.Tile == Site->Tile; }) : nullptr)
			{
				FXWCommand C = *Trial;
				for (FPersonHandle H : Here) { if (H != Handle) { C.People.Add(H); } }
				const FLandmarkDef* Def = XWLandmarks::Find(Job.Id);
				Order(Out, C, XWText::Fmt(TEXT("Rule.Why.TrialHere"), TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Job.Id.ToString()), TEXT("Stage"), XWText::Int(TrialStage(World, P.Civilization, Job.Id) + 1), TEXT("Team"), XWText::Int(Here.Num())));
				Job.SinceTurn = World.GetCurrentTurn();   // 从这回合起等这一次的结果
			}
			return true;
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		if (World.GetOccupancy().GetPeopleAt(Job.TargetTile).ContainsByPredicate([Handle](FPersonHandle O) { return O != Handle; }) && Inst)
		{
			TSet<int32> Taken;
			for (FPersonHandle H : Team) { if (const FPersonJob* J = World.PersonJobs.Find(H)) { if (H != Handle) { Taken.Add(J->TargetTile); } } }
			const TArray<int32> Spots = TrialSpots(World, P.Civilization, *Inst, P.TileIndex, Taken, Handle);
			if (Spots.Num() > 0) { Job.TargetTile = Spots[0]; }   // 落脚格被别人站了换一格
		}
		const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
		FJobEnd Fail;
		if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.TrialWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
		if (World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }
		OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
		if (bLeader) { Disband(); }
		return false;
	}

	// ---- 交战（f1） ----

	/** 敌人的档：怪物按物种表；别的人按序列——凡人一档，初阶及以上三档 */
	int32 ThreatTier(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return 1; }
		if (P->IsMonster())
		{
			const FMonsterDef* Def = XWMonsters::FindFor(World, H);
			return Def ? FMath::Clamp(Def->Tier, 1, 3) : 1;
		}
		return P->Rank == ESequenceRank::Mortal ? 1 : 3;
	}

	/** 打这一档要几个人（「出征人数」） */
	int32 SquadNeed(int32 Tier) { return (int32)XWAIRules::GetThreshold(Tier == 1 ? TEXT("ExpeditionSizeTier1") : Tier == 2 ? TEXT("ExpeditionSizeTier2") : TEXT("ExpeditionSizeTier3")); }

	/**
	 * 打这一群要几个人：这个敌人，加上 Tile 周围「敌群范围」格内这个文明看得见的别的站着的敌对者（怪物、失控者、交战国的人），
	 * 每个按自己的档取「出征人数」再加总（用户 2026-10-05 定甲）；群里有三档就另要至少 1 个初阶以上
	 */
	int32 GroupNeed(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Enemy, int32 Tile, bool& bOutNeedExtraordinary)
	{
		const int32 Radius = (int32)XWAIRules::GetThreshold(TEXT("EnemyGroupRange"));
		int32 Tier = ThreatTier(World, Enemy);
		int32 Need = SquadNeed(Tier);
		bOutNeedExtraordinary = Tier >= 3;
		for (const TPair<FPersonHandle, int32>& T : VisibleThreats(World, Civ))
		{
			if (T.Key == Enemy || World.GetGrid().GetDistance(T.Value, Tile) > Radius) { continue; }
			Tier = ThreatTier(World, T.Key);
			Need += SquadNeed(Tier);
			if (Tier >= 3) { bOutNeedExtraordinary = true; }
		}
		return Need;
	}

	/** 这个敌人附近 2 格内本国站着的人（含自己）够不够打它所在的那一群（`GroupNeed`） */
	bool EnoughToFight(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Enemy, int32 EnemyTile)
	{
		bool bNeedExtraordinary = false;
		const int32 Need = GroupNeed(World, Civ, Enemy, EnemyTile, bNeedExtraordinary);
		int32 Have = 0;
		bool bExtraordinary = false;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& O)
		{
			if (O.Civilization != Civ || O.IsMonster() || !O.IsOnMap() || !O.IsStanding()) { return; }
			if (World.GetGrid().GetDistance(O.TileIndex, EnemyTile) > 2) { return; }
			++Have;
			if (O.Rank != ESequenceRank::Mortal) { bExtraordinary = true; }
		});
		return Have >= Need && (!bNeedExtraordinary || bExtraordinary);
	}

	/** 打谁：目标格上站着的敌人里剩余血知道的、少的先（怪物和不认识的人看不到血，按距离），同分近的先、再按格号 */
	// ---- 战术意图（g6a）：大模型按战场给的姿态和集火目标；没有意图时下面几处和原来一样 ----

	const XWAITactics::FTacticDef* TacticOf(const FBattleIntent* Intent) { return Intent ? XWAITactics::FindTactic(Intent->Tactic) : nullptr; }

	/** 这一格的敌人按姿态能不能打：「守城」只打离本国城中心几格以内的 */
	bool TacticAllows(const FXWWorld& World, const FBattleIntent* Intent, int32 Tile)
	{
		const XWAITactics::FTacticDef* Tactic = TacticOf(Intent);
		if (!Tactic || Tactic->CityRange == INDEX_NONE) { return true; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Intent->Civ, Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (City && City->CenterTile != INDEX_NONE && World.GetGrid().GetDistance(City->CenterTile, Tile) <= Tactic->CityRange) { return true; }
		}
		return false;
	}

	/** 下令的理由：有战术意图就带上「战术「进攻」，集火 某某」 */
	FString TacticWhy(const FXWWorld& World, const FBattleIntent* Intent, const FString& Why)
	{
		const XWAITactics::FTacticDef* Tactic = TacticOf(Intent);
		if (!Intent || (!Tactic && !Intent->Focus.IsSet())) { return Why; }
		FString Head = XWText::Fmt(TEXT("Rule.Why.Tactic"), TEXT("Tactic"), FText::FromString(Tactic ? Tactic->Name : XWText::Str(TEXT("Rule.Why.TacticDefault"))));
		if (const FPerson* F = Intent->Focus.IsSet() ? World.GetEntities().FindPerson(Intent->Focus) : nullptr) { Head += XWText::Fmt(TEXT("Rule.Why.Focus"), TEXT("Name"), FText::FromString(F->Name)); }
		return XWText::Fmt(TEXT("Rule.Why.TacticLine"), TEXT("Head"), FText::FromString(Head), TEXT("Why"), FText::FromString(Why));
	}

	/** 挑攻击目标：集火目标优先（大模型给的，再是小队的队长这一仗打的那个，L7b）；其次打得着的仇人（仇恨度 ≥ GrudgeTargetLine，最恨的先，1e-4）；都没有挑血最少的、再近的 */
	const FXWCommand* PickAttack(const FPersonObservation& Obs, int32 From, const FXWWorld& World, FPersonHandle Self, const FBattleIntent* Intent = nullptr)
	{
		const FXWCommand* Best = nullptr;
		float BestBlood = TNumericLimits<float>::Max();
		int32 BestDist = MAX_int32;
		const FXWCommand* Hated = nullptr;
		float HatedGrudge = XWAIRules::GetThreshold(TEXT("GrudgeTargetLine"));
		const FPersonHandle SquadFocus = Self.IsSet() ? XWMorale::GetFocus(World, Self) : FPersonHandle();
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::Attack || C.Tile == INDEX_NONE) { continue; }
			const FObservedPerson* Target = Obs.People.FindByPredicate([&C](const FObservedPerson& O) { return O.Tile == C.Tile && O.bHostile && !O.bDowned; });
			if (!Target) { continue; }   // 打城归第 f5 步
			if (Intent && Intent->Focus.IsSet() && Target->Handle == Intent->Focus) { return &C; }   // 集火目标打得着就打它
			if (SquadFocus.IsSet() && Target->Handle == SquadFocus && !(Intent && Intent->Focus.IsSet())) { return &C; }   // 小队集火：队长打的那个（L7b）
			if (!TacticAllows(World, Intent, C.Tile)) { continue; }
			const float Blood = Target->bDivinityKnown ? Target->Divinity : TNumericLimits<float>::Max();
			const int32 Dist = World.GetGrid().GetDistance(From, C.Tile);
			if (Blood < BestBlood || (Blood == BestBlood && Dist < BestDist)) { Best = &C; BestBlood = Blood; BestDist = Dist; }
			if (Self.IsSet())
			{
				const float Grudge = XWBonds::GetGrudge(World, Self, Target->Handle);
				if (Grudge >= HatedGrudge && (!Hated || Grudge > HatedGrudge)) { Hated = &C; HatedGrudge = Grudge; }
			}
		}
		return Hated ? Hated : Best;
	}

	/**
	 * 出手（交战中轮到、或外派遇敌人够多时）：射程内有敌人就打；没有就看这回合走得到的格里，从哪一格能打到敌人，走过去再打。
	 * 都不行返回 false（不下令）。走了没打成也返回 true（调用方决定要不要空过）
	 */
	bool TryFight(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, bool& bOutAttacked, const FBattleIntent* Intent)
	{
		bOutAttacked = false;
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return false; }
		FPersonObservation Obs = XWObserve::ObservePerson(World, H);
		if (const FXWCommand* Attack = PickAttack(Obs, P->TileIndex, World, H, Intent))
		{
			FXWCommand C = *Attack;
			C.Reason = TacticWhy(World, Intent, XWText::Str(TEXT("Rule.Why.ShootInRange")));
			bOutAttacked = IssueOne(World, Stats, C);
			return bOutAttacked;
		}
		// 走过去打：这回合能走到的格（移动候选）里，离某个站着的敌人在射程内的；敌人按上面的顺序，落脚格近的先
		// 有集火目标时先只看他（g6a），走不到再看别人；「守城」只看城边的敌人
		const int32 Range = XWCombat::GetAttackRange(World, H);
		const FXWCommand* Step = nullptr;
		for (int32 Pass = 0; Pass < 2 && !Step; ++Pass)
		{
			const bool bFocusOnly = Pass == 0;
			if (bFocusOnly && !(Intent && Intent->Focus.IsSet())) { continue; }
			int32 StepDist = MAX_int32;
			for (const FObservedPerson& O : Obs.People)
			{
				if (!O.bHostile || O.bDowned) { continue; }
				if (bFocusOnly ? O.Handle != Intent->Focus : !TacticAllows(World, Intent, O.Tile)) { continue; }
				for (const FXWCommand& C : Obs.Actions)
				{
					if (C.Verb != ECommandVerb::Move || XWSpatial::GetDistance(World, C.Tile, O.Tile, ESpatialDistance::Cliff) > Range) { continue; }   // 射程按断崖距离（4b）
					const int32 D = World.GetGrid().GetDistance(P->TileIndex, C.Tile);
					if (D < StepDist) { Step = &C; StepDist = D; }
				}
			}
		}
		if (!Step) { return false; }
		FXWCommand M = *Step;
		M.Reason = TacticWhy(World, Intent, XWText::Str(TEXT("Rule.Why.MoveToShoot")));
		if (!IssueOne(World, Stats, M)) { return false; }
		P = World.GetEntities().FindPerson(H);
		if (!P) { return true; }
		Obs = XWObserve::ObservePerson(World, H);
		if (const FXWCommand* Attack = PickAttack(Obs, P->TileIndex, World, H, Intent))
		{
			FXWCommand C = *Attack;
			C.Reason = TacticWhy(World, Intent, XWText::Str(TEXT("Rule.Why.ShootAfterMove")));
			bOutAttacked = IssueOne(World, Stats, C);
		}
		return true;
	}

	/** 「进攻」打不着时往敌人那边走（g6a）：集火目标看得见就朝他，否则朝最近的站着的敌人。走了返回 true */
	bool AdvanceOnEnemy(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, const FBattleIntent* Intent)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return false; }
		const FPersonObservation Obs = XWObserve::ObservePerson(World, H);
		const FObservedPerson* Goal = nullptr;
		bool bFocus = false;
		for (const FObservedPerson& O : Obs.People)
		{
			if (!O.bHostile || O.bDowned) { continue; }
			if (Intent && Intent->Focus.IsSet() && O.Handle == Intent->Focus) { Goal = &O; bFocus = true; break; }
			if (!Goal || World.GetGrid().GetDistance(P->TileIndex, O.Tile) < World.GetGrid().GetDistance(P->TileIndex, Goal->Tile)) { Goal = &O; }
		}
		if (!Goal) { return false; }
		if (!bFocus)   // 仇人只比最近的敌人远 GrudgeDetour 格以内就先冲仇人（1e-4）
		{
			const int32 Limit = World.GetGrid().GetDistance(P->TileIndex, Goal->Tile) + (int32)XWAIRules::GetThreshold(TEXT("GrudgeDetour"));
			float BestGrudge = XWAIRules::GetThreshold(TEXT("GrudgeTargetLine"));
			for (const FObservedPerson& O : Obs.People)
			{
				if (!O.bHostile || O.bDowned || World.GetGrid().GetDistance(P->TileIndex, O.Tile) > Limit) { continue; }
				const float Grudge = XWBonds::GetGrudge(World, H, O.Handle);
				if (Grudge >= BestGrudge) { Goal = &O; BestGrudge = Grudge + KINDA_SMALL_NUMBER; }
			}
		}
		TArray<FXWCommand> Out;
		if (!MoveToward(World, H, *P, Obs, Goal->Tile, TacticWhy(World, Intent, XWText::Str(TEXT("Rule.Why.Advance"))), Out)) { return false; }
		bool bAny = false;
		for (const FXWCommand& Order : Out) { bAny |= IssueOne(World, Stats, Order); }
		return bAny;
	}

	// ---- 交战那棵树的叶子（AI g3e：原来的 ActInBattle 原样拆成六段，顺序由 Content/XW/Data/AI/Battle.json 定） ----

	/** 交战树的上下文：交战中轮到的一个人 */
	struct FBattleTreeContext
	{
		FXWWorld& World;
		FPersonHandle Handle;
		FRuleStats& Stats;
		/** 这回合出过手没有（占城、打到、处决会记上）：出过手就不再空过。只走过去没打到不算 */
		bool bActed = false;
		/** 他所在战场的战术意图（g6a；没有 = 照规则） */
		const FBattleIntent* Intent = nullptr;
	};

	/** 交战树的六个叶子：名字就是树文件里写的 Leaf */
	struct FBattleLeaves
	{
		FBattleLeaves()
		{
			auto Ctx = [](void* C) -> FBattleTreeContext& { return *static_cast<FBattleTreeContext*>(C); };
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("CaptureCity"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (!TryCapture(X.World, X.Handle, X.Stats)) { return false; }
				X.bActed = true;
				return true;
			}, TEXT("AITree.Battle.CaptureCity"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Fight"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				const XWAITactics::FTacticDef* Tactic = TacticOf(X.Intent);
				if (Tactic && !Tactic->bFight) { return false; }   // 「撤退」：不打（g6a）
				const int32 Before = X.Stats.Succeeded;
				bool bAttacked = false;
				bool bFought = TryFight(X.World, X.Handle, X.Stats, bAttacked, X.Intent);
				if (bAttacked) { ++X.Stats.BattleAttacks; X.bActed = true; }
				if (!bFought && Tactic && Tactic->Retreat == XWAITactics::ETacticRetreat::Never) { bFought = AdvanceOnEnemy(X.World, X.Handle, X.Stats, X.Intent); }   // 「进攻」：打不着也往前走
				if (X.Intent) { X.Stats.TacticOrders += X.Stats.Succeeded - Before; }
				return bFought;
			}, TEXT("AITree.Battle.Fight"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Execute"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (!TryExecute(X.World, X.Handle, X.Stats)) { return false; }
				X.bActed = true;
				return true;
			}, TEXT("AITree.Battle.Execute"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Retreat"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				const FPerson* P = X.World.GetEntities().FindPerson(X.Handle);
				if (!P) { return false; }
				const XWAITactics::FTacticDef* Tactic = TacticOf(X.Intent);
				if (Tactic && Tactic->Retreat == XWAITactics::ETacticRetreat::Never) { return false; }   // 「进攻」：不撤（g6a）
				const bool bForce = Tactic && Tactic->Retreat == XWAITactics::ETacticRetreat::Always;   // 「撤退」：出征的也撤
				const FPersonObservation Obs = XWObserve::ObservePerson(X.World, X.Handle);
				const bool bEnemySeen = Obs.People.ContainsByPredicate([](const FObservedPerson& O) { return O.bHostile && !O.bDowned; });
				const FPersonJob* Job = X.World.PersonJobs.Find(X.Handle);
				const bool bExpedition = Job && Job->Kind == EPersonJobKind::Expedition;   // 出征的人不撤，照出征的规矩接着朝目标走（f4）
				if (!bForce && (!bEnemySeen || bExpedition)) { return false; }
				const float Stay = XWAIRules::GetThreshold(TEXT("CherishedStayDistance"));   // 在乎的人倒在身边：这一场不撤（L8c7-1，L7b 待审 h28）
				if (!bForce && Obs.People.ContainsByPredicate([&](const FObservedPerson& O)
					{ return O.bDowned && !O.bHostile && P->IsOnMap() && X.World.GetGrid().GetDistance(O.Tile, P->TileIndex) <= Stay && XWNetwork::Cares(X.World, X.Handle, O.Handle, XWParams::Get<FMoraleParams>().CherishedLine); }))
				{
					return false;
				}
				TArray<FXWCommand> Out;
				ReturnHome(X.World, X.Handle, *P, Obs, TacticWhy(X.World, X.Intent, bForce ? XWText::Str(TEXT("Rule.Why.Retreat")) : XWText::Str(TEXT("Rule.Why.RetreatOutOfReach"))), Out);
				++X.Stats.BattleRetreats;
				const int32 Before = X.Stats.Succeeded;
				for (const FXWCommand& Order : Out) { IssueOne(X.World, X.Stats, Order); }
				if (X.Intent) { X.Stats.TacticOrders += X.Stats.Succeeded - Before; }
				return true;
			}, TEXT("AITree.Battle.Retreat"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("AsPerson"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				const FPerson* P = X.World.GetEntities().FindPerson(X.Handle);
				if (!P) { return false; }
				// 还算交战（脱战要几回合）但已经看不见敌人，或出征的人：照普通人的规矩做手上的工作（救人、建改良…），没工作就回城（f2 实测补）
				TArray<FXWCommand> Out;
				DecidePerson(X.World, X.Handle, *P, X.Stats, Out);
				for (const FXWCommand& Order : Out) { IssueOne(X.World, X.Stats, Order); }
				return true;
			}, TEXT("AITree.Battle.AsPerson"));
			XWAITree::RegisterLeaf(EAITreeKind::Battle, TEXT("Pass"), EAITreeNodeType::Action, [Ctx](void* C)
			{
				FBattleTreeContext& X = Ctx(C);
				if (X.bActed) { return false; }
				const FPerson* P = X.World.GetEntities().FindPerson(X.Handle);
				if (!P || !P->IsOnMap() || XWBattleState::FindZoneOf(X.World, X.Handle) == INDEX_NONE || !XWBattle::IsTurnOf(X.World, X.Handle)) { return false; }
				FXWCommand Pass;
				Pass.Verb = ECommandVerb::Pass;
				Pass.Issuer = X.Handle;
				Pass.Reason = XWText::Str(TEXT("Rule.Why.Pass"));
				if (!IssueOne(X.World, X.Stats, Pass)) { return false; }
				++X.Stats.BattlePasses;
				return true;
			}, TEXT("AITree.Battle.Pass"));
		}
	};
	FBattleLeaves GBattleLeaves;

	/** 交战中轮到这个人：跑交战那棵树（`Content/XW/Data/AI/Battle.json`；默认 占城 → 打 → 处决 → 撤 → 照普通人的规矩，再看要不要空过） */
	void ActInBattle(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, const FBattleIntent* Intent)
	{
		FBattleTreeContext Context{ World, H, Stats };
		Context.Intent = Intent;
		XWAITree::Run(EAITreeKind::Battle, &Context);
	}

	/**
	 * 交战区域里轮到本文明的人（不含失控者、怪物）就替他出手或撤，直到没有区域在等本文明的人。
	 * 轮到城（城出手归第 f3 步）先空过，免得后面的人轮不到
	 */
	void RunBattles(FXWWorld& World, const FRuleSkip& Skip)
	{
		// 犹格文明（L7b，用户定 3 甲）：主角、家和主角同一座城的人、和主角同一桩差事的人轮到时停在那儿等玩家（这个区域先不往下推）；
		// 犹格别的人由规则兜底的战术打。城：主角的家那座城等玩家，别的城照规则兜底出手
		for (int32 Guard = 0; Guard < 1000; ++Guard)
		{
			FPersonHandle Actor;
			bool bCityPassed = false;
			for (int32 Z = 0; Z < World.BattleZones.Num() && !Actor.IsSet(); ++Z)
			{
				const FBattleZone& Zone = World.BattleZones[Z];
				if (Zone.Cursor >= Zone.Order.Num()) { continue; }
				if (Zone.CityAt(Zone.Cursor).IsSet())
				{
					// 轮到城（f3）：射程内有敌人就由城主（空缺时王）下「城出手」，打不着或下不成就空过，免得后面的人轮不到
					const FCityHandle CityHandle = Zone.CityAt(Zone.Cursor);
					if (const FCity* Own = World.GetCities().Find(CityHandle); Own && World.IsPlayerControlled(Own->Civilization) && Own->Citizens.ContainsByPredicate([&World](FPersonHandle C) { return XWMorale::IsPlayerDirected(World, C); })) { continue; }   // 等玩家：玩家指挥的人所在的城（L7b）
					const int32 CursorBefore = Zone.Cursor;
					const int32 ZonesBefore = World.BattleZones.Num();
					const FCityObservation CityObs = XWObserve::ObserveCity(World, CityHandle);
					const FCity* City = World.GetCities().Find(CityHandle);
					if (City && CityObs.Issuer.IsSet())
					{
						if (const FXWCommand* Shot = PickCityAttack(World, CityObs))
						{
							FRuleStats& CityStats = World.RuleStats.FindOrAdd(City->Civilization);
							if (CityStats.ByVerb.Num() == 0) { CityStats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
							FXWCommand C = *Shot;
							C.Reason = XWText::Str(TEXT("Rule.Why.CityTurnShoots"));
							IssueOne(World, CityStats, C);
						}
					}
					if (World.BattleZones.IsValidIndex(Z) && World.BattleZones[Z].Cursor < World.BattleZones[Z].Order.Num() && World.BattleZones[Z].CityAt(World.BattleZones[Z].Cursor) == CityHandle)
					{
						XWBattle::PassCity(World, CityHandle);
					}
					const bool bMoved = World.BattleZones.Num() != ZonesBefore || !World.BattleZones.IsValidIndex(Z) || World.BattleZones[Z].Cursor != CursorBefore;
					if (bMoved) { bCityPassed = true; break; }   // 队列动过了，从头再看
					continue;   // 城出手、空过都没成（极少见）：看下一个区域
				}
				const FPersonHandle A = XWBattle::GetCurrentActor(World, Z);
				const FPerson* P = World.GetEntities().FindPerson(A);
				if (P && P->Civilization.IsSet() && !P->IsMonster() && P->IsOnMap() && P->IsStanding()
					&& !XWMorale::IsPlayerDirected(World, A)) { Actor = A; }   // 玩家指挥的人：等玩家（L7b）
			}
			if (bCityPassed) { continue; }
			if (!Actor.IsSet()) { return; }
			const FPerson* P = World.GetEntities().FindPerson(Actor);
			FRuleStats& Stats = World.RuleStats.FindOrAdd(P->Civilization);
			if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
			const FBattleIntent* Intent = Skip.BattleIntents.FindByPredicate([Actor](const FBattleIntent& I) { return I.Members.Contains(Actor); });   // g6a
			ActInBattle(World, Actor, Stats, Intent);
			if (XWBattleState::FindZoneOf(World, Actor) != INDEX_NONE && XWBattle::IsTurnOf(World, Actor))
			{
				XWBattle::Pass(World, Actor);   // 指令没下成（极少见）：直接空过，别让队列卡住
			}
		}
	}

	// ---- 救助 / 处决（f2） ----

	/** 这一格上倒着的本国人（按句柄序取第一个） */
	FPersonHandle DownedOwnAt(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		FPersonHandle Out;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Tile))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Civilization == Civ && P->IsIncapacitated() && (!Out.IsSet() || H < Out)) { Out = H; }
		}
		if (Out.IsSet()) { return Out; }
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)   // 倒下的人不占格，占格表里可能没有：再按位置找一遍
		{
			if (P.Civilization == Civ && P.IsOnMap() && P.TileIndex == Tile && P.IsIncapacitated() && (!Out.IsSet() || H < Out)) { Out = H; }
		});
		return Out;
	}

	/**
	 * 占城（f5）：挨着交战国城防空了的城（城里一个站得起来的人都没有），「进城」就是占城，下了它。成了返回 true。
	 * 不专门派人去占（观察层看不出远处的城空没空），也不攻城（用户 2026-10-05 定甲）；占下的城不摧毁
	 */
	bool TryCapture(FXWWorld& World, FPersonHandle H, FRuleStats& Stats)
	{
		bool bCapture = false;
		if (World.CanEnterCity(H, nullptr, &bCapture) != ECityPassResult::Ok || !bCapture) { return false; }
		FXWCommand C;
		C.Verb = ECommandVerb::EnterCity;
		C.Issuer = H;
		C.Reason = XWText::Str(TEXT("Rule.Why.Capture"));
		return IssueOne(World, Stats, C);
	}

	/**
	 * 处决（f2）：同一格有倒下的敌人就下「处决」；挨着就先走过去再处决。成了返回 true
	 */
	bool TryExecute(FXWWorld& World, FPersonHandle H, FRuleStats& Stats)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap()) { return false; }
		bool bAny = false;   // 先便宜地看一眼：1 格内有没有倒下的人，没有就不去算局面
		World.GetEntities().ForEachPerson([&](FPersonHandle OH, const FPerson& O)
		{
			if (!bAny && O.IsOnMap() && (O.IsIncapacitated() || XWMorale::IsSurrendered(World, OH)) && World.GetGrid().GetDistance(O.TileIndex, P->TileIndex) <= 1) { bAny = true; }
		});
		if (!bAny) { return false; }
		FPersonObservation Obs = XWObserve::ObservePerson(World, H);
		// 手上的主线神谕要献上时，倒下的人和怪物先不处决，留给王献（第一版落地 L5b）
		const bool bKeep = XWOracles::WantsOffer(World, P->Civilization);
		auto Spare = [bKeep](FPersonHandle) { return bKeep; };
		// 俘获（第一版落地 L7b）：倒下的是信徒以上的就俘，凡人处决；投降的一律俘（L8c7-1，用户定，L7b 待审 h9）
		auto FindExecute = [&Spare, &World](const FPersonObservation& O)
		{
			const FXWCommand* Take = O.Actions.FindByPredicate([&World](const FXWCommand& C)
			{
				const FPerson* T = C.Verb == ECommandVerb::CaptureFallen ? World.GetEntities().FindPerson(C.Target) : nullptr;
				return T && ((T->IsIncapacitated() && T->Rank >= ESequenceRank::Believer) || XWMorale::IsSurrendered(World, C.Target));
			});
			return Take ? Take : O.Actions.FindByPredicate([&Spare](const FXWCommand& C) { return C.Verb == ECommandVerb::ExecuteFallen && !Spare(C.Target); });
		};
		if (const FXWCommand* Exec = FindExecute(Obs))
		{
			FXWCommand C = *Exec;
			C.Reason = XWText::Str(TEXT("Rule.Why.ExecuteHere"));
			return IssueOne(World, Stats, C);
		}
		for (const FObservedPerson& O : Obs.People)
		{
			if (!O.bHostile || !O.bDowned || World.GetGrid().GetDistance(O.Tile, P->TileIndex) != 1 || Spare(O.Handle)) { continue; }
			const FXWCommand* Step = Obs.Actions.FindByPredicate([&O](const FXWCommand& C) { return C.Verb == ECommandVerb::Move && C.Tile == O.Tile; });
			if (!Step) { continue; }
			FXWCommand M = *Step;
			M.Reason = XWText::Str(TEXT("Rule.Why.WalkToFallen"));
			if (!IssueOne(World, Stats, M)) { continue; }
			Obs = XWObserve::ObservePerson(World, H);
			if (const FXWCommand* Exec = FindExecute(Obs))
			{
				FXWCommand C = *Exec;
				C.Reason = XWText::Str(TEXT("Rule.Why.Execute"));
				return IssueOne(World, Stats, C);
			}
			return false;
		}
		return false;
	}

	/**
	 * 派人救倒下的本国人（f2）：本文明在外救人的没到「同时救助上限」；倒下的人按倒下得早的先（剩余回合少）；
	 * 那一格附近（「遇敌回撤距离」+ 1 格）看得见敌人就先不派。先找地图上离他最近、没在交战、走得到、在「救助最远距离」内的本国人（有别的工作就改成救人），
	 * 没有就从最近一座还能外派、在距离内的城派一个出去
	 */
	void DispatchRescuers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return; }
		int32 Rescuers = 0;
		TSet<int32> Targeted;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Rescue && P && P->Civilization == CivHandle) { ++Rescuers; Targeted.Add(J.Value.TargetTile); }
		}
		const int32 Cap = (int32)XWAIRules::GetThreshold(TEXT("MaxRescuers"));
		if (Rescuers >= Cap) { return; }
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("RescueMaxDistance"));
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<TPair<FPersonHandle, int32>> Threats = VisibleThreats(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);

		TArray<FPersonHandle> Downed;
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsOnMap() && P->IsIncapacitated() && !Targeted.Contains(P->TileIndex)) { Downed.Add(H); }
		}
		Algo::StableSortBy(Downed, [&World](FPersonHandle H) { return World.GetEntities().FindPerson(H)->DownedTurn; });   // 倒下得早的先

		for (FPersonHandle D : Downed)
		{
			if (Rescuers >= Cap) { return; }
			const int32 Tile = World.GetEntities().FindPerson(D)->TileIndex;
			// 附近看得见的敌人：每个都要附近本国人够打它（出征人数，同 f1）才派；有一个不够就先不派（用户 2026-10-05 定甲）
			if (Threats.ContainsByPredicate([&World, CivHandle, Tile, SafeDistance](const TPair<FPersonHandle, int32>& T)
			{
				return World.GetGrid().GetDistance(T.Value, Tile) <= SafeDistance && !EnoughToFight(World, CivHandle, T.Key, T.Value);
			}))
			{
				continue;
			}
			FPersonJob Job;
			Job.Kind = EPersonJobKind::Rescue;
			Job.TargetTile = Tile;
			Job.SinceTurn = World.GetCurrentTurn();
			const FHexOffset O = World.GetGrid().ToOffset(Tile);
			const FString Why = XWText::Fmt(TEXT("Rule.Why.RescueGo"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Name"), FText::FromString(World.GetEntities().FindPerson(D)->Name));

			// ① 地图上的本国人：最近的、没交战、不是商人、站着、走得到
			FPersonHandle Near;
			int32 NearDist = MAX_int32;
			float NearCare = 0.0f;
			for (FPersonHandle H : Civ->People)   // 去救的人：在乎他的先（在乎度高的先），一样再比远近（1e-4）
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsOnMap() || !P->IsStanding() || IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE) { continue; }
				const int32 Dist = World.GetGrid().GetDistance(P->TileIndex, Tile);
				const float Care = FMath::Max(0.0f, XWBonds::GetCare(World, H, D));
				if (Dist > Range || Care < NearCare || (Care == NearCare && Dist >= NearDist)) { continue; }
				if (Dist > 0 && !PathExists(World, *Knowledge, Walk, P->TileIndex, Tile, H)) { continue; }
				Near = H;
				NearDist = Dist;
				NearCare = Care;
			}
			if (Near.IsSet())
			{
				const FPersonJob* Old = World.PersonJobs.Find(Near);
				Job.Home = Old ? Old->Home : World.GetCities().GetCityOf(Near);
				World.PersonJobs.Add(Near, Job);   // 有别的工作就改成救人
				++Stats.Dispatched;
				++Rescuers;
				continue;
			}

			// ② 从最近一座还能外派的城派
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(CivHandle, Cities);
			const FCity* From = nullptr;
			FCityHandle FromHandle;
			int32 FromDist = MAX_int32;
			for (FCityHandle C : Cities)   // 注册表序：同距离取先登记的
			{
				const FCity* City = World.GetCities().Find(C);
				const int32 Dist = City ? World.GetGrid().GetDistance(City->CenterTile, Tile) : MAX_int32;
				if (!City || Dist > Range || Dist >= FromDist || DispatchRoom(World, C, *City) <= 0) { continue; }
				From = City;
				FromHandle = C;
				FromDist = Dist;
			}
			if (!From) { continue; }
			const FPersonHandle Pick = PickWorker(World, *From, *Civ, World.GetKingOf(CivHandle), EPersonJobKind::Rescue);
			if (!Pick.IsSet()) { continue; }
			Job.Home = FromHandle;
			if (SendOut(World, Stats, Pick, Job, Why)) { ++Rescuers; }
		}
	}

	/** 救人的这回合做什么：那一格已经没有倒下的本国人（救回去了或死了）就结束；到了就下「救助」；没到就走 */
	bool DoRescue(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const FPersonHandle Target = DownedOwnAt(World, P.Civilization, Job.TargetTile);
		if (!Target.IsSet()) { OutWhyEnd.Set(TEXT("RescueTargetGone")); return false; }
		if (P.TileIndex == Job.TargetTile)
		{
			if (const FXWCommand* Rescue = Obs.Actions.FindByPredicate([Target](const FXWCommand& C) { return C.Verb == ECommandVerb::RescueFallen && C.Target == Target; }))
			{
				Order(Out, *Rescue, XWText::Str(TEXT("Rule.Why.RescueHere")));
			}
			return true;
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		const FHexOffset O = World.GetGrid().ToOffset(Job.TargetTile);
		FJobEnd Fail;
		if (MoveToward(World, Handle, P, Obs, Job.TargetTile, XWText::Fmt(TEXT("Rule.Why.RescueWalk"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)), Out, &Fail)) { return true; }
		if (World.GetCurrentTurn() - Job.SinceTurn < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }
		OutWhyEnd.SetWith(TEXT("NoPathToTarget"), Fail);
		return false;
	}

	// ---- 出征（f4） ----

	/** 这座城按名额还能派几个（同 `DispatchRoom`，但不看城边有没有敌人——迎击城边的怪正是那种时候） */
	int32 QuotaRoom(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		int32 Out = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs) { if (J.Value.Home == CityHandle) { ++Out; } }
		const int32 Ratio = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("OutworkPopulationRatio")));
		const int32 Pop = City.Citizens.Num();
		return FMath::Min((Pop + Out) / Ratio - Out, Pop - (int32)XWAIRules::GetThreshold(TEXT("MinStayInCity")));
	}

	/** 一队出征的人（同一个 Id 的「出征」工作，按句柄排） */
	TArray<FPersonHandle> ExpeditionTeam(const FXWWorld& World, FName Id)
	{
		TArray<FPersonHandle> Team;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs) { if (J.Value.Kind == EPersonJobKind::Expedition && J.Value.Id == Id) { Team.Add(J.Key); } }
		Team.Sort();
		return Team;
	}

	/** 离 Tile 最近（3 格内）的站着的、对这个文明敌对的人（怪物、失控者、交战国的人）：出征的目标会走动，每回合按它最新的位置找 */
	FPersonHandle FindTargetNear(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, int32* OutTile)
	{
		FPersonHandle Best;
		int32 BestDist = 4;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
		{
			if (!O.IsOnMap() || !O.IsStanding() || !IsHostileTo(World, Civ, O)) { return; }
			const int32 D = World.GetGrid().GetDistance(O.TileIndex, Tile);
			if (D < BestDist || (D == BestDist && Best.IsSet() && H < Best)) { Best = H; BestDist = D; }
		});
		if (OutTile && Best.IsSet()) { *OutTile = World.GetEntities().FindPerson(Best)->TileIndex; }
		return Best;
	}

	struct FExpeditionTarget { FPersonHandle Enemy; int32 Tile; int32 Distance; FString What; };

	/** 出征的目标（f4、f5，见下面 `DispatchExpedition` 的说明）：按离最近本国城的距离从近到远 */
	TArray<FExpeditionTarget> ExpeditionTargets(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		TArray<FExpeditionTarget> Targets;
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Knowledge) { return Targets; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		auto NearestCityDist = [&](int32 Tile)
		{
			int32 Best = MAX_int32;
			for (FCityHandle C : Cities) { if (const FCity* City = World.GetCities().Find(C)) { Best = FMath::Min(Best, World.GetGrid().GetDistance(City->CenterTile, Tile)); } }
			return Best;
		};
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("ExpeditionMaxDistance"));
		const bool bFar = XWAIRules::GetThreshold(TEXT("ExpeditionHuntNestMothers")) > 0.0f;   // 默认关：只迎击城边的怪
		for (const FMonsterNest& Nest : World.MonsterNests)   // 巢穴格见过的巢母
		{
			const FPerson* M = World.GetEntities().FindPerson(Nest.Mother);
			if (!M || !M->IsOnMap() || !M->IsStanding() || !Knowledge->IsExplored(M->TileIndex)) { continue; }
			const int32 D = NearestCityDist(M->TileIndex);
			const bool bNear = D <= (int32)XWAIRules::GetThreshold(TEXT("NestClearCityDistance"));   // 清巢（晋升补给，L8c6-5）：巢挨着本国的城就去打，掉奇珍与战略资源
			if ((bFar && D <= Range) || bNear) { Targets.Add({ Nest.Mother, M->TileIndex, D, XWText::Str(TEXT("Rule.Why.ClearNest")) }); }
		}
		const int32 Edge = (int32)XWAIRules::GetThreshold(TEXT("CityMonsterRange"));
		for (const TPair<FPersonHandle, int32>& T : VisibleThreats(World, CivHandle))   // 城边的怪；进了本国领土的交战国的人（f5）
		{
			const FPerson* M = World.GetEntities().FindPerson(T.Key);
			if (!M || Targets.ContainsByPredicate([&T](const FExpeditionTarget& X) { return X.Enemy == T.Key; })) { continue; }
			const int32 D = NearestCityDist(T.Value);
			if (M->IsMonster())
			{
				if (D <= Edge) { Targets.Add({ T.Key, T.Value, D, XWText::Str(TEXT("Rule.Why.MonsterAtCity")) }); }
				continue;
			}
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T.Value));
			if (Owner && Owner->Civilization == CivHandle) { Targets.Add({ T.Key, T.Value, D, XWText::Str(TEXT("Rule.Why.Intruder")) }); }
		}
		Algo::StableSortBy(Targets, [](const FExpeditionTarget& T) { return T.Distance; });
		return Targets;
	}

	/** 出征挑人（f4）：From 城里四维总和高的先；三档要先挑一个初阶以上的；Forced（大模型选的精英，g6b）先进队。凑不够 Need 返回 false */
	bool PickSquad(const FXWWorld& World, const FCity& From, FPersonHandle King, int32 Need, bool bNeedExtraordinary, FPersonHandle Forced, TArray<FPersonHandle>& Squad)
	{
		TArray<FPersonHandle> Pool;
		for (FPersonHandle H : From.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || H == XWGovernor::GetGovernor(World, From) || H == King || World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
			if (H == Forced || IsReserved(World, H)) { continue; }
			Pool.Add(H);
		}
		auto Power = [&World](FPersonHandle H)   // 四维总和 × 教义对出征的倾向（5j）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			float Sum = 0.0f;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Sum += P->GetEffectiveAttribute((EAttribute)A); }
			return Sum * JobLean(World, H, EPersonJobKind::Expedition);
		};
		Algo::StableSortBy(Pool, [&Power](FPersonHandle H) { return -Power(H); });
		Squad.Reset();
		if (Forced.IsSet()) { Squad.Add(Forced); }
		const FPerson* ForcedP = Forced.IsSet() ? World.GetEntities().FindPerson(Forced) : nullptr;
		if (bNeedExtraordinary && !(ForcedP && ForcedP->Rank != ESequenceRank::Mortal))
		{
			const int32 I = Pool.IndexOfByPredicate([&World](FPersonHandle H) { return World.GetEntities().FindPerson(H)->Rank != ESequenceRank::Mortal; });
			if (I == INDEX_NONE) { return false; }
			Squad.Add(Pool[I]);
			Pool.RemoveAt(I);
		}
		if (Squad.Num() > 0)   // 其余按领队的在乎度挑（同分按四维），1e-4
		{
			const FPersonHandle Leader = Squad[0];
			Algo::StableSortBy(Pool, [&World, Leader](FPersonHandle H) { return -XWBonds::GetCare(World, Leader, H); });
		}
		for (FPersonHandle H : Pool) { if (Squad.Num() < Need) { Squad.Add(H); } }
		return Squad.Num() >= Need;
	}

	/**
	 * 派一队出征（f4）：本文明在外的队没到「同时出征队数」。目标（这个文明见过的）：巢穴格见过的巢母、本文明揭晓过的古冢里还活着的守墓者、
	 * 本国城中心「城边怪范围」格内看得见的怪物和失控者、本国领土里看得见的交战国的人（f5）；按离最近本国城的距离从近到远（巢母、守墓者要在「出征最远距离」内）。
	 * 人数按目标所在的那一群（`GroupNeed`，同 f1），群里有三档要至少 1 个初阶以上；别的队目标「敌群范围」内的算同一群，不另派；
	 * 从一座按名额（不看城边敌人）够派的城出，挑有效四维总和最高的
	 */
	void DispatchExpedition(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return; }
		TSet<FName> Teams;
		TSet<int32> Targeted;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Expedition && P && P->Civilization == CivHandle) { Teams.Add(J.Value.Id); Targeted.Add(J.Value.TargetTile); }
		}
		if (Teams.Num() >= (int32)XWAIRules::GetThreshold(TEXT("MaxExpeditions"), Civ)) { return; }

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		const TArray<FExpeditionTarget> Targets = ExpeditionTargets(World, CivHandle);

		const FPersonHandle King = World.GetKingOf(CivHandle);
		const int32 GroupRadius = (int32)XWAIRules::GetThreshold(TEXT("EnemyGroupRange"));
		for (const FExpeditionTarget& T : Targets)
		{
			if (Targeted.Array().ContainsByPredicate([&World, &T, GroupRadius](int32 X) { return World.GetGrid().GetDistance(X, T.Tile) <= GroupRadius; })) { continue; }   // 同一群已经有队在打
			bool bNeedExtraordinary = false;
			const int32 Need = GroupNeed(World, CivHandle, T.Enemy, T.Tile, bNeedExtraordinary);
			// 从离目标最近、名额够全队的城派
			const FCity* From = nullptr;
			FCityHandle FromHandle;
			int32 FromDist = MAX_int32;
			for (FCityHandle C : Cities)
			{
				const FCity* City = World.GetCities().Find(C);
				const int32 D = City ? World.GetGrid().GetDistance(City->CenterTile, T.Tile) : MAX_int32;
				if (!City || D >= FromDist || QuotaRoom(World, C, *City) < Need) { continue; }
				From = City;
				FromHandle = C;
				FromDist = D;
			}
			if (!From) { continue; }
			TArray<FPersonHandle> Squad;
			if (!PickSquad(World, *From, King, Need, bNeedExtraordinary, FPersonHandle(), Squad)) { continue; }
			// 全队要都出得了城：城周围能站、从那里走得到目标附近的格要够人数（一格只站一人），不够就别派，免得派一半当回合收队、下回合又派
			{
				const FPersonObservation LeaveObs = XWObserve::ObservePerson(World, Squad[0]);
				const FMovementCostParams Walk = CivWalkParams(World, *Civ);
				int32 Exits = 0;
				for (const FXWCommand& C : LeaveObs.Actions)
				{
					if (C.Verb != ECommandVerb::LeaveCity || !World.GetGrid().IsValidIndex(C.Tile)) { continue; }
					if (World.GetGrid().GetDistance(C.Tile, T.Tile) <= 1 || PathExists(World, *Knowledge, Walk, C.Tile, T.Tile)) { ++Exits; }
				}
				if (Exits < Need) { continue; }
			}

			FPersonJob Job;
			Job.Kind = EPersonJobKind::Expedition;
			Job.Home = FromHandle;
			Job.TargetTile = T.Tile;
			Job.Id = FName(*FString::Printf(TEXT("Expedition_%d_%d"), World.GetCurrentTurn(), T.Tile));
			Job.SinceTurn = World.GetCurrentTurn();
			const FPerson* M = World.GetEntities().FindPerson(T.Enemy);
			const FString Why = XWText::Fmt(TEXT("Rule.Why.Expedition"), TEXT("What"), FText::FromString(T.What), TEXT("Target"), FText::FromString(M ? M->Name : FString(TEXT("?"))), TEXT("Need"), XWText::Int(Need), TEXT("Squad"), XWText::Int(Squad.Num()));
			TArray<FPersonJob> Jobs;
			Jobs.Init(Job, Squad.Num());
			SendTeam(World, Stats, Squad, Jobs, Why);
			if (ExpeditionTeam(World, Job.Id).Num() > 0) { ++Stats.Expeditions; }
			return;   // 一回合派一队
		}
	}

	/**
	 * 出征的人这回合做什么：按目标最新的位置更新；目标没了收队；活着站着的队员少于所需人数、或超过「出征最多回合」就收队。
	 * 离目标远就朝它旁边走；到了「出征集合距离」内先停下，全队都到（或等满「工作最多等」）再出手（射程内打、否则走过去打）
	 */
	bool DoExpedition(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const TArray<FPersonHandle> Team = ExpeditionTeam(World, Job.Id);
		const bool bLeader = Team.Num() > 0 && Team[0] == Handle;
		auto Disband = [&World, &Team, Handle]() { for (FPersonHandle H : Team) { if (H != Handle) { World.PersonJobs.Remove(H); } } };

		int32 TargetTile = INDEX_NONE;
		const FPersonHandle Target = FindTargetNear(World, P.Civilization, Job.TargetTile, &TargetTile);
		if (!Target.IsSet())
		{
			OutWhyEnd.Set(TEXT("TargetGone"));
			if (bLeader) { ++Stats.ExpeditionDone; Disband(); }
			return false;
		}
		Job.TargetTile = TargetTile;
		for (FPersonHandle H : Team) { if (FPersonJob* J = World.PersonJobs.Find(H)) { J->TargetTile = TargetTile; } }

		int32 Alive = 0;
		bool bExtraordinary = false;
		for (FPersonHandle H : Team)
		{
			const FPerson* M = World.GetEntities().FindPerson(H);
			if (M && M->IsOnMap() && M->IsStanding()) { ++Alive; if (M->Rank != ESequenceRank::Mortal) { bExtraordinary = true; } }
		}
		bool bNeedExtraordinary = false;   // 每回合按目标最新的位置重算那一群要几个人（用户 2026-10-05 定甲）
		if (Alive < GroupNeed(World, P.Civilization, Target, TargetTile, bNeedExtraordinary) || (bNeedExtraordinary && !bExtraordinary))
		{
			OutWhyEnd.Set(TEXT("TooFewLeft"));
			if (bLeader) { ++Stats.ExpeditionAborts; Disband(); }
			return false;
		}
		if (World.GetCurrentTurn() - Job.SinceTurn > (int32)XWAIRules::GetThreshold(TEXT("ExpeditionMaxTurns")))
		{
			OutWhyEnd.Set(TEXT("TooLong"));
			if (bLeader) { ++Stats.ExpeditionAborts; Disband(); }
			return false;
		}

		const int32 Gather = (int32)XWAIRules::GetThreshold(TEXT("ExpeditionGatherDistance"));
		const int32 Dist = World.GetGrid().GetDistance(P.TileIndex, TargetTile);
		if (Dist <= Gather)
		{
			if (Job.Misses == 0) { Job.Misses = World.GetCurrentTurn(); }   // 到集合距离的回合
			bool bAll = true;
			for (FPersonHandle H : Team)
			{
				const FPerson* M = World.GetEntities().FindPerson(H);
				if (M && M->IsOnMap() && M->IsStanding() && World.GetGrid().GetDistance(M->TileIndex, TargetTile) > Gather) { bAll = false; }
			}
			if (!bAll && World.GetCurrentTurn() - Job.Misses < (int32)XWAIRules::GetThreshold(TEXT("JobMaxWait"))) { return true; }   // 等人
			bool bAttacked = false;
			if (TryFight(World, Handle, Stats, bAttacked)) { return true; }
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		// 朝目标旁边走（目标格自己被占着，寻路走不进去）
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(TargetTile, Around);
		Algo::StableSortBy(Around, [&World, &P](int32 T) { return World.GetGrid().GetDistance(P.TileIndex, T); });
		const FPerson* Self = World.GetEntities().FindPerson(Handle);
		if (!Self) { return true; }
		for (int32 T : Around)
		{
			if (T == INDEX_NONE || T == P.TileIndex) { continue; }
			FJobEnd Fail;
			if (MoveToward(World, Handle, *Self, Obs, T, XWText::Fmt(TEXT("Rule.Why.ExpeditionWalk"), TEXT("Distance"), XWText::Int(Dist)), Out, &Fail)) { return true; }
		}
		return true;   // 一时走不了：原地等（超时会收队）
	}

	// ---- 当专家 / 离岗（d4） ----

	float TileValue(const FXWWorld& World, int32 Tile, const FCivilization& Civ)
	{
		return XWAIRules::WeightedYield(FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), Tile, &Civ.Progress), &Civ);
	}

	/** 一个专家在这种区域值多少：专家产出 + 每个专家额外的信仰（按产出权重） */
	float SpecialistValue(const FXWWorld& World, EDistrictType Type, const FCivilization& Civ)
	{
		FYields Y = XWSpecialist::GetYieldPerSpecialist(Type);
		Y.Add(EYieldType::Faith, World.SpecialistParams.FaithPerSpecialist);
		return XWAIRules::WeightedYield(Y, &Civ);
	}

	/** 本城领土里能耕、没人耕的格里最好的一格值多少（口径同市民分配；没有就 0） */
	float BestFreeTileValue(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const FCivilization& Civ)
	{
		TArray<int32> Workable;
		World.GetCities().GetWorkableTiles(CityHandle, World.GetGrid(), World.CityParams, Workable);
		TSet<int32> Worked;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments) { Worked.Add(W.Value); }
		float Best = 0.0f;
		for (int32 Tile : Workable)
		{
			if (Tile == City.CenterTile || Worked.Contains(Tile) || World.GetCities().GetTileOwner(Tile) != CityHandle) { continue; }
			if (!XWCityYields::IsTileWorkable(World.GetMap().GetTile(Tile), World.GetDistricts().CityHasBuildingTag(CityHandle, TEXT("WaterWork"))) || World.GetMap().HasConstructedWonder(Tile)
				|| World.GetDistricts().HasDistrictAt(Tile) || World.GetCities().IsTileReserved(Tile)) { continue; }   // 区域格、在建占着的格不能耕（2026-10-07）
			Best = FMath::Max(Best, TileValue(World, Tile, Civ));
		}
		return Best;
	}

	/** 本城净食物：产出 − 市民 × 每人吃粮（口径同城市成长） */
	float NetFood(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		int32 Eaters = 0;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P) { ++Eaters; }
		}
		return World.ComputeCityYields(CityHandle).Get(EYieldType::Food) - Eaters * World.GrowthParams.FoodPerCitizen;
	}

	/**
	 * 这个区域的空位该派谁：没分到地的先，再挑耕的那格最差的；城主、王、倒下的、已经是专家的、这回合刚离岗的不挑。
	 * 净收益 = 专家值 −「机会」（他耕的那格与空着的最好一格取高）≥「当专家最低净收益」，从地里抽人还要抽完净食物 ≥ 0。没人合适返回空
	 */
	FPersonHandle FindStaff(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const FCivilization& Civ, FPersonHandle King,
		float Value, bool bFaithlessOnly, const TSet<FPersonHandle>& Skip, FString& OutWhy)
	{
		FPersonHandle Pick;
		float PickTile = TNumericLimits<float>::Max();
		int32 PickWork = INDEX_NONE;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || H == XWGovernor::GetGovernor(World, City) || H == King || P->IsIncapacitated() || Skip.Contains(H)) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || (bFaithlessOnly && P->MainGod.IsSet())) { continue; }
			const int32* Work = City.WorkAssignments.Find(H);
			const float V = Work ? TileValue(World, *Work, Civ) : -1.0f;
			if (V < PickTile) { Pick = H; PickTile = V; PickWork = Work ? *Work : INDEX_NONE; }
		}
		if (!Pick.IsSet()) { return Pick; }
		const float Opportunity = FMath::Max(FMath::Max(PickTile, 0.0f), BestFreeTileValue(World, CityHandle, City, Civ));
		if (Value - Opportunity < XWAIRules::GetThreshold(TEXT("SpecialistMinNetGain"))) { return FPersonHandle(); }
		if (PickWork != INDEX_NONE)
		{
			const float TileFood = FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), PickWork, &Civ.Progress).Get(EYieldType::Food);
			if (NetFood(World, CityHandle, City) - TileFood < 0.0f) { return FPersonHandle(); }
		}
		OutWhy = PickWork == INDEX_NONE
			? XWText::Fmt(TEXT("Rule.Why.SpecialistNoTile"), TEXT("Value"), XWText::Num(Value, 1), TEXT("Best"), XWText::Num(Opportunity, 1))
			: XWText::Fmt(TEXT("Rule.Why.SpecialistBetter"), TEXT("Value"), XWText::Num(Value, 1), TEXT("Best"), XWText::Num(Opportunity, 1));
		return Pick;
	}

	/** 城受威胁：市中心步行 5 步内有交战国的人或怪物站着（派城墙守卫用，建筑岗位 3d-4） */
	bool CityThreatened(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FRangeDef* Range = XWSpatial::FindRange(TEXT("Walk5"));
		if (!City || !Range || City->CenterTile == INDEX_NONE) { return false; }
		TArray<FSpatialPersonHit> Hits;
		XWSpatial::GetPeopleWithin(World, City->CenterTile, Range->Radius, Range->Distance, Hits, [&World, City](FPersonHandle H)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding()) { return false; }
			return P->IsMonster() || (P->Civilization.IsSet() && XWRelations::IsAtWar(World.GetEntities(), P->Civilization, City->Civilization));
		});
		return Hits.Num() > 0;
	}

	/** 一个岗位对 AI 值多少：有专家产出的照旧；城墙守卫看受不受威胁、古树林隐修看民心（建筑岗位 3d-4）；0 = 不派、在岗的会离岗 */
	/** 首都库里有没有安抚物（AI 派铁匠用，第 4 步 4d-2） */
	bool CapitalHasAppeasement(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCityHandle Capital = City ? World.GetCities().GetCapitalOf(City->Civilization) : FCityHandle();
		if (!Capital.IsSet()) { return false; }
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		return Stock.ContainsByPredicate([&World](FItemHandle H)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return Def && Def->Category == XWItems::GetAppeasementCategory();
		});
	}

	float PostValue(const FXWWorld& World, FCityHandle CityHandle, FDistrictHandle DH, const FCivilization& Civ)
	{
		const FDistrict* D = World.GetDistricts().Find(DH);
		if (!D) { return 0.0f; }
		const FName Craft = XWBuildingPosts::GetPostCraft(World, DH);
		if (XWSpecialist::AcceptsSpecialists(D->Type))
		{
			const float Value = SpecialistValue(World, D->Type, Civ);
			// 铁匠（4d-2）：打造要有铁匠在岗——首都库里有安抚物时，工匠区岗位至少值 SmithPostValue
			if (Craft == TEXT("Craft.Smithing") && CapitalHasAppeasement(World, CityHandle)) { return FMath::Max(Value, XWAIRules::GetThreshold(TEXT("SmithPostValue"))); }
			return Value;
		}
		if (Craft == TEXT("Craft.Guard")) { return CityThreatened(World, CityHandle) ? XWAIRules::GetThreshold(TEXT("GuardPostValue")) : 0.0f; }
		if (Craft == TEXT("Craft.Contemplation")) { return XWSerenity::ComputeCityMorale(CityHandle, World).Level > ESerenityLevel::Calm ? XWAIRules::GetThreshold(TEXT("HermitPostValue")) : 0.0f; }
		return 0.0f;
	}

	/** 城里的人当专家 / 离岗：每座城每回合一遍，在派外出工作之后（外出先挑人） */
	bool NeedsService(const FXWWorld& World, FPersonHandle H);
	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock);

	/** 侍奉（晋升补给，第一版落地 L8c6-5）：这座城里只差侍奉的人，凑得齐安抚物的先（市民名单序）；王、城主、手上有工作或差事的不算 */
	FPersonHandle FindServant(const FXWWorld& World, const FCity& City, FPersonHandle King, const TSet<FPersonHandle>& Skip)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(City.Civilization);
		TArray<FItemHandle> Stock;
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Stock); }
		Stock.Sort();
		FPersonHandle Fallback;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || Skip.Contains(H) || !P->IsStanding() || H == King || H == XWGovernor::GetGovernor(World, City) || IsReserved(World, H)) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || World.PersonJobs.Contains(H) || XWErrands::IsBusy(World, H) || !NeedsService(World, H)) { continue; }
			if (XWAIDecisions::GetGoal(World, H) == TEXT("AimFaith") || PickPromotionItems(World, H, *P, Stock).Num() > 0) { return H; }   // 敬神的先（L8c6-7）
			if (!Fallback.IsSet()) { Fallback = H; }
		}
		return Fallback;
	}

	void StaffSpecialists(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const float MinGain = XWAIRules::GetThreshold(TEXT("SpecialistMinNetGain"));
		const FPersonHandle King = World.GetKingOf(CivHandle);
		const bool bConvert = Civ->PrimaryGod.IsSet() && XWProgress::IsUnlocked(EUnlockType::Other, TEXT("ConvertFaithless"), Civ->Progress, World.GetTrees());
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			TArray<FDistrictHandle> Posts;
			World.GetDistricts().GetDistrictsOf(CityHandle, Posts);
			Posts.RemoveAll([&World](FDistrictHandle DH) { const FDistrict* D = World.GetDistricts().Find(DH); return !D || World.GetDistricts().GetSpecialistSlots(DH) <= 0; });   // 有岗位就算（3d-4：城墙守卫、古树林隐修没有专家产出也收人）
			TMap<FDistrictHandle, float> PostValues;
			for (FDistrictHandle DH : Posts) { PostValues.Add(DH, PostValue(World, CityHandle, DH, *Civ)); }
			Algo::StableSortBy(Posts, [&PostValues](FDistrictHandle DH) { return -PostValues[DH]; });   // 专家值高的先填
			TSet<FPersonHandle> LeftThisTurn;
			for (FDistrictHandle DH : Posts)
			{
				const EDistrictType Type = World.GetDistricts().Find(DH)->Type;
				const float Value = PostValues[DH];
				const bool bConvertHere = bConvert && Type == EDistrictType::HolySite;   // 皈依神启：圣地先给没有信仰的人

				// 离岗：空着的好地比当专家强；或圣地的专家已经有信仰、又有没信仰的人能接替
				const TArray<FPersonHandle> Staff = World.GetDistricts().Find(DH)->Specialists;
				for (FPersonHandle H : Staff)
				{
					const FCity* City = World.GetCities().Find(CityHandle);
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!City || !P) { continue; }
					if (Type == EDistrictType::HolySite && NeedsService(World, H)) { continue; }   // 侍奉还没满：不离岗（L8c6-5）
					FString Why;
					const float Free = BestFreeTileValue(World, CityHandle, *City, *Civ);
					if (Free - Value >= MinGain)
					{
						Why = XWText::Fmt(TEXT("Rule.Why.TileBetter"), TEXT("Free"), XWText::Num(Free, 1), TEXT("Value"), XWText::Num(Value, 1));
					}
					else if (bConvertHere && P->MainGod.IsSet())
					{
						FString Unused;
						TSet<FPersonHandle> Skip = LeftThisTurn;
						Skip.Add(H);
						if (FindStaff(World, CityHandle, *City, *Civ, King, Value, true, Skip, Unused).IsSet()) { Why = XWText::Str(TEXT("Rule.Why.LetUnbelieverConvert")); }
					}
					if (Why.IsEmpty()) { continue; }
					FXWCommand C;
					C.Verb = ECommandVerb::LeaveSpecialist;
					C.Issuer = H;
					C.Reason = Why;
					if (IssueOne(World, Stats, C)) { LeftThisTurn.Add(H); }
				}

				// 当专家：空位从高到低填，没人合适就停
				while (World.GetDistricts().GetFreeSpecialistSlots(DH) > 0)
				{
					const FCity* City = World.GetCities().Find(CityHandle);
					if (!City) { break; }
					FString Why;
					FPersonHandle Pick = Type == EDistrictType::HolySite ? FindServant(World, *City, King, LeftThisTurn) : FPersonHandle();   // 只差侍奉的人先（L8c6-5）
					if (Pick.IsSet()) { Why = XWText::Str(TEXT("Rule.Why.Serve")); }
					if (!Pick.IsSet() && bConvertHere) { Pick = FindStaff(World, CityHandle, *City, *Civ, King, Value, true, LeftThisTurn, Why); }
					if (!Pick.IsSet()) { Pick = FindStaff(World, CityHandle, *City, *Civ, King, Value, false, LeftThisTurn, Why); }
					if (!Pick.IsSet()) { break; }
					FXWCommand C;
					C.Verb = ECommandVerb::Specialist;
					C.Issuer = Pick;
					C.City = CityHandle;
					C.Tile = World.GetDistricts().Find(DH)->TileIndex;
					C.Reason = XWText::Fmt(TEXT("Rule.Why.Specialist"), TEXT("District"), FText::FromString(GetDistrictTypeName(Type)), TEXT("Specialist"), FText::FromString(XWSpecialist::GetSpecialistName(Type)), TEXT("Why"), FText::FromString(Why));
					if (!IssueOne(World, Stats, C)) { break; }
				}
			}
		}
	}

	// ---- 晋升（e2） ----

	/** 按标签从首都库挑这次晋升的安抚物（重做落地 3c）：品级正好、首项属性是本途径主属性、种类各不相同（句柄序）；凑不齐返回空 */
	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock);

	/** 这个人晋升只差侍奉（在圣地当专家的回合不够；前面的条件都过了） */
	bool NeedsService(const FXWWorld& World, FPersonHandle H)
	{
		const FCityHandle City = World.GetCities().GetCityOf(H);
		return City.IsSet() && XWSequence::CanPromote(World, H, City, NAME_None, {}) == EBreakthroughResult::NotServed;
	}

	/** 本国有没有人晋升只差安抚物：前面的条件都过了，首都库里与身上凑不齐（晋升补给，L8c6-5） */
	bool WantsAppeasement(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Capital.IsSet() || !Civ) { return false; }
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		Stock.Sort();
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCityHandle City = World.GetCities().GetCityOf(H);
			if (!P || P->IsMonster() || !City.IsSet() || XWSequence::CanPromote(World, H, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			if (PickPromotionItems(World, H, *P, Stock).Num() == 0) { return true; }
		}
		return false;
	}

	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock)
	{
		TArray<FItemHandle> Out;
		TArray<FItemHandle> Stock;   // 先用自己身上带的，再用首都国库的（补完 C3b-0）
		XWItems::GetHeldBy(World, H, Stock);
		Stock.Sort();
		Stock.Append(SharedStock);
		const FName Pathway = World.GetPathwayOf(H);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P.Rank);
		if (Pathway.IsNone() || !Cost) { return Out; }
		TSet<FName> Used;
		for (FItemHandle I : Stock)
		{
			if (Out.Num() >= Cost->Count) { break; }
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def || Def->Category != XWItems::GetAppeasementCategory() || It->Tier != (uint8)Cost->Tier) { continue; }
			if (!XWSequence::FitsPathway(Pathway, It->DefId) || Used.Contains(It->DefId)) { continue; }
			Used.Add(It->DefId);
			Out.Add(I);
		}
		if (Out.Num() != Cost->Count) { Out.Reset(); }
		return Out;
	}

	/**
	 * 王有多想先升他（N10，重做落地 3c，用户定甲，C0-13）：王本人 = 王的心气；别人 = 王对他的（信任 + 尊敬 + 在乎度）÷ 3，
	 * 减去王对他「猜疑、竞争、仇恨度」里最强的一项。只读王自己心里的数（C1-05：候选人对王忠不忠心王看不到）
	 */
	float PromoteWish(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, FPersonHandle H)
	{
		if (!King.IsSet()) { return 0.0f; }
		if (H == King) { return XWSerenity::GetCitizenMorale(World, King, Civ, King, FPersonHandle()); }
		const float Plus = (XWBonds::GetEffective(World, King, TEXT("Trust"), H) + XWBonds::GetEffective(World, King, TEXT("Respect"), H) + XWBonds::GetCare(World, King, H)) / 3.0f;
		const float Minus = FMath::Max3(XWBonds::GetEffective(World, King, TEXT("Suspicion"), H), XWBonds::GetEffective(World, King, TEXT("Rivalry"), H), XWBonds::GetGrudge(World, King, H));
		return Plus - Minus;
	}

	/**
	 * 晋升（e2；重做落地 3c）：本文明的城里市民就地晋升，每个文明每回合最多 1 人。候选 = 有途径、没倒下、首都库里凑得齐安抚物、过 `CanPromote` 的人；
	 * 挑王最想升的（`PromoteWish`），一样再挑理性容量高的（同分按城登记序、市民名单序）
	 */
	void PromoteOne(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		if (!Capital.IsSet()) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		Stock.Sort();
		FPersonHandle Best;
		FCityHandle BestCity;
		TArray<FItemHandle> BestItems;
		float BestWish = 0.0f, BestCapacity = 0.0f;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsIncapacitated()) { continue; }
				const float Wish = PromoteWish(World, CivHandle, King, H) + (XWAIDecisions::GetGoal(World, H) == TEXT("AimRise") ? XWAIRules::GetThreshold(TEXT("GoalRisePromoteWish")) : 0.0f);   // 往上爬的排在前面（L8c6-7）
				if (Best.IsSet() && (Wish < BestWish || (Wish == BestWish && P->ReasonCapacity <= BestCapacity))) { continue; }
				const TArray<FItemHandle> Items = PickPromotionItems(World, H, *P, Stock);
				if (Items.Num() == 0) { continue; }
				if (XWSequence::CanPromote(World, H, CityHandle, NAME_None, Items) != EBreakthroughResult::Ok) { continue; }
				if (P->Rank == ESequenceRank::Priest && XWSequence::PickGodSkillFor(World, H, World.GetPathwayOf(H)).IsNone()) { continue; }   // 主教要有神赐术式可选
				Best = H;
				BestCity = CityHandle;
				BestItems = Items;
				BestWish = Wish;
				BestCapacity = P->ReasonCapacity;
			}
		}
		if (!Best.IsSet()) { return; }
		FXWCommand C;
		C.Verb = ECommandVerb::Promote;
		C.Issuer = Best;
		C.City = BestCity;
		C.Items = BestItems;
		if (const FPerson* BP = World.GetEntities().FindPerson(Best); BP && BP->Rank == ESequenceRank::Priest) { C.Id = XWSequence::PickGodSkillFor(World, Best, World.GetPathwayOf(Best)); }   // 按四维挑（用户定乙，3c-2c）
		const FCity* City = World.GetCities().Find(BestCity);
		C.Reason = XWText::Fmt(TEXT("Rule.Why.Promote"), TEXT("Wish"), XWText::Num(BestWish), TEXT("City"), FText::FromString(City ? City->Name : FString()), TEXT("Items"), XWText::Int(BestItems.Num()));
		IssueOne(World, Stats, C);
	}

	// ---- 装术式（e3） ----

	/**
	 * 构筑术式槽空着的（重做落地 3c：凡人没有槽，信徒 1 · 司祭 2；在城里、在地图上都算）：本文明已解开的构筑术式里，
	 * 按术式表顺序取第一条他还没装、过 `XWSkillSlots::CanEquip` 的（等级 ≤ 上限、主手兵种对得上），装进第一个空槽；每人每回合一条
	 */
	void SlotMortalSkills(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		TArray<FName> Known;
		for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())   // 术式表顺序
		{
			if (XWSkillResearch::Knows(*Civ, Def.Id)) { Known.Add(Def.Id); }
		}
		if (Known.Num() == 0) { return; }
		const TArray<FPersonHandle> People = Civ->People;   // 下令可能改名单：先拷一份（注册表序）
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->Civilization != CivHandle) { continue; }
			int32 Slot = INDEX_NONE;
			for (int32 S = 0; S < FMath::Min(GetSequenceConstructSlots(P->Rank), FPerson::SkillSlotCount); ++S) { if (P->SkillSlots[S].IsNone()) { Slot = S; break; } }
			if (Slot == INDEX_NONE) { continue; }
			for (FName Skill : Known)
			{
				bool bHave = false;
				for (int32 S = 0; S < FPerson::SkillSlotCount; ++S) { bHave |= P->SkillSlots[S] == Skill; }
				if (bHave || XWSkillSlots::CanEquip(World, H, Slot, Skill) != ESkillSlotResult::Ok) { continue; }
				const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
				FXWCommand C;
				C.Verb = ECommandVerb::SlotSkill;
				C.Issuer = H;
				C.Slot = Slot;
				C.Id = Skill;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.SlotSkill"), TEXT("Slot"), XWText::Int(Slot + 1), TEXT("Skill"), FText::FromString(Def ? Def->Name : Skill.ToString()));
				IssueOne(World, Stats, C);
				break;
			}
		}
	}

	// ---- 穿装备（e5） ----

	/** 一件装备实际的四维加值总和（打造时掷出来的那份；不是装备返回 0） */
	float EquipValue(const FXWWorld& World, FItemHandle Item)
	{
		const FItemInstance* It = World.Items.Find(Item);
		if (!It || !XWEquipment::Find(It->DefId)) { return 0.0f; }
		float Sum = 0.0f;
		for (float V : It->EquipmentBonus) { Sum += V; }
		return Sum;
	}

	/**
	 * 首都库里没人穿的装备，按加值总和从高到低（同分按句柄序）一件件发：给本文明的人，序列高的先、同序列神性高的先、再按文明名单序；
	 * 只给比他这个槽身上那件更好（加值总和更高，空槽算 0）、过 `XWEquip::CanEquip`（在本文明城里、品级上限、搭配）的人。换下来的系统放回首都库
	 */
	void EquipFromVault(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		if (!Civ || !Capital.IsSet()) { return; }
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 在集市买（三级交易，L8c6b）：这一格没穿或穿的比集市上买得起的差，个人目标不是敛财
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
			for (EEquipSlot Slot : { EEquipSlot::Weapon, EEquipSlot::Armor })
			{
				float Price = 0.0f;
				const FItemHandle Item = BestBuyable(World, H, Slot, &Price);
				const FItemHandle Worn = P->EquipSlots[(int32)Slot];
				if (!Item.IsSet() || EquipValue(World, Item) <= (Worn.IsSet() ? EquipValue(World, Worn) : 0.0f)) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::MarketBuy;
				C.Issuer = H;
				C.Item = Item;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketBuy"), TEXT("Item"), FText::FromString(XWEquipment::Find(World.Items.Find(Item)->DefId)->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Price)));
				IssueOne(World, Stats, C);
				P = World.GetEntities().FindPerson(H);
				if (!P) { break; }
			}
		}
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 身上带的装备（自己出钱打的，L8c6-6）：比穿着的好就换上
		{
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, H, Held);
			Held.Sort();
			for (FItemHandle Item : Held)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!Def || !P) { continue; }
				const FItemHandle Worn = P->EquipSlots[(int32)Def->Slot];
				if (EquipValue(World, Item) <= (Worn.IsSet() ? EquipValue(World, Worn) : 0.0f) || XWEquip::CanEquip(World, H, Item) != EEquipResult::Ok) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::Equip;
				C.Issuer = H;
				C.Item = Item;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.EquipOwn"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Value"), XWText::Num(EquipValue(World, Item), 1));
				IssueOne(World, Stats, C);
			}
		}
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 身上带着、比穿着的差的装备卖给城（L8c6b）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist) { continue; }
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, H, Held);
			Held.Sort();
			for (FItemHandle Item : Held)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
				P = World.GetEntities().FindPerson(H);
				if (!Def || !P) { continue; }
				const FItemHandle Worn = P->EquipSlots[(int32)Def->Slot];
				if (!Worn.IsSet() || EquipValue(World, Item) > EquipValue(World, Worn) || !XWMarket::CheckSell(World, H, Item).bOk) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::MarketSell;
				C.Issuer = H;
				C.Item = Item;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketSell"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(XWMarket::GetBuyback(World, XWMarket::GetMarketOf(World, H), Item))));
				IssueOne(World, Stats, C);
			}
		}
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		Stock.RemoveAll([&World](FItemHandle H) { const FItemInstance* It = World.Items.Find(H); return !It || !XWEquipment::Find(It->DefId); });
		if (Stock.Num() == 0) { return; }
		Stock.Sort();
		Algo::StableSortBy(Stock, [&World](FItemHandle H) { return -EquipValue(World, H); });

		TArray<FPersonHandle> People = Civ->People;   // 文明名单序，再按序列、神性排
		Algo::StableSortBy(People, [&World](FPersonHandle H)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			return P ? -((double)(int32)P->Rank * 1.0e6 + P->GetHeldDivinity()) : 0.0;
		});
		for (FItemHandle Item : Stock)
		{
			const FEquipmentDef* Def = XWEquipment::Find(World.Items.Find(Item)->DefId);
			const float Value = EquipValue(World, Item);
			for (FPersonHandle H : People)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->Civilization != CivHandle) { continue; }
				const FItemHandle Worn = P->EquipSlots[(int32)Def->Slot];
				const float WornValue = Worn.IsSet() ? EquipValue(World, Worn) : 0.0f;
				if (Value <= WornValue || XWEquip::CanEquip(World, H, Item) != EEquipResult::Ok) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::Equip;
				C.Issuer = H;
				C.Item = Item;
				const FItemInstance* Old = Worn.IsSet() ? World.Items.Find(Worn) : nullptr;
				const FEquipmentDef* OldDef = Old ? XWEquipment::Find(Old->DefId) : nullptr;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.Equip"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Value"), XWText::Num(Value, 1), TEXT("Old"), FText::FromString(
					OldDef ? XWText::Fmt(TEXT("Rule.Why.EquipReplace"), TEXT("Item"), FText::FromString(OldDef->Name), TEXT("Value"), XWText::Num(WornValue, 1)) : XWText::Str(TEXT("Rule.Why.EquipEmptySlot"))));
				if (IssueOne(World, Stats, C)) { break; }
			}
		}
	}

	// ---- 派人那棵树的叶子（AI g3b：原来 RunPeople 开头依次调的 11 个函数，顺序由 Content/XW/Data/AI/Dispatch.json 定） ----

	/** 派人树的上下文：一个文明这回合 */
	// ---- 精英（g6b） ----

	FString TileAt(const FXWWorld& World, int32 Tile)
	{
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		return FString::Printf(TEXT("[%d, %d]"), O.Col, O.Row);
	}

	/** 精英在本城晋升要下的令（安抚物照 `PromoteOne` 的挑法，按标签；重做落地 3c 起不选神赐）；升不了返回 false */
	bool ElitePromotion(const FXWWorld& World, FPersonHandle Elite, const FPerson& P, FCityHandle City, FXWCommand& Out)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(P.Civilization);
		if (!Capital.IsSet()) { return false; }
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		Stock.Sort();
		const TArray<FItemHandle> Items = PickPromotionItems(World, Elite, P, Stock);
		if (Items.Num() == 0) { return false; }
		if (XWSequence::CanPromote(World, Elite, City, NAME_None, Items) != EBreakthroughResult::Ok) { return false; }
		Out.Verb = ECommandVerb::Promote;
		Out.Issuer = Elite;
		Out.City = City;
		Out.Items = Items;
		if (P.Rank == ESequenceRank::Priest)   // 主教：按四维挑神赐术式（3c-2c）
		{
			Out.Id = XWSequence::PickGodSkillFor(World, Elite, World.GetPathwayOf(Elite));
			if (Out.Id.IsNone()) { return false; }
		}
		return true;
	}

	FString GuessText(FName Kind)
	{
		const FFallenLeafKindDef* Def = XWExploration::FindLeafKind(Kind);
		return Def ? Def->DisplayName : XWText::Str(TEXT("Rule.Why.GuessUnknown"));
	}

	/** 本文明正在做这种工作的人数；出征、闯神迹按队数（g6b 补） */
	int32 CivJobCount(const FXWWorld& World, FCivilizationHandle CivHandle, EPersonJobKind Kind)
	{
		const bool bTeams = Kind == EPersonJobKind::Trial || Kind == EPersonJobKind::Expedition;
		TSet<FName> Teams;
		int32 People = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (!P || P->Civilization != CivHandle || J.Value.Kind != Kind) { continue; }
			if (bTeams) { Teams.Add(J.Value.Id); } else { ++People; }
		}
		return bTeams ? Teams.Num() : People;
	}

	/** 这种工作到没到本文明的「同时……」上限（g6b 补，用户 2026-10-06 定甲：精英也受文明级上限约束；方针调过的照算） */
	bool CivJobFull(const FXWWorld& World, const FCivilization& Civ, FCivilizationHandle CivHandle, EPersonJobKind Kind)
	{
		const TCHAR* Key = nullptr;
		switch (Kind)
		{
		case EPersonJobKind::FoundCity:  Key = TEXT("MaxSettlers"); break;
		case EPersonJobKind::Explore:    Key = TEXT("MaxExplorers"); break;
		case EPersonJobKind::Preach:     Key = TEXT("MaxPreachers"); break;
		case EPersonJobKind::Trial:      Key = TEXT("MaxTrialTeams"); break;
		case EPersonJobKind::Expedition: Key = TEXT("MaxExpeditions"); break;
		case EPersonJobKind::Rescue:     Key = TEXT("MaxRescuers"); break;
		default: return false;
		}
		const int32 Count = CivJobCount(World, CivHandle, Kind);
		if (Count < (int32)XWAIRules::GetThreshold(Key, &Civ)) { return false; }
		// 晋升补给（第一版落地 L8c6-5，题 6 甲）：本国有人晋升只差安抚物，探查落叶之地多派几个
		return Kind != EPersonJobKind::Explore || Count >= (int32)(XWAIRules::GetThreshold(Key, &Civ) + XWAIRules::GetThreshold(TEXT("PromoteNeedExtraExplorers"))) || !WantsAppeasement(World, CivHandle);
	}

	/** 这个精英这回合能选的事（`XWRules::ListEliteOptions`）：派人树各叶子找目标的同一套函数，每种最多 K 个；城里人不够留就只剩晋升、留在城里 */
	void ListEliteOptionsImpl(const FXWWorld& World, FPersonHandle Elite, TArray<FEliteOption>& Out)
	{
		const FPerson* P = World.GetEntities().FindPerson(Elite);
		const FCityHandle Home = World.GetCities().GetCityOf(Elite);
		const FCity* City = World.GetCities().Find(Home);
		if (!P || !City || !IsEliteIdle(World, Elite)) { return; }
		const FCivilizationHandle CivHandle = P->Civilization;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ || !World.GetKnowledge(CivHandle)) { return; }
		const int32 K = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("EliteCandidatesPerKind")));
		const int32 Origin = City->CenterTile;
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(Origin, Ring);
		const TSet<int32> Taken = TakenTargets(World, Elite);
		const FPersonHandle King = World.GetKingOf(CivHandle);
		const bool bCanLeave = City->Citizens.Num() - 1 >= (int32)XWAIRules::GetThreshold(TEXT("MinStayInCity"));
		auto AddJob = [&Out](EPersonJobKind Kind, int32 Tile, FCityHandle TargetCity, FName Id, const FString& Text)
		{
			FEliteOption O;
			O.Kind = FEliteOption::EKind::Job;
			O.Job.Kind = Kind;
			O.Job.TargetTile = Tile;
			O.Job.TargetCity = TargetCity;
			O.Job.Id = Id;
			O.Text = Text;
			Out.Add(MoveTemp(O));
		};

		if (bCanLeave)
		{
			// 救人：倒下的本国人，倒得早的先（同 f2）；到了文明的上限不列
			if (!CivJobFull(World, *Civ, CivHandle, EPersonJobKind::Rescue))
			{
				const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("RescueMaxDistance"));
				TArray<FPersonHandle> Downed;
				for (FPersonHandle H : Civ->People)
				{
					const FPerson* D = World.GetEntities().FindPerson(H);
					if (!D || !D->IsOnMap() || !D->IsIncapacitated() || Taken.Contains(D->TileIndex)) { continue; }
					if (World.GetGrid().GetDistance(Origin, D->TileIndex) > Range) { continue; }
					Downed.Add(H);
				}
				Algo::StableSortBy(Downed, [&World](FPersonHandle H) { return World.GetEntities().FindPerson(H)->DownedTurn; });
				for (int32 I = 0; I < Downed.Num() && I < K; ++I)
				{
					const FPerson* D = World.GetEntities().FindPerson(Downed[I]);
					AddJob(EPersonJobKind::Rescue, D->TileIndex, FCityHandle(), NAME_None, XWText::Fmt(TEXT("Rule.Why.EliteRescue"),
						TEXT("Tile"), FText::FromString(TileAt(World, D->TileIndex)), TEXT("Name"), FText::FromString(D->Name), TEXT("Distance"), XWText::Int(World.GetGrid().GetDistance(Origin, D->TileIndex))));
				}
			}
			// 出征：已经有队在打的那一群就加入那一队；没有就带队新开一队（队友照规则配，人数按敌群算）
			{
				const int32 GroupRadius = (int32)XWAIRules::GetThreshold(TEXT("EnemyGroupRange"));
				const bool bTeamsFull = CivJobFull(World, *Civ, CivHandle, EPersonJobKind::Expedition);   // 到上限只能加入已有的队
				TSet<FName> Joined;
				int32 Listed = 0;
				for (const FExpeditionTarget& T : ExpeditionTargets(World, CivHandle))
				{
					if (Listed >= K) { break; }
					const FPerson* M = World.GetEntities().FindPerson(T.Enemy);
					FName TeamId;
					int32 TeamTile = INDEX_NONE;
					for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
					{
						const FPerson* Q = World.GetEntities().FindPerson(J.Key);
						if (J.Value.Kind != EPersonJobKind::Expedition || !Q || Q->Civilization != CivHandle || World.GetGrid().GetDistance(J.Value.TargetTile, T.Tile) > GroupRadius) { continue; }
						TeamId = J.Value.Id;
						TeamTile = J.Value.TargetTile;
						break;
					}
					if (!TeamId.IsNone())
					{
						if (Joined.Contains(TeamId)) { continue; }
						Joined.Add(TeamId);
						AddJob(EPersonJobKind::Expedition, TeamTile, FCityHandle(), TeamId, XWText::Fmt(TEXT("Rule.Why.EliteJoinExpedition"),
							TEXT("What"), FText::FromString(T.What), TEXT("Target"), FText::FromString(M ? M->Name : FString(TEXT("?"))), TEXT("Team"), XWText::Int(ExpeditionTeam(World, TeamId).Num())));
						++Listed;
						continue;
					}
					if (bTeamsFull) { continue; }
					bool bExtra = false;
					const int32 Need = GroupNeed(World, CivHandle, T.Enemy, T.Tile, bExtra);
					if (QuotaRoom(World, Home, *City) < Need) { continue; }
					TArray<FPersonHandle> Squad;
					if (!PickSquad(World, *City, King, Need, bExtra, Elite, Squad)) { continue; }
					AddJob(EPersonJobKind::Expedition, T.Tile, FCityHandle(), FName(*FString::Printf(TEXT("Expedition_%d_%d"), World.GetCurrentTurn(), T.Tile)),
						XWText::Fmt(TEXT("Rule.Why.EliteLeadExpedition"), TEXT("What"), FText::FromString(T.What), TEXT("Target"), FText::FromString(M ? M->Name : FString(TEXT("?"))), TEXT("Tile"), FText::FromString(TileAt(World, T.Tile)), TEXT("Need"), XWText::Int(Need)));
					++Listed;
				}
			}
			// 建城
			if (XWProgress::IsUnlocked(EUnlockType::Other, TEXT("FoundMoreCities"), Civ->Progress, World.GetTrees()) && (!World.IsPlayerControlled(CivHandle) || World.bAutopilot)   // 犹格建城由玩家下令（托管长跑照别国，L8c5b）
				&& !XWRegime::ForbidsNewCity(World, CivHandle) && !CivJobFull(World, *Civ, CivHandle, EPersonJobKind::FoundCity))
			{
				for (const FSiteChoice& S : CitySites(World, CivHandle, Origin, Ring, Taken, Elite, K))
				{
					AddJob(EPersonJobKind::FoundCity, S.Tile, FCityHandle(), NAME_None, XWText::Fmt(TEXT("Rule.Why.EliteFoundCity"), TEXT("Tile"), FText::FromString(TileAt(World, S.Tile)), TEXT("Raw"), XWText::Num(S.Raw, 1), TEXT("Distance"), XWText::Int(S.Distance)));
				}
			}
			// 探查：他去合适的（同 d5 的属性判定）
			if (!CivJobFull(World, *Civ, CivHandle, EPersonJobKind::Explore))
			{
				int32 Listed = 0;
				for (const FExploreChoice& C : ExploreCandidates(World, CivHandle, Origin, Taken, Elite))
				{
					if (Listed >= K) { break; }
					const FName Guess = GuessKind(World, CivHandle, C.Tile);
					const float Score = ExplorerScore(*P, Guess);
					if (Score < 0.0f || !ReachableFrom(World, CivHandle, Ring, C.Tile, Elite)) { continue; }
					AddJob(EPersonJobKind::Explore, C.Tile, FCityHandle(), NAME_None, XWText::Fmt(TEXT("Rule.Why.EliteExplore"),
						TEXT("Tile"), FText::FromString(TileAt(World, C.Tile)), TEXT("Distance"), XWText::Int(C.Distance), TEXT("Guess"), FText::FromString(GuessText(Guess)), TEXT("Score"), XWText::Num(Score, 1)));
					++Listed;
				}
			}
			// 传教：他能传才列
			if (Civ->PrimaryGod.IsSet() && XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Missionary"), Civ->Progress, World.GetTrees()) && CanPreachFor(World, Elite, *P, *Civ) && !CivJobFull(World, *Civ, CivHandle, EPersonJobKind::Preach))
			{
				for (const FPreachChoice& C : PreachTargets(World, CivHandle, Origin, Ring, Elite, FCityHandle(), K))
				{
					const FCity* Target = World.GetCities().Find(C.City);
					AddJob(EPersonJobKind::Preach, C.Spot, C.City, NAME_None, XWText::Fmt(TEXT("Rule.Why.ElitePreach"),
						TEXT("City"), FText::FromString(Target ? Target->Name : FString(TEXT("?"))), TEXT("Distance"), XWText::Int(C.Distance), TEXT("Preach"), XWText::Num(XWMissionary::GetPreach(World, Elite), 1)));
				}
			}
			// 闯神迹：他带队，队友照规则配
			if (!CivJobFull(World, *Civ, CivHandle, EPersonJobKind::Trial))
			{
				TSet<FName> Teams;
				for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
				{
					const FPerson* Q = World.GetEntities().FindPerson(J.Key);
					if (J.Value.Kind == EPersonJobKind::Trial && Q && Q->Civilization == CivHandle) { Teams.Add(J.Value.Id); }
				}
				int32 Listed = 0;
				for (const FSeenLandmark& Inst : SeenLandmarks(World, CivHandle, Origin, (int32)XWAIRules::GetThreshold(TEXT("TrialMaxDistance"))))
				{
					if (Listed >= K) { break; }
					const int32 Tier = TrialTier(World, Inst.Id);
					const int32 Stage = TrialStage(World, CivHandle, Inst.Id);
					const FExploreSite* Site = TrialSite(World, Inst.Id);
					if (Teams.Contains(Inst.Id) || TrialDoneFor(World, CivHandle, Inst.Id) || (Site && Site->Errand != INDEX_NONE)) { continue; }
					if (P->GetHeldDivinity() <= TrialRisk(World, Inst.Id)) { continue; }
					TArray<FPersonHandle> Team;
					TArray<int32> Spots;
					BuildTrialTeam(World, CivHandle, City, King, Inst, FMath::Clamp(QuotaRoom(World, Home, *City), 1, 3), Origin, Ring, Elite, Team, Spots);
					if (Team.Num() == 0) { continue; }
					const float Chance = TrialChance(World, Team, Inst.Id);
					const FLandmarkDef* Def = XWLandmarks::Find(Inst.Id);
					AddJob(EPersonJobKind::Trial, Spots[0], FCityHandle(), Inst.Id, XWText::Fmt(TEXT("Rule.Why.EliteTrial"),
						TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Inst.Id.ToString()), TEXT("Tier"), XWText::Int(Tier), TEXT("Stage"), XWText::Int(Stage + 1), TEXT("Team"), XWText::Int(Team.Num()), TEXT("Chance"), XWText::Num(Chance * 100.0f)));
					++Listed;
				}
			}
		}

		// 晋升：能升才列
		{
			FXWCommand C;
			if (ElitePromotion(World, Elite, *P, Home, C))
			{
				FEliteOption O;
				O.Kind = FEliteOption::EKind::Promote;
				O.Text = XWText::Fmt(TEXT("Rule.Why.ElitePromote"), TEXT("City"), FText::FromString(City->Name), TEXT("Items"), XWText::Int(C.Items.Num()));
				Out.Add(MoveTemp(O));
			}
		}
		// 留在城里
		{
			FEliteOption O;
			O.Kind = FEliteOption::EKind::Stay;
			O.Text = XWText::Str(TEXT("Rule.Why.EliteStay"));
			Out.Add(MoveTemp(O));
		}
	}

	/** 照大模型给精英选的事派他（g6b）：出去做事走 `SendOut`；闯神迹、新开出征时队友照规则配；晋升照规则配；留在城里什么都不做。他派出去 / 升了返回 true */
	bool ApplyElite(FXWWorld& World, FRuleStats& Stats, FPersonHandle Elite, const FEliteOption& Choice, const FString& Reason)
	{
		if (Choice.Kind == FEliteOption::EKind::Stay || !IsEliteIdle(World, Elite)) { return false; }
		const FPerson* P = World.GetEntities().FindPerson(Elite);
		const FCityHandle Home = World.GetCities().GetCityOf(Elite);
		const FCity* City = World.GetCities().Find(Home);
		if (!P || !City) { return false; }
		const FCivilizationHandle CivHandle = P->Civilization;
		const FPersonHandle King = World.GetKingOf(CivHandle);
		const FString Why = XWText::Fmt(Reason.IsEmpty() ? TEXT("Rule.Why.EliteChose") : TEXT("Rule.Why.EliteChoseWhy"), TEXT("Choice"), FText::FromString(Choice.Text), TEXT("Reason"), FText::FromString(Reason));
		if (Choice.Kind == FEliteOption::EKind::Promote)
		{
			FXWCommand C;
			if (!ElitePromotion(World, Elite, *P, Home, C)) { return false; }
			C.Reason = Why;
			if (!IssueOne(World, Stats, C)) { return false; }
			++Stats.EliteSent;
			return true;
		}
		FPersonJob Job = Choice.Job;
		// 派之前再数一次上限：同一回合同一文明的两个精英可能选了同一种（加入已有的出征队不算新队）
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const bool bJoinTeam = Job.Kind == EPersonJobKind::Expedition && ExpeditionTeam(World, Job.Id).Num() > 0;
		if (!Civ || (!bJoinTeam && CivJobFull(World, *Civ, CivHandle, Job.Kind))) { return false; }
		Job.Home = Home;
		Job.SinceTurn = World.GetCurrentTurn();
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(City->CenterTile, Ring);
		bool bSent = false;
		if (Job.Kind == EPersonJobKind::Trial)   // 队友照规则配，落脚格重新分
		{
			const TArray<FSeenLandmark> Found = SeenLandmarks(World, CivHandle, City->CenterTile, (int32)XWAIRules::GetThreshold(TEXT("TrialMaxDistance")), Job.Id);
			if (Found.Num() == 0) { return false; }
			TArray<FPersonHandle> Team;
			TArray<int32> Spots;
			BuildTrialTeam(World, CivHandle, City, King, Found[0], FMath::Clamp(QuotaRoom(World, Home, *City), 1, 3), City->CenterTile, Ring, Elite, Team, Spots);
			if (Team.Num() == 0 || Team[0] != Elite) { return false; }
			TArray<FPersonJob> Jobs;
			for (int32 I = 0; I < Team.Num(); ++I)
			{
				FPersonJob& Member = Jobs.Add_GetRef(Job);
				Member.TargetTile = Spots[I];
			}
			bSent = SendTeam(World, Stats, Team, Jobs, Why);
		}
		else if (Job.Kind == EPersonJobKind::Expedition && ExpeditionTeam(World, Job.Id).Num() == 0)   // 新开一队：人数按敌群现算，队友照规则配
		{
			int32 EnemyTile = INDEX_NONE;
			const FPersonHandle Enemy = FindTargetNear(World, CivHandle, Job.TargetTile, &EnemyTile);
			if (!Enemy.IsSet()) { return false; }
			bool bExtra = false;
			const int32 Need = GroupNeed(World, CivHandle, Enemy, EnemyTile, bExtra);
			TArray<FPersonHandle> Squad;
			if (!PickSquad(World, *City, King, Need, bExtra, Elite, Squad)) { return false; }
			Job.TargetTile = EnemyTile;
			Squad.Remove(Elite);
			Squad.Insert(Elite, 0);   // 他领头
			TArray<FPersonJob> Jobs;
			Jobs.Init(Job, Squad.Num());
			bSent = SendTeam(World, Stats, Squad, Jobs, Why);
			if (bSent) { ++Stats.Expeditions; }
		}
		else
		{
			bSent = SendOut(World, Stats, Elite, Job, Why);
		}
		if (bSent) { ++Stats.EliteSent; }
		return bSent;
	}

	/** 探索点的一队：这座城里空着的成年人（不是王、城主、专家、留着的人，手上没有工作与差事），四维平均高的领头；队友不恨领头的人；人数 = 难度 + 1（不超过上限与这座城能派的） */
	void PickExploreTeam(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, FPersonHandle King, int32 Difficulty, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		TArray<TPair<FPersonHandle, float>> Pool;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City) || IsReserved(World, H)) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || World.PersonJobs.Contains(H) || XWErrands::IsBusy(World, H)) { continue; }
			Pool.Add({ H, ExplorerScore(*P, NAME_None) * JobLean(World, H, EPersonJobKind::Explore) });
		}
		Algo::StableSortBy(Pool, [](const TPair<FPersonHandle, float>& X) { return -X.Value; });
		const int32 Size = FMath::Min3(FMath::Max(1, Difficulty + 1), FMath::Max(1, XWExploration::GetParams().MaxTeam), DispatchRoom(World, CityHandle, City));
		for (const TPair<FPersonHandle, float>& X : Pool)
		{
			if (Out.Num() >= Size) { break; }
			if (Out.Num() > 0 && (XWNetwork::Get(World, FNetNode::Of(X.Key), TEXT("Resentment"), FNetNode::Of(Out[0])) >= 40.0f || XWNetwork::Get(World, FNetNode::Of(X.Key), TEXT("Hatred"), FNetNode::Of(Out[0])) >= 40.0f)) { continue; }   // 不肯跟他去（同敕令的关卡）
			Out.Add(X.Key);
		}
	}

	/**
	 * 探索主动找（第一版落地 L8c6-4，探索卡新设计）：本国发现了、没探完、没人在探的探索点（神迹归闯神迹那片叶子，海渊走不到）里，
	 * 按 估计几率 ×（1 + 这一章的线索 × ExploreClueWeight）÷（1 + 距离 ÷ 10）挑一处，王下「差遣·探索」敕令，队从离它最近的城出（在城里就能派，探索带着出城）；
	 * 一处都没有、在外面的队与手里的图也没有时，从首都派一个人去没见过的地方（自动探索）。挂「秘藏神启」是城主的项目（已有）
	 */
	void ExploreInitiative(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		if (!Civ || !King.IsSet() || !World.GetEntities().FindPerson(King) || (World.IsPlayerControlled(CivHandle) && !World.bAutopilot)) { return; }
		int32 Running = 0;
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			const FErrand* E = S.Errand != INDEX_NONE ? XWErrands::Find(World, S.Errand) : nullptr;
			const FPerson* L = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
			if (L && L->Civilization == CivHandle && S.Kind != EExploreSiteKind::Wonder) { ++Running; }
		}
		const FEdictDef* Edict = XWEdicts::Find(TEXT("Explore"));
		const bool bEdict = Edict && XWEdicts::IsUnlocked(World, CivHandle, *Edict);
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("ExploreSiteMaxDistance"), Civ);
		const float MinChance = XWAIRules::GetThreshold(TEXT("ExploreSiteMinChance"));
		const float ClueWeight = XWAIRules::GetThreshold(TEXT("ExploreClueWeight"));
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);

		bool bAnySite = false;
		const FExploreSite* Best = nullptr;
		TArray<FPersonHandle> BestTeam;
		float BestScore = -1.0f, BestChance = 0.0f;
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			if (S.Kind == EExploreSiteKind::Wonder || S.Kind == EExploreSiteKind::Abyss || S.bDone || S.Errand != INDEX_NONE || !XWExploration::IsKnownBy(S, CivHandle)) { continue; }
			bAnySite = true;
			if (!bEdict || Running >= (int32)XWAIRules::GetThreshold(TEXT("MaxExploreTeams"), Civ)) { continue; }
			const FCity* From = nullptr;
			FCityHandle FromHandle;
			int32 Dist = MAX_int32;
			for (FCityHandle H : Cities)   // 注册表序：同距离取前面的
			{
				const FCity* C = World.GetCities().Find(H);
				const int32 D = C ? World.GetGrid().GetDistance(C->CenterTile, S.Tile) : MAX_int32;
				if (D < Dist) { Dist = D; From = C; FromHandle = H; }
			}
			if (!From || Dist > Range || XWDisasters::IsQuarantined(World, FromHandle)) { continue; }
			TArray<FPersonHandle> Team;
			PickExploreTeam(World, FromHandle, *From, King, S.Difficulty, Team);
			if (Team.Num() == 0) { continue; }
			const float Chance = XWExploration::EstimateChance(World, S.Id, Team);
			if (Chance < MinChance) { continue; }
			const float Score = Chance * (1.0f + ClueWeight * (float)XWExploration::GetProgress(S, CivHandle).Clues) / (1.0f + (float)Dist / 10.0f);
			if (Score > BestScore) { BestScore = Score; Best = &S; BestTeam = MoveTemp(Team); BestChance = Chance; }
		}
		if (Best)
		{
			FXWCommand E;
			E.Verb = ECommandVerb::IssueEdict;
			E.Id = TEXT("Explore");
			E.Issuer = King;
			E.Source = World.IsPlayerControlled(CivHandle) ? ECommandSource::Player : ECommandSource::Rule;
			E.Actor = BestTeam[0];
			for (int32 I = 1; I < BestTeam.Num(); ++I) { E.People.Add(BestTeam[I]); }
			E.Tile = Best->Tile;
			E.Reason = XWText::Fmt(TEXT("Rule.Why.ExploreSite"), TEXT("Site"), FText::FromString(XWExploration::Describe(World, *Best)), TEXT("Team"), XWText::Int(BestTeam.Num()),
				TEXT("Chance"), XWText::Num(BestChance * 100.0f), TEXT("Clues"), XWText::Int(XWExploration::GetProgress(*Best, CivHandle).Clues));
			const FName Kind = GetExploreSiteKindId(Best->Kind);
			FCommandResult Result = XWAIDecisions::IssueAsKing(World, E);
			if (Result.Code == TEXT("Bargain") && E.Source == ECommandSource::Player) { XWAIDecisions::AnswerBargainsAsPlayer(World); Result.bOk = XWErrands::IsBusy(World, E.Actor); }
			++Stats.Issued;
			if (Result.bOk) { ++Stats.Succeeded; }
			XWDiag::Count(TEXT("ExploreInitiative"), FName(*(FString(TEXT("Site.")) + Kind.ToString() + TEXT(".") + (Result.bOk ? FString(TEXT("Ok")) : Result.Code))), CivHandle.Index);
			return;
		}
		if (bAnySite || Running > 0 || HeldMapCount(World, CivHandle) > 0) { return; }
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)   // 已经有人在探路
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Scout && P && P->Civilization == CivHandle) { return; }
		}
		const FCityHandle CapitalHandle = World.GetCities().GetCapitalOf(CivHandle);
		const FCity* Capital = World.GetCities().Find(CapitalHandle);
		const FCivilizationKnowledge* Known = World.GetKnowledge(CivHandle);
		if (!Capital || !Known || DispatchRoom(World, CapitalHandle, *Capital) < 2) { return; }   // 探路不占最后一个外派名额（留给城里的经营：建改良）
		const FPersonHandle Who = PickWorker(World, *Capital, *Civ, King, EPersonJobKind::Scout);
		if (!Who.IsSet()) { return; }
		const int32 Radius = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("AutoScoutMaxDistance")));
		for (int32 Ring = 1; Ring <= Radius; ++Ring)   // 从近到远，挑第一个走得到的边缘
		{
			TArray<int32> Tiles;
			World.GetGrid().GetRing(Capital->CenterTile, Ring, Tiles);
			Tiles.Sort();
			for (int32 Tile : Tiles)
			{
				if (!IsScoutFrontier(World, *Known, Tile)) { continue; }
				FPersonJob Job;
				Job.Kind = EPersonJobKind::Scout;
				Job.Home = CapitalHandle;
				Job.TargetTile = Tile;
				Job.SinceTurn = World.GetCurrentTurn();
				if (SendOut(World, Stats, Who, Job, XWText::Str(TEXT("Rule.Why.ScoutUnknown"))))
				{
					XWDiag::Count(TEXT("ExploreInitiative"), TEXT("Scout"), CivHandle.Index);
					return;
				}
			}
		}
	}

	struct FDispatchTreeContext
	{
		FXWWorld& World;
		FCivilizationHandle Civ;
		FRuleStats& Stats;
		/** 大模型的答案（g6b：精英） */
		const FRuleSkip* Skip = nullptr;
	};

	/** 照大模型给本文明精英选的事派出去、晋升（g6b）；没有答案什么都不做 */
	void ApplyEliteAnswers(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats, const FRuleSkip* Skip)
	{
		if (!Skip) { return; }
		for (const TPair<FString, FModelAnswer>& A : Skip->Answers)
		{
			if (!A.Value.bElite) { continue; }
			const FPerson* P = World.GetEntities().FindPerson(A.Value.Elite);
			if (!P || P->Civilization != Civ) { continue; }
			ApplyElite(World, Stats, A.Value.Elite, A.Value.EliteChoice, A.Value.Reason);
		}
	}

	/** 派人树的叶子：精英（g6b）照大模型的答案派；其余 11 个是原来的函数原样调用；「做成」= 这一步下了至少一条令 */
	struct FDispatchLeaves
	{
		FDispatchLeaves()
		{
			auto Add = [](const TCHAR* Name, void (*Fn)(FXWWorld&, FCivilizationHandle, FRuleStats&), const TCHAR* Note)
			{
				XWAITree::RegisterLeaf(EAITreeKind::Dispatch, Name, EAITreeNodeType::Action, [Fn](void* C)
				{
					FDispatchTreeContext& X = *static_cast<FDispatchTreeContext*>(C);
					const int32 Before = X.Stats.Issued;
					Fn(X.World, X.Civ, X.Stats);
					return X.Stats.Issued > Before;
				}, Note);
			};
			XWAITree::RegisterLeaf(EAITreeKind::Dispatch, TEXT("Elites"), EAITreeNodeType::Action, [](void* C)
			{
				FDispatchTreeContext& X = *static_cast<FDispatchTreeContext*>(C);
				const int32 Before = X.Stats.Issued;
				ApplyEliteAnswers(X.World, X.Civ, X.Stats, X.Skip);
				return X.Stats.Issued > Before;
			}, TEXT("AITree.Dispatch.Elites"));
			Add(TEXT("Rescue"), &DispatchRescuers, TEXT("AITree.Dispatch.Rescue"));
			Add(TEXT("Expedition"), &DispatchExpedition, TEXT("AITree.Dispatch.Expedition"));
			Add(TEXT("FoundCity"), &DispatchSettler, TEXT("AITree.Dispatch.FoundCity"));
			Add(TEXT("Improve"), &DispatchJobs, TEXT("AITree.Dispatch.Improve"));
			Add(TEXT("Explore"), &DispatchExplorers, TEXT("AITree.Dispatch.Explore"));
			Add(TEXT("Preach"), &DispatchPreachers, TEXT("AITree.Dispatch.Preach"));
			Add(TEXT("Trial"), &DispatchTrialTeam, TEXT("AITree.Dispatch.Trial"));
			Add(TEXT("ExploreSites"), &ExploreInitiative, TEXT("AITree.Dispatch.ExploreSites"));
			Add(TEXT("Specialist"), &StaffSpecialists, TEXT("AITree.Dispatch.Specialist"));
			Add(TEXT("Promote"), &PromoteOne, TEXT("AITree.Dispatch.Promote"));
			Add(TEXT("SlotSkills"), &SlotMortalSkills, TEXT("AITree.Dispatch.SlotSkills"));
			Add(TEXT("Equip"), &EquipFromVault, TEXT("AITree.Dispatch.Equip"));
		}
	};
	FDispatchLeaves GDispatchLeaves;

	/**
	 * 驻守（重做落地 1e-2c-2 / 1e-2c-3，用户定甲）：本国的城里有心向别国的人、驻军强度不到 `GarrisonStrengthPerLeaning` × 人数时，
	 * 走 3 步回得到城的本国人（空间骨架范围 `Walk3`，第 4 步 4b 起，原来按格距 3）按驻军系数从高到低补：城边一格的当场进城，远一点的派「驻守」工作往城走
	 * （原来的工作作废；救人的不动）；已经在往这座城走的驻守者先算进去
	 */
	void StaffGarrisons(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const float Ratio = XWAIRules::GetThreshold(TEXT("GarrisonStrengthPerLeaning"));
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			const FCityGarrison G = XWLoyalty::GetGarrison(CityHandle, World);
			float Need = Ratio * (float)G.Leaning - G.Strength;
			if (G.Leaning == 0 || Need <= 0.0f) { continue; }
			for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)   // 已经在路上的
			{
				const FPerson* P = J.Value.Kind == EPersonJobKind::Garrison && J.Value.TargetCity == CityHandle ? World.GetEntities().FindPerson(J.Key) : nullptr;
				if (P) { Need -= GetSequenceGarrisonWeight(P->Rank); }
			}
			if (Need <= 0.0f) { continue; }
			const FRangeDef* Gather = XWSpatial::FindRange(TEXT("Walk3"));
			if (!Gather) { continue; }
			TArray<TPair<float, FPersonHandle>> Near;
			const TArray<FPersonHandle> People = World.GetEntities().FindCivilization(CivHandle) ? World.GetEntities().FindCivilization(CivHandle)->People : TArray<FPersonHandle>();
			for (FPersonHandle H : People)   // 注册表序
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsOnMap() || !P->IsStanding() || P->IsMonster() || P->bProtagonist) { continue; }
				const int32 Steps = XWSpatial::GetDistance(World, P->TileIndex, City->CenterTile, Gather->Distance, Gather->Radius);
				if (Steps == INDEX_NONE || Steps > Gather->Radius) { continue; }
				if (IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE) { continue; }
				if (const FPersonJob* Job = World.PersonJobs.Find(H); Job && (Job->Kind == EPersonJobKind::Rescue || Job->Kind == EPersonJobKind::Garrison)) { continue; }
				Near.Add({ GetSequenceGarrisonWeight(P->Rank), H });
			}
			Near.Sort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key != B.Key ? A.Key > B.Key : A.Value.Index < B.Value.Index; });
			if (Near.IsEmpty()) { UE_LOG(LogTemp, Log, TEXT("[XW] Garrison: %s needs %.1f more garrison strength (%d leaning), nobody next to it"), *City->Name, Need, G.Leaning); }
			for (const TPair<float, FPersonHandle>& N : Near)
			{
				if (Need <= 0.0f) { break; }
				const FPerson* P = World.GetEntities().FindPerson(N.Value);
				if (World.GetGrid().GetDistance(P->TileIndex, City->CenterTile) > 1)   // 远一点的：派「驻守」工作往城走
				{
					FPersonJob Job;
					Job.Kind = EPersonJobKind::Garrison;
					Job.Home = CityHandle;
					Job.TargetCity = CityHandle;
					Job.TargetTile = City->CenterTile;
					Job.SinceTurn = World.GetCurrentTurn();
					World.PersonJobs.Add(N.Value, Job);
					Need -= N.Key;
					UE_LOG(LogTemp, Log, TEXT("[XW] Garrison: %s heads for %s (%d leaning)"), *P->Name, *City->Name, G.Leaning);
					continue;
				}
				FXWCommand C;
				C.Verb = ECommandVerb::EnterCity;
				C.Issuer = N.Value;
				C.Reason = XWText::Str(TEXT("Rule.Why.Garrison"));
				if (IssueOne(World, Stats, C))
				{
					World.PersonJobs.Remove(N.Value);
					Need -= N.Key;
					UE_LOG(LogTemp, Log, TEXT("[XW] Garrison: %s enters %s (%d leaning)"), *World.GetEntities().FindPerson(N.Value)->Name, *City->Name, G.Leaning);
				}
			}
		}
	}

	void RunPeople(FXWWorld& World, FCivilizationHandle CivHandle, const FRuleSkip& Skip)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		FRuleStats& Stats = World.RuleStats.FindOrAdd(CivHandle);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }

		// 工作失效：人不在、换了文明、回了城
		for (auto It = World.PersonJobs.CreateIterator(); It; ++It)
		{
			const FPerson* P = World.GetEntities().FindPerson(It.Key());
			if (!P || !P->IsOnMap()) { It.RemoveCurrent(); }
		}

		// 先派工作（出城的人这回合接着按工作行动），再管城里的人：跑派人那棵树（g3b，Content/XW/Data/AI/Dispatch.json）
		// 玩家操控的犹格文明（A-2）：只派精英（照大模型的答案），其余的人等玩家下令
		const bool bPlayer = World.IsPlayerControlled(CivHandle) && !World.bAutopilot;   // 托管长跑（L8c5b，用户定 4 甲）：犹格文明的人照别国派、照别国做
		TSet<FPersonHandle> PlayerElites;
		if (bPlayer)
		{
			ApplyEliteAnswers(World, CivHandle, Stats, &Skip);
			GetElitesOfCivilization(World, CivHandle, PlayerElites);
		}
		else
		{
			World.RuleReserved = Skip.Reserved;   // 精英选了留在城里（g6b）：派人的叶子跳过他们
			FDispatchTreeContext Dispatch{ World, CivHandle, Stats, &Skip };
			XWAITree::Run(EAITreeKind::Dispatch, &Dispatch);
			World.RuleReserved.Reset();
			if (World.bAutopilot) { World.PersonJobs.Remove(World.GetProtagonist()); }   // 托管长跑：主角坐镇首都，不派他出去
			StaffGarrisons(World, CivHandle, Stats);   // 驻守（1e-2c-2）：城边的本国人进城补足驻军
		}

		const TArray<FPersonHandle> People = Civ->People;   // 下令可能改名单：先拷一份（注册表序）
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			// 只管本文明站在地图上的、没在交战的普通人；商人走商路、失控者 / 怪物 / 倒下的人另有规则（交战归第 f 步）
			if (!P || !P->IsOnMap() || !P->IsStanding() || P->IsMonster() || P->Civilization != CivHandle) { continue; }
			if (IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE) { continue; }
			if (Skip.People.Contains(H)) { continue; }   // 大模型管了的人（g2）
			if (World.bAutopilot && P->bProtagonist) { continue; }   // 托管长跑：主角的个人行动不替他做（他的令由 XWAutopilot 下）
			if (bPlayer && !PlayerElites.Contains(H))   // 玩家操控的普通人（A-2）：托管了的照工作做（A-7d），其余等玩家
			{
				if (World.PersonJobs.Contains(H))
				{
					TArray<FXWCommand> Orders;
					RunDelegated(World, H, *P, Stats, Orders);
					for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
				}
				continue;
			}
			TArray<FXWCommand> Orders;
			DecidePerson(World, H, *P, Stats, Orders);
			for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
		}
	}
}

void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines)
{
	if (!World.AIParams.bRuleAI)
	{
		OutLines.Add(TEXT("Rule AI: off"));
		return;
	}
	OutLines.Add(FString::Printf(TEXT("Rule AI: %d turns, observation %.1f ms per turn on average"),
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
				if (Stats->ByVerb[V] > 0) { Verbs += FString::Printf(TEXT(" %s %d"), GetCommandVerbId((ECommandVerb)V), Stats->ByVerb[V]); }
			}
		}
		OutLines.Add(FString::Printf(TEXT("Rule AI %s: orders %d, succeeded %d%s%s | sent out %d, returned %d, retreated %d"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Issued : 0, Stats ? Stats->Succeeded : 0, Verbs.IsEmpty() ? TEXT("") : TEXT(" |"), *Verbs,
			Stats ? Stats->Dispatched : 0, Stats ? Stats->Returned : 0, Stats ? Stats->Retreated : 0));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s explore: %d resolved, %d items found | %d unexplored maps in hand (incl. hidden oracles in progress)"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Explored : 0, Stats ? Stats->ExploreGot : 0, HeldMapCount(World, Civ)));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s preach: %d checks, %d converted | trials: %d stages tried, %d passed, %d cleared"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Preached : 0, Stats ? Stats->Converted : 0,
			Stats ? Stats->TrialTries : 0, Stats ? Stats->TrialPassed : 0, Stats ? Stats->TrialCleared : 0));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s battle: acted %d, passed %d, retreated %d | outworkers held with enough allies %d"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->BattleAttacks : 0, Stats ? Stats->BattlePasses : 0, Stats ? Stats->BattleRetreats : 0, Stats ? Stats->StoodGround : 0));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s expedition: %d teams sent, target gone %d, recalled %d | cities captured %d"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Expeditions : 0, Stats ? Stats->ExpeditionDone : 0, Stats ? Stats->ExpeditionAborts : 0, Stats ? Stats->Captures : 0));
		if (Stats && Stats->ModelAsked > 0)   // 真问过大模型才打这一行（平常长跑的汇总不变）
		{
			OutLines.Add(FString::Printf(TEXT("Rule AI %s model: %d requests (%d failed), %d decision points, %d answered (%d missed), %d orders, %d succeeded, %.1f s average"),
				C ? *C->Name : TEXT("?"), Stats->ModelAsked, Stats->ModelFailed, Stats->ModelQuestions, Stats->ModelAnswered, Stats->ModelQuestions - Stats->ModelAnswered,
				Stats->ModelIssued, Stats->ModelSucceeded, Stats->ModelSeconds / Stats->ModelAsked));
		}
		if (Stats && Stats->EliteSent > 0)   // 精英照大模型的选择出去 / 晋升（g6b；平常长跑的汇总不变）
		{
			OutLines.Add(FString::Printf(TEXT("Rule AI %s elites sent out / promoted by model choice %d"), C ? *C->Name : TEXT("?"), Stats->EliteSent));
		}
		if (Stats && Stats->TacticOrders > 0)   // 有战术意图才有（g6a；平常长跑的汇总不变）
		{
			OutLines.Add(FString::Printf(TEXT("Rule AI %s battle orders from tactics %d"), C ? *C->Name : TEXT("?"), Stats->TacticOrders));
		}
		TArray<FName> Directions;
		XWPolicies::GetDirections(World, Civ, Directions);
		if (C && Directions.Num() > 0)   // 定了方针才打（g5d；规则兜底不定方针，平常长跑的汇总不变）
		{
			TArray<FString> Names;
			for (FName Id : Directions)
			{
				const XWAIRules::FDirectionDef* Def = XWAIRules::FindDirection(Id);
				Names.Add(Def ? Def->Name : Id.ToString());
			}
			OutLines.Add(FString::Printf(TEXT("Rule AI %s directions: %s (set on turn %d)"), *C->Name, *FString::Join(Names, TEXT(", ")), C->DirectionTurn));
		}
		if (Stats && Stats->JobEnds.Num() > 0)
		{
			TArray<FString> Keys;
			Stats->JobEnds.GetKeys(Keys);
			Keys.Sort();   // 哈希表：排个序，确定
			FString Ends;
			for (const FString& K : Keys) { Ends += FString::Printf(TEXT(" %s %d"), *K, Stats->JobEnds[K]); }
			OutLines.Add(FString::Printf(TEXT("Rule AI %s jobs ended: %s"), C ? *C->Name : TEXT("?"), *Ends));
		}
	}
}

void GetElites(const FXWWorld& World, FCityHandle CityHandle, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	const FPersonHandle King = World.GetKingOf(City->Civilization);
	TArray<FPersonHandle> Pool = City->Citizens;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs) { if (J.Value.Home == CityHandle) { Pool.AddUnique(J.Key); } }
	Pool.RemoveAll([&World, City, King](FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return !P || H == XWGovernor::GetGovernor(World, *City) || H == King || !P->IsStanding() || P->IsMonster() || P->Civilization != City->Civilization || !XWLifeStage::IsAdult(*P);   // 未成年不算精英（2c）
	});
	Pool.Sort();
	Algo::StableSortBy(Pool, [&World](FPersonHandle H) { return -World.GetEntities().FindPerson(H)->GetDivinityCeiling(); });
	const int32 N = FMath::Max(0, (int32)XWAIRules::GetThreshold(TEXT("ElitesPerCity")));
	for (int32 I = 0; I < N && I < Pool.Num(); ++I) { Out.Add(Pool[I]); }
}

void GetElitesOfCivilization(const FXWWorld& World, FCivilizationHandle Civ, TSet<FPersonHandle>& Out)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle City : Cities)
	{
		TArray<FPersonHandle> CityElites;
		GetElites(World, City, CityElites);
		Out.Append(CityElites);
	}
}

/** 托管下令那一刻：挑好目标填进 Job；挑不到返回 false 并写原因（检查、执行共用，玩家介入 A-7d） */
static bool PickDelegateTarget(const FXWWorld& World, FPersonHandle Person, EPersonJobKind Kind, FPersonJob& Job, FString& OutWhy, FItemHandle Map)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->IsOnMap()) { OutWhy = XWText::Str(TEXT("Rule.Delegate.NotOnMap")); return false; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(P->Civilization);
	if (!Civ || !Knowledge) { OutWhy = XWText::Str(TEXT("Rule.Delegate.NoCiv")); return false; }
	if (DelegateThreatNear(World, Person, *P)) { OutWhy = XWText::Str(TEXT("Rule.Delegate.ThreatNearby")); return false; }   // 托管了也会当场停下，不如直接说
	Job = FPersonJob();
	Job.Kind = Kind;
	Job.SinceTurn = World.GetCurrentTurn();   // 不记出发城：玩家托管的人不算进城的外派、精英名单
	switch (Kind)
	{
	case EPersonJobKind::Scout:
		if (ScoutCandidates(World, *P, INDEX_NONE).Num() > 0) { return true; }
		OutWhy = XWText::Fmt(TEXT("Rule.Delegate.NothingToScout"), TEXT("Distance"), XWText::Int(FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("AutoScoutMaxDistance")))));
		return false;
	case EPersonJobKind::Explore:
	{
		if (Map.IsSet())   // 指定了哪一卷（玩家介入 E-7c，库页「交给…」）
		{
			const FLeafSite* Site = XWExploration::FindLeafOfMap(World, Map);
			if (!Site || !IsMapOf(World, Map, P->Civilization)) { OutWhy = XWText::Str(TEXT("Rule.Delegate.NotOurMap")); return false; }
			if (TakenTargets(World, Person).Contains(Site->Tile)) { OutWhy = XWText::Str(TEXT("Rule.Delegate.SiteDelegated")); return false; }
			if (Site->Explorer.IsSet() && Site->Explorer != Person && World.GetEntities().FindPerson(Site->Explorer)) { OutWhy = XWText::Str(TEXT("Rule.Delegate.SiteTaken")); return false; }
			Job.TargetTile = Site->Tile;
			return true;
		}
		const FExploreChoice C = FindExploreSite(World, P->Civilization, P->TileIndex, { P->TileIndex }, TakenTargets(World, Person), Person);
		if (C.Tile == INDEX_NONE) { OutWhy = XWText::Str(TEXT("Rule.Delegate.NoSite")); return false; }
		Job.TargetTile = C.Tile;
		return true;
	}
	case EPersonJobKind::Preach:
	{
		if (!XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Missionary"), Civ->Progress, World.GetTrees())) { OutWhy = XWText::Str(TEXT("Rule.Delegate.NoMissionary")); return false; }
		if (!Civ->PrimaryGod.IsSet() || P->MainGod != Civ->PrimaryGod) { OutWhy = XWText::Str(TEXT("Rule.Delegate.WrongFaith")); return false; }
		if (!CanPreachFor(World, Person, *P, *Civ)) { OutWhy = XWText::Str(TEXT("Rule.Delegate.PreachTooLow")); return false; }
		const FPreachChoice C = FindPreachTarget(World, P->Civilization, P->TileIndex, { P->TileIndex }, Person, FCityHandle());
		if (!C.City.IsSet()) { OutWhy = XWText::Str(TEXT("Rule.Delegate.NoPreachCity")); return false; }
		Job.TargetCity = C.City;
		Job.TargetTile = C.Spot;
		return true;
	}
	case EPersonJobKind::Trial:
	{
		bool bTaken = false, bWeak = false;
		for (const FSeenLandmark& Inst : SeenLandmarks(World, P->Civilization, P->TileIndex, (int32)XWAIRules::GetThreshold(TEXT("TrialMaxDistance"))))   // 螺旋序：从近到远
		{
			const FExploreSite* Site = TrialSite(World, Inst.Id);
			if (TrialDoneFor(World, P->Civilization, Inst.Id) || (Site && Site->Errand != INDEX_NONE)) { continue; }   // 没探完、没人在探的才去
			if (TrialTeam(World, P->Civilization, Inst.Id).Num() > 0) { bTaken = true; continue; }   // 同一个神迹只托管一个人去闯（用户 2026-10-09 定乙）
			if (P->GetHeldDivinity() <= TrialRisk(World, Inst.Id)) { bWeak = true; continue; }
			for (int32 T : TrialSpots(World, P->Civilization, Inst, P->TileIndex, TSet<int32>(), FPersonHandle()))
			{
				if (XWDiplomacy::MayEnterTerritory(World, Person, T) && ReachableFrom(World, P->Civilization, { P->TileIndex }, T, Person))
				{
					Job.TargetTile = T;
					Job.Id = Inst.Id;
					return true;
				}
			}
		}
		OutWhy = XWText::Str(bTaken ? TEXT("Rule.Delegate.TrialTaken") : bWeak ? TEXT("Rule.Delegate.TrialWeak") : TEXT("Rule.Delegate.NoTrial"));
		return false;
	}
	case EPersonJobKind::Rescue:
	{
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("RescueMaxDistance"));
		const FMovementCostParams Walk = CivWalkParams(World, *Civ);
		const TSet<int32> Taken = TakenTargets(World, Person);
		TArray<FPersonHandle> Downed;
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* D = World.GetEntities().FindPerson(H);
			if (D && D->IsOnMap() && D->IsIncapacitated() && !Taken.Contains(D->TileIndex)) { Downed.Add(H); }
		}
		Algo::StableSortBy(Downed, [&World](FPersonHandle H) { return World.GetEntities().FindPerson(H)->DownedTurn; });   // 倒下得早的先
		for (FPersonHandle H : Downed)
		{
			const int32 Tile = World.GetEntities().FindPerson(H)->TileIndex;
			const int32 Dist = World.GetGrid().GetDistance(P->TileIndex, Tile);
			if (Dist > Range || (Dist > 0 && !PathExists(World, *Knowledge, Walk, P->TileIndex, Tile, Person))) { continue; }
			Job.TargetTile = Tile;
			return true;
		}
		OutWhy = XWText::Str(TEXT("Rule.Delegate.NoDowned"));
		return false;
	}
	default:
		OutWhy = XWText::Str(TEXT("Rule.Delegate.CannotDelegate"));
		return false;
	}
}

FString CheckDelegate(const FXWWorld& World, FPersonHandle Person, EPersonJobKind Kind, FItemHandle Map)
{
	FPersonJob Job;
	FString Why;
	return PickDelegateTarget(World, Person, Kind, Job, Why, Map) ? FString() : Why;
}

void Delegate(FXWWorld& World, FPersonHandle Person, EPersonJobKind Kind, FItemHandle Map)
{
	FPersonJob Job;
	FString Why;
	if (PickDelegateTarget(World, Person, Kind, Job, Why, Map)) { World.PersonJobs.Add(Person, Job); }
}

void RunDelegatedNow(FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !World.PersonJobs.Contains(Person)) { return; }
	FRuleStats Stats;
	TArray<FXWCommand> Orders;
	RunDelegated(World, Person, *P, Stats, Orders);
	for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
}

bool IsEliteIdle(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->IsStanding() || World.PersonJobs.Contains(Person)) { return false; }
	return World.GetCities().GetCityOf(Person).IsSet();
}

void ListEliteOptions(const FXWWorld& World, FPersonHandle Elite, TArray<FEliteOption>& Out)
{
	Out.Reset();
	ListEliteOptionsImpl(World, Elite, Out);
}

void TickJobErrands(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	TArray<int32> Ids;
	for (const FErrand& E : World.Errands.List)
	{
		const FErrandKindDef* Kind = XWErrands::FindKind(E.Kind);
		if (E.Status == EErrandStatus::Active && Kind && Kind->bWalks && (E.Kind == TEXT("Preach") || E.Kind == TEXT("Expedition"))) { Ids.Add(E.Id); }   // 神谕的小队（L5b）也算要走路的，但没有外派工作：人照常按自己的树走
	}
	for (int32 Id : Ids)
	{
		const FErrand* E = XWErrands::Find(World, Id);
		if (!E) { continue; }
		const EPersonJobKind JobKind = E->Kind == TEXT("Preach") ? EPersonJobKind::Preach : EPersonJobKind::Expedition;
		const FPersonJob* Job = World.PersonJobs.Find(E->Leader);
		const FPerson* P = World.GetEntities().FindPerson(E->Leader);
		if (!P) { XWErrands::Finish(World, Id, false); continue; }
		if (!Job || Job->Kind != JobKind)
		{
			if (E->StartTurn == Turn && JobKind == EPersonJobKind::Preach && P->IsOnMap())   // 敕令派的传教：这回合刚开，给他排上传教的工作
			{
				const FCityHandle TargetCity = E->Target.AsCity();
				const FCity* City = World.GetCities().Find(TargetCity);
				TArray<int32> Ring;
				if (City) { World.GetGrid().GetRing(City->CenterTile, 1, Ring); }
				int32 Spot = INDEX_NONE;
				for (int32 T : Ring) { if (World.CanStandAt(E->Leader, T) || T == P->TileIndex) { Spot = T; break; } }
				if (City && Spot != INDEX_NONE)
				{
					FPersonJob NewJob;
					NewJob.Kind = EPersonJobKind::Preach;
					NewJob.Home = P->FromCity;
					NewJob.TargetCity = TargetCity;
					NewJob.TargetTile = Spot;
					NewJob.SinceTurn = Turn;
					World.PersonJobs.Add(E->Leader, NewJob);
					continue;
				}
			}
			// 工作放下了：传教判定过、转过来人算办成；出征收队时人还站着算办成
			bool bDone = false;
			if (JobKind == EPersonJobKind::Preach)
			{
				for (const FWorldEvent& Ev : World.RecentEvents)
				{
					if (Ev.Kind == EWorldEventKind::PreachDone && Ev.Person == E->Leader && Ev.Turn >= E->StartTurn && Ev.Count > 0) { bDone = true; break; }
				}
			}
			else { bDone = P->IsStanding() && !P->IsIncapacitated(); }
			XWErrands::Finish(World, Id, bDone);
			continue;
		}
		if (JobKind == EPersonJobKind::Preach)   // 还在传：这回合判定转过来人了就算办成（之后照工作接着传）
		{
			for (const FWorldEvent& Ev : World.RecentEvents)
			{
				if (Ev.Kind == EWorldEventKind::PreachDone && Ev.Person == E->Leader && Ev.Turn == Turn && Ev.Count > 0) { XWErrands::Finish(World, Id, true); break; }
			}
		}
	}
}

void TickDelegatedRescripts(FXWWorld& World)
{
	TArray<int32> Ids;
	for (const FMemorial& M : World.Memorials.List)
	{
		if (M.Status == EMemorialStatus::Pending && XWMemorials::GetDelegateFor(World, M).IsSet()) { Ids.Add(M.Id); }
	}
	for (int32 Id : Ids)
	{
		const FMemorial* M = XWMemorials::Find(World, Id);
		if (!M) { continue; }
		const FPersonHandle Delegate = XWMemorials::GetDelegateFor(World, *M);
		FXWCommand P;
		const bool bHas = XWMemorials::GetProposal(World, Id, EMemorialVerdict::Approve, P);
		const bool bWorks = bHas && XWCommand::Check(World, P).bOk;
		const EMemorialVerdict V = XWMemorials::DecideDelegated(World, *M, Delegate, bWorks);
		if ((V == EMemorialVerdict::Approve || V == EMemorialVerdict::Reject) && XWMemorials::GetProposal(World, Id, V, P)) { XWCommand::Issue(World, P); }   // 以王的名义下（不花王的精力）
		XWMemorials::Rescript(World, Id, V, Delegate, bWorks);
	}
}

namespace
{
	/** 传教、出征的差事到期或失败：放下外派工作回城（L3b-6） */
	void OnJobErrandEnded(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandEnded || Event.Amount >= 0.0f) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		const FErrandKindDef* Kind = E ? XWErrands::FindKind(E->Kind) : nullptr;
		if (!Kind || !Kind->bWalks || (E->Kind != TEXT("Preach") && E->Kind != TEXT("Expedition"))) { return; }
		const EPersonJobKind JobKind = E->Kind == TEXT("Preach") ? EPersonJobKind::Preach : EPersonJobKind::Expedition;
		const FPersonJob* Job = World.PersonJobs.Find(E->Leader);
		if (Job && Job->Kind == JobKind) { World.PersonJobs.Remove(E->Leader); }
	}

	FXWEventListenerRegistrar GJobErrandListen(&OnJobErrandEnded, nullptr);
}

FCommandResult AnswerDealNow(FXWWorld& World, FCivilizationHandle Answerer, FCivilizationHandle Proposer, FDealValuation& OutValuation)
{
	OutValuation = FDealValuation();
	FDealOffer OfferData;   // 提议是文书（L7a-1）
	const FDealOffer* Offer = XWDiplomacy::FindDealOffer(World, Proposer, Answerer, OfferData) ? &OfferData : nullptr;
	if (!Offer)
	{
		FCommandResult R;
		R.Code = TEXT("NoOffer");
		R.Text = GetDealResultName(EDealResult::NoOffer);
		return R;
	}
	OutValuation = XWDiplomacy::EvaluateDeal(World, Answerer, Proposer, Offer->Gives, Offer->Wants, Offer->bDemand);
	FXWCommand C;
	C.Verb = ECommandVerb::AnswerDeal;
	C.Issuer = World.GetKingOf(Answerer);
	C.Source = ECommandSource::Rule;
	C.TargetCiv = Proposer;
	C.bFlag = OutValuation.bAccept;
	if (C.bFlag && !XWCommand::Check(World, C).bOk) { C.bFlag = false; }   // 同意过不了检查（东西不在了等）就拒绝
	return XWCommand::Issue(World, C);
}

} // namespace XWRules

const TCHAR* GetPersonJobKindName(EPersonJobKind Kind)
{
	switch (Kind)
	{
	case EPersonJobKind::Improve:   return XWText::Ptr(TEXT("Enum.EPersonJobKind.Improve"));
	case EPersonJobKind::FoundCity: return XWText::Ptr(TEXT("Enum.EPersonJobKind.FoundCity"));
	case EPersonJobKind::Explore:   return XWText::Ptr(TEXT("Enum.EPersonJobKind.Explore"));
	case EPersonJobKind::Preach:    return XWText::Ptr(TEXT("Enum.EPersonJobKind.Preach"));
	case EPersonJobKind::Trial:     return XWText::Ptr(TEXT("Enum.EPersonJobKind.Trial"));
	case EPersonJobKind::Rescue:    return XWText::Ptr(TEXT("Enum.EPersonJobKind.Rescue"));
	case EPersonJobKind::Expedition: return XWText::Ptr(TEXT("Enum.EPersonJobKind.Expedition"));
	case EPersonJobKind::Scout:     return XWText::Ptr(TEXT("Enum.EPersonJobKind.Scout"));
	case EPersonJobKind::Garrison:  return XWText::Ptr(TEXT("Enum.EPersonJobKind.Garrison"));
	default:                        return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetPersonJobKindName */
const TCHAR* GetPersonJobKindId(EPersonJobKind Value)
{
	switch (Value)
	{
	case EPersonJobKind::Improve: return TEXT("Improve");
	case EPersonJobKind::FoundCity: return TEXT("FoundCity");
	case EPersonJobKind::Explore: return TEXT("Explore");
	case EPersonJobKind::Preach: return TEXT("Preach");
	case EPersonJobKind::Trial: return TEXT("Trial");
	case EPersonJobKind::Rescue: return TEXT("Rescue");
	case EPersonJobKind::Expedition: return TEXT("Expedition");
	case EPersonJobKind::Scout: return TEXT("Scout");
	case EPersonJobKind::Garrison: return TEXT("Garrison");
	default: return TEXT("?");
	}
}
