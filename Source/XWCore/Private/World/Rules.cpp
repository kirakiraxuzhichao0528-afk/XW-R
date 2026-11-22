// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rules.h"
#include "World/Relocation.h"
#include "World/HomeTerrain.h"
#include "World/AIDecisions.h"
#include "World/Edicts.h"
#include "World/ErrandPlans.h"
#include "World/Disasters.h"
#include "World/Assassination.h"
#include "World/Market.h"
#include "World/Modifiers.h"
#include "World/Commerce.h"
#include "World/Aptitude.h"
#include "World/Interests.h"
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
#include "Entity/BuildingTypes.h"
#include "World/BuildingModifiers.h"
#include "World/BuildingTiles.h"
#include "Entity/DistrictRegistry.h"
#include "World/CityYields.h"
#include "Algo/BinarySearch.h"
#include "Algo/StableSort.h"
#include "Vision/CivilizationKnowledge.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "Movement/MapOccupancy.h"
#include "World/AIRules.h"
#include "World/Network.h"
#include "World/Bonds.h"
#include "World/Loyalty.h"
#include "Entity/SequenceTable.h"
#include "World/BehaviorTree.h"
#include "World/BattleZones.h"
#include "World/CivilizationBirth.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Errands.h"
#include "World/Institutions.h"
#include "World/Memorials.h"
#include "World/MoveOrders.h"
#include "World/Combat.h"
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
#include "World/Monsters.h"
#include "World/Equipping.h"
#include "World/ResourceTypes.h"
#include "World/AppeasementKinds.h"
#include "World/EquipmentTypes.h"
#include "World/AppeasementTypes.h"
#include "World/Crafting.h"
#include "World/SequencePromotion.h"
#include "World/AppeasementRoll.h"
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
#include "World/CityDefense.h"
#include "World/WorldMovement.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

namespace XWRules
{

namespace
{
	/** 城主空缺或出城时代管这座城的人（两个入口梳理 T5，第 176 问乙）：教区署主事，没立教区署（或没人）由内殿执事院主事；都没人返回空 */
	FPersonHandle CityStandIn(const FXWWorld& World, FCivilizationHandle Civ)
	{
		for (const TCHAR* Inst : { TEXT("Inst.Interior"), TEXT("Inst.Chamberlain") })
		{
			if (!XWInstitutions::IsFounded(World, Civ, Inst)) { continue; }
			const FPersonHandle H = XWInstitutions::GetDoer(World, Civ, Inst);
			if (H.IsSet()) { return H; }
		}
		return FPersonHandle();
	}

	void Issue(FXWWorld& World, FCivilizationHandle Civ, const TArray<FXWCommand>& Orders)
	{
		FRuleStats& Stats = World.RuleStats.FindOrAdd(Civ);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
		for (FXWCommand Order : Orders)
		{
			Order.Source = ECommandSource::Rule;   // 第 116 问甲：决策不问大模型，规则兜底下的令都是规则来源
			const FCommandResult R = Order.Issuer.IsSet() && Order.Issuer == World.GetRulerOf(Civ) ? XWAIDecisions::IssueAsKing(World, Order) : XWCommand::Issue(World, Order);   // 王下的令被过审驳了会施压、强行（L8c5）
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

// 第 116 问甲：大模型不再挑决策——原来挂给决策框架的大模型挑法（PickFromModel、ActiveSkip、PicksUsed、FModelPickerHook）删了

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
		// 第 112 问甲第 4 条：对差事对象（人）的恨与在乎、个人目标、恐惧。冒险 / 稳妥照 Method.Fit 的分法：做法表的 Bold 正 = 冒险、负 = 稳妥、0 = 不偏
		const FPersonHandle Victim = E->Target.Kind == ENetNodeKind::Person ? E->Target.AsPerson() : FPersonHandle();
		const bool bVictim = Victim.IsSet() && Victim != Actor && World.GetEntities().FindPerson(Victim);
		const float Hate = bVictim ? XWBonds::GetHate(World, Actor, Victim) : 0.0f;
		const float Care = bVictim ? XWBonds::GetCare(World, Actor, Victim) : 0.0f;
		const float Terror = XWNetwork::Get(World, FNetNode::Of(Actor), TEXT("Terror"), FNetNode::MakeSelf());
		const FName Goal = XWAIDecisions::GetGoal(World, Actor);
		float CheapestGold = TNumericLimits<float>::Max(), FastestPct = TNumericLimits<float>::Lowest();   // 这个子目标能选的做法里最省钱的、进度最快的（显功）
		for (const FErrandMethodDef& M : Node->Methods)
		{
			if (!XWErrands::CanUseMethod(World, E->Id, M.Id)) { continue; }
			CheapestGold = FMath::Min(CheapestGold, M.Gold);
			FastestPct = FMath::Max(FastestPct, M.ProgressPct);
		}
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
			const bool bRisky = M.Bold > 0.0f, bSafe = M.Bold < 0.0f;
			C.Inputs.Add(TEXT("Bond"), bRisky ? Hate : (bSafe ? Care : 0.0f));   // 恨那人 → 狠的做法；在乎那人 → 稳的做法
			const bool bGoalFit = (Goal == TEXT("AimWealth") && M.Gold <= CheapestGold) || (Goal == TEXT("AimRise") && M.ProgressPct >= FastestPct);
			C.Inputs.Add(TEXT("GoalFit"), bGoalFit ? 100.0f : 0.0f);   // 敛财 → 最省钱的；往上爬 → 进度最快的
			C.Inputs.Add(TEXT("FearSafe"), bSafe ? Terror : 0.0f);   // 怕 → 稳的做法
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
			const uint32 SubKey = HashCombine(GetTypeHash(E->Kind.ToString()), (uint32)E->StartTurn);   // 种子按「哪种差事、哪回合开的」（承办人另算），不按全局编号：别人新开的差事不会改到他的选择（2.0 落地 B5-5）；按名字的字串哈希——FName 的哈希是名字表里的序号，每次开进程不一样，长跑会分叉（2.0 落地 B10 查出）
			if (XWAIUtility::PickAmong(World, E->Leader, MethodDecision, [](const FAICandidate&) { return true; }, SubKey, Picked)) { XWErrands::SetMethod(World, Id, Picked.Candidate.Id); }
		}
	}
}

void RunTurn(FXWWorld& World, const FRuleSkip& Skip)
{
	if (!World.AIParams.bRuleAI) { return; }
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
		if (CivObs.Issuer.IsSet() && !bPlayer)
		{
			TArray<FXWCommand> Orders;
			XW_TICK(DecideKing(World, CivObs, Orders, &Skip));
			XW_TICK(Issue(World, Civ, Orders));
			XW_TICK(XWAIDecisions::RunCourt(World, Civ));   // 外交态度、朱批、敕令（第一版落地 L8c5：别国的王用主角那一套）
		}
		if (bPlayer) { XW_TICK(XWAIDecisions::RunSchemeAdvice(World, Civ)); }   // 谋划的献策：年头递给玩家（2026-11-01 用户定）

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle City : Cities)
		{
			if (!World.GetCities().Find(City)) { continue; }   // 前面的指令可能让城没了（摧毁、迁徙易主）
			// 首都也照城主树排（2.0 落地 B7-11：犹格之国不操作也照常转，不再只在托管时排；玩家要亲自管首都排产走「指派专人」，C1-6 没做）
			Start = FPlatformTime::Seconds();
			const FCityObservation CityObs = XWObserve::ObserveCity(World, City);
			World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
			if (!CityObs.Issuer.IsSet()) { continue; }
			FPersonHandle StandIn;
			if (CityObs.bIssuerIsKing)   // 城主空缺或出城（两个入口梳理 T5，第 176 问乙）：教区署主事代排，没立由内殿执事院主事；都没人：犹格之国今年不排，别国的王自己排
			{
				StandIn = CityStandIn(World, Civ);
				if (!StandIn.IsSet() && World.IsPlayerControlled(Civ)) { continue; }
			}
			TArray<FXWCommand> Orders;
			XW_TICK(DecideGovernor(World, CityObs, World.GetRandom(EXWRandom::Rules), Orders, &Skip));
			for (FXWCommand& O : Orders) { O.Delegate = StandIn; }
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
	 * 外交第一版（用户 2026-10-04 定）：不宣战、不戒备；交战中厌战过线就提议和；
	 * 对方提议和：不是自己宣的仗就同意，自己宣的厌战过线才同意，否则拒绝；
	 * 外交与宗教部没立时王自己派使节（立了由部里每年补，2.0 落地 B8-5）；交易不主动提，别人提的按估价答（玩家介入 E-4a：收到 − 给出够门槛就同意，索要一律拒绝）。
	 */
	/** 我对它宣的那一场，战果到了目标要的线（2.0 落地 B8-8） */
	bool GoalReached(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
	{
		const FWarRecord* W = XWPacts::FindWar(World, By, Target);
		const FWarGoalDef* D = W && W->Kind < (uint8)EWarGoalKind::Num ? XWPacts::FindGoalDef((EWarGoalKind)W->Kind) : nullptr;
		return D && XWPacts::GetWarScore(World, By, Target) >= D->Score;
	}

	void DecideDiplomacy(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const float Line = XWAIRules::GetThreshold(TEXT("PeaceWarWeariness"));
		const bool bWeary = Obs.WarWeariness >= Line;   // 本国的人悲痛 + 绝望的平均（重做落地 1g-2）
		for (const FObservedCiv& Other : Obs.Others)
		{
			if (Other.bTheyOfferPeace)
			{
				// 按战果议和（2.0 落地 B8-8）：它对我宣的仗有目标、战果 > 0，议和就要按战果给——厌战到线、或它的战果到 WarScoreYield 才认；我宣的仗目标到手也收
				const FWarRecord* Theirs = XWPacts::FindWar(World, Other.Handle, Obs.Civ);
				const bool bTerms = Theirs && Theirs->Kind < (uint8)EWarGoalKind::Num && XWPacts::GetWarScore(World, Other.Handle, Obs.Civ) > 0.0f;
				const bool bYield = bTerms && XWPacts::GetWarScore(World, Other.Handle, Obs.Civ) >= XWAIRules::GetThreshold(TEXT("WarScoreYield"));
				const bool bAccept = bTerms ? (bWeary || bYield) : (!Other.bWeDeclared || bWeary || GoalReached(World, Obs.Civ, Other.Handle));
				if (const FXWCommand* C = FindAction(Obs.Actions, bAccept ? ECommandVerb::AcceptPeace : ECommandVerb::RejectPeace, Other.Handle))
				{
					Order(Out, *C, bAccept ? (Other.bWeDeclared ? XWText::Fmt(TEXT("Rule.Why.WarWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1)) : XWText::Str(TEXT("Rule.Why.NotOurWar")))
						: XWText::Fmt(TEXT("Rule.Why.OurWarNotWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1), TEXT("Line"), XWText::Num(Line, 1)));
				}
			}
			else if ((bWeary || (XWAIRules::GetThreshold(TEXT("PeaceGoalTaken")) > 0.0f && GoalReached(World, Obs.Civ, Other.Handle))) && !Other.bWeOfferPeace)
			{
				if (const FXWCommand* C = FindAction(Obs.Actions, ECommandVerb::ProposePeace, Other.Handle))
				{
					Order(Out, *C, bWeary ? XWText::Fmt(TEXT("Rule.Why.WarWeary"), TEXT("Weariness"), XWText::Num(Obs.WarWeariness, 1)) : XWText::Str(TEXT("Rule.Why.GoalReached")));
				}
			}
		}

		// 使节：外交与宗教部没立时王按候选顺序派（一回合一位，挑人见官职补缺）
		if (!XWInstitutions::IsFounded(World, Obs.Civ, TEXT("Inst.ForeignFaith")))
		{
			if (const FXWCommand* C = Obs.Actions.FindByPredicate([](const FXWCommand& X) { return X.Verb == ECommandVerb::SendDelegation; }))
			{
				Order(Out, *C, XWText::Str(TEXT("Rule.Why.Delegation")));
			}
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

	/** 产出按本国的产出权重折算（g5d；方针 D2-2 删了） */
	float YieldValue(const FYields& Y, const FCivilization* Civ) { return XWAIRules::WeightedYield(Y, Civ); }

	float TileValue(const FXWWorld& World, int32 Tile, const FCivilization& Civ);

	/** 排产：队列空了才排一项（用户定甲）。修复固定高分；建筑、区域、神迹按价值 ÷ 生产力花费 */
	/** 排产的候选与估分（城主排产、营建献策共用，L4-8 从排产里拆出来）：按先后交给 Consider */
	void ForEachProductionOption(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TFunctionRef<void(const FXWCommand&, float, const FString&)> Consider)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);

		const bool bHousingTight = Obs.Population >= Obs.Housing - 1.0f;
		const float HousingWeight = XWAIRules::GetThreshold(bHousingTight ? TEXT("HousingTightWeight") : TEXT("HousingLooseWeight"));
		const FCityMorale Morale = XWSerenity::ComputeCityMorale(Obs.City, World);
		const bool bUneasy = Morale.Level >= ESerenityLevel::Uneasy;   // 城不安（缺安宁）：安宁、娱乐类的楼加分（第一版落地 L8c6-3，B8）
		const bool bFloodRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Flood);   // 这城会闹洪水 / 旱灾：减灾的楼加分（2.0 落地 B5-10）
		const bool bDroughtRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Drought);
		const bool bVolcanoRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Volcano);   // 会喷、会震的城：火山瞭望塔、测震塔加分（2.0 落地 B8b）
		const bool bQuakeRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Quake);
		// 一栋楼值多少：自己的产出（按产出权重）+ 住房 + 这条线的基础分（`LinePriority`）+ 急需时城墙、安宁另加（2.0 落地 B5：楼一格一栋）
		auto Score = [&](const FBuildingDef& Def, FString& Why) -> float
		{
			const float Line = XWAIRules::GetWeight(TEXT("LinePriority"), Def.Line, 0.0f, Civ);
			float Value = YieldValue(XWBuildingModifiers::GetOwnYields(Def.Id), Civ) + XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("Housing")) * HousingWeight + Line;
			Why = XWText::Fmt(TEXT("Rule.Why.BuildingValue"), TEXT("Building"), FText::FromString(Def.DisplayName), TEXT("Value"), XWText::Num(Value, 1));
			if (bHousingTight && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("Housing")) > 0.0f) { Why += XWText::Fmt(TEXT("Rule.Why.HousingTight"), TEXT("Population"), XWText::Int(Obs.Population), TEXT("Housing"), XWText::Num(Obs.Housing)); }
			if ((bFloodRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("FloodFoodLossPct")) < 0.0f) || (bDroughtRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("DroughtFoodLossPct")) < 0.0f)
				|| (bVolcanoRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("VolcanoDeathPct")) < 0.0f) || (bQuakeRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("QuakeDeathPct")) < 0.0f))
			{
				Value += XWAIRules::GetThreshold(TEXT("MitigationBonus"), Civ);   // 减灾（2.0 落地 B5-10）：这城会闹洪水 / 旱灾，粮仓线另加
				Why += XWText::Str(TEXT("Rule.Why.DisasterRisk"));
			}
			if (const float Calm = XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("Serenity")); bUneasy && Calm > 0.0f)
			{
				Value += Calm * XWAIRules::GetThreshold(TEXT("UnrestSerenityWeight"), Civ);
				Why += XWText::Fmt(TEXT("Rule.Why.CityUneasy"), TEXT("Level"), FText::FromString(GetSerenityLevelName(Morale.Level)));
			}
			return Value;
		};

		// 升级：本城每格楼的下一级（观察层已经试过能排）
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::EnqueueBuilding) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			if (!Def || Def->ProductionCost <= 0.0f) { continue; }
			FString Why;
			const float Value = Score(*Def, Why);
			if (Value > 0.0f) { Consider(C, Value / Def->ProductionCost, Why); }
		}

		// 新楼：这座城还没有的线，格挑放弃得最少的（那一格原来的产出按产出权重最低），同分取格号小的
		for (const FPlacementParts& Parts : Obs.DistrictSites)
		{
			const FBuildingDef* Def = XWBuilding::Find(Parts.Building);
			if (!Def || Def->ProductionCost <= 0.0f || Parts.Tiles.Num() == 0 || !Civ) { continue; }
			FString Why;
			const float Value = Score(*Def, Why);
			if (Value <= 0.0f) { continue; }
			TArray<int32> Tiles = Parts.Tiles;
			Tiles.Sort();
			int32 BestTile = INDEX_NONE;
			float BestLoss = TNumericLimits<float>::Max();
			for (int32 Tile : Tiles)
			{
				const float Loss = TileValue(World, Tile, *Civ);
				if (Loss < BestLoss) { BestLoss = Loss; BestTile = Tile; }
			}
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueBuilding;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Def->Id;
			C.Tile = BestTile;
			Consider(C, Value / Def->ProductionCost, Why);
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
		return R && R->LastSubsidyTurn != INDEX_NONE && World.GetCurrentTurn() - R->LastSubsidyTurn <= FMath::Max(1, World.AgingParams.TurnsPerYear);   // 一年之内：一回合一年以后含去年（B0-1）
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
			else if (I.Kind == ECityPlanKind::District)   // 规划里写了格的新楼（2.0 落地 B5：原「区域」）
			{
				C.Verb = ECommandVerb::EnqueueBuilding;
				bCan = Obs.DistrictSites.ContainsByPredicate([&I](const FPlacementParts& P) { return P.Building == I.Id && P.Tiles.Contains(I.Tile); });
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

	/**
	 * 有天使要晋升就去造神迹（数值统一调第一组 A5，用户 11-13 定甲）：这座城里有主教只差构筑神迹就能升天使
	 * （本国结了天使的果实、途径名额没满，城里没有本途径没人绑的神迹），挑他那条途径在这座城能放的、最便宜的一座；
	 * 有就排上返回 true。神性、理性不看（神迹要造几年，神性边等边凝；理性晋升时吃的叶子会补），安抚物不看（升的时候再买）。
	 * awg 查出原来要「持有的神性到天使门槛」一条都排不上（主教卡在神迹的有 3 ~ 7 人，一座都没为天使造），删了
	 */
	bool OrderWonderForAngel(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, TArray<FXWCommand>& Out)
	{
		if (Obs.WonderSites.Num() == 0) { return false; }
		TArray<FCityHandle> OwnCities;   // 本国别的城里有这条途径没人绑的神迹就不另造：本国有一座就能升（用户 11-15 第 55 问甲）
		World.GetCities().GetCitiesOf(City.Civilization, OwnCities);
		for (FPersonHandle P : City.Citizens)   // 市民表序：确定
		{
			const FPerson* Who = World.GetEntities().FindPerson(P);
			if (!Who || Who->Rank != ESequenceRank::Bishop) { continue; }
			if (XWSequence::CanPromote(World, P, Obs.City, NAME_None, TArray<FItemHandle>()) != EBreakthroughResult::NoWonder) { continue; }
			if (!XWSequence::HasQuotaOnPathway(World, XWSequence::GetPathwayOf(World, P), ESequenceRank::Angel)) { XWDiag::Count(TEXT("AngelWonder"), TEXT("QuotaFull"), City.Civilization.Index); continue; }
			if (OwnCities.ContainsByPredicate([&World, P](FCityHandle C) { return !XWSequence::FreeWonderIn(World, C, XWSequence::GetPathwayOf(World, P)).IsNone(); })) { continue; }   // 本国有，不另造
			const FName Pathway = XWSequence::GetPathwayOf(World, P);
			const FPlacementParts* Best = nullptr;
			const FWonderDef* BestDef = nullptr;
			for (const FPlacementParts& Parts : Obs.WonderSites)
			{
				const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
				if (!Def || Def->Pathway != Pathway || Parts.Tiles.Num() == 0) { continue; }
				if (!BestDef || Def->ProductionCost < BestDef->ProductionCost) { Best = &Parts; BestDef = Def; }
			}
			if (!Best) { XWDiag::Count(TEXT("AngelWonder"), TEXT("NoSite"), City.Civilization.Index); continue; }   // 这座城放不下他那条途径的神迹（都造了、没解锁、没地方）
			XWDiag::Count(TEXT("AngelWonder"), TEXT("Ordered"), City.Civilization.Index);
			TArray<int32> Tiles = Best->Tiles;
			Tiles.Sort();
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueWonder;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Best->Wonder;
			C.Tile = Tiles[0];
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.WonderForAngel"), TEXT("Wonder"), FText::FromString(BestDef->DisplayName), TEXT("Person"), FText::FromString(Who->Name)));
			return true;
		}
		// 本国别的城有只差神迹的主教、本国哪座城都没有本途径没人绑的神迹、也没有哪座城正在造本途径的：这座城放得下就造（本国有一座就能升，用户 11-15 第 55 问甲）
		// （「本国一座都没有，才去造新的」，用户 11-13；原来只在主教住的城造，那座城常放不下剩下那座，aq 长跑一座都没造成）
		const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);
		if (!Civ) { return false; }
		for (FPersonHandle P : Civ->People)   // 名单序：确定
		{
			const FPerson* Who = World.GetEntities().FindPerson(P);
			const FCityHandle Home = World.GetCities().GetCityOf(P);
			if (!Who || Who->Rank != ESequenceRank::Bishop || !Home.IsSet() || Home == Obs.City) { continue; }
			const FName Pathway = XWSequence::GetPathwayOf(World, P);
			if (XWSequence::CanPromote(World, P, Home, NAME_None, TArray<FItemHandle>()) != EBreakthroughResult::NoWonder || !XWSequence::HasQuotaOnPathway(World, Pathway, ESequenceRank::Angel)) { continue; }
			if (OwnCities.ContainsByPredicate([&World, Pathway](FCityHandle C) { return !XWSequence::FreeWonderIn(World, C, Pathway).IsNone(); })) { continue; }
			const bool bQueued = OwnCities.ContainsByPredicate([&World, Pathway](FCityHandle C)
			{
				const FCity* X = World.GetCities().Find(C);
				return X && X->ProductionQueue.ContainsByPredicate([Pathway](const FProductionItem& I) { const FWonderDef* D = I.Type == EProductionItemType::Wonder ? XWWonder::Find(I.BuildingId) : nullptr; return D && D->Pathway == Pathway; });
			});
			if (bQueued) { continue; }
			const FPlacementParts* Best = nullptr;
			const FWonderDef* BestDef = nullptr;
			for (const FPlacementParts& Parts : Obs.WonderSites)
			{
				const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
				if (!Def || Def->Pathway != Pathway || Parts.Tiles.Num() == 0) { continue; }
				if (!BestDef || Def->ProductionCost < BestDef->ProductionCost) { Best = &Parts; BestDef = Def; }
			}
			if (!Best) { continue; }
			TArray<int32> Tiles = Best->Tiles;
			Tiles.Sort();
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueWonder;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Best->Wonder;
			C.Tile = Tiles[0];
			XWDiag::Count(TEXT("AngelWonder"), TEXT("OrderedElsewhere"), City.Civilization.Index);
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.WonderForAngel"), TEXT("Wonder"), FText::FromString(BestDef->DisplayName), TEXT("Person"), FText::FromString(Who->Name)));
			return true;
		}
		return false;
	}

	void DecideProduction(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TArray<FXWCommand>& Out)
	{
		if (Obs.Queue.Num() > 0) { return; }
		if (!World.IsPlayerControlled(City.Civilization) && OrderWonderForAngel(World, Obs, City, Out)) { return; }   // 有天使要晋升就去造神迹（A5）：排在建城规划前面；玩家的国由玩家定
		if (City.bIsCapital && World.IsPlayerControlled(City.Civilization) && !XWInstitutions::HasDutyDoer(World, City.Civilization, TEXT("Duty.CapitalBuild"))) { return; }   // 首都营建没人负责：不排新的，已经在建的照建（内容审核第 4 批，第 1 批定）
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
			if (C.Verb == ECommandVerb::EnqueueBuilding)   // 有格的是新楼（规划写格），升级只写哪一栋
			{
				const FBuildingDef* Def = XWBuilding::Find(C.Id);
				if (Def && Def->Level == 1) { I.Kind = ECityPlanKind::District; }
				else { I.Kind = ECityPlanKind::Building; I.Tile = INDEX_NONE; }
			}
			else if (C.Verb == ECommandVerb::EnqueueWonder) { I.Kind = ECityPlanKind::Wonder; }
			else { return; }   // 修复不进规划
			All.Add({ I, Score });
		});
		Algo::StableSortBy(All, [](const TPair<FCityPlanItem, float>& X) { return -X.Value; });
		const int32 Max = FMath::Max(1, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("PlanSuggestItems"))));
		for (int32 I = 0; I < All.Num() && Out.Num() < Max; ++I) { Out.Add(All[I].Key); }
	}
	struct FPlanSuggesterHook { FPlanSuggesterHook() { XWCityPlans::SetSuggester(&SuggestPlan); } } GPlanSuggesterHook;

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

	/** 本国首都库里的安抚物 + 各城正在做的「凝固理性」（L9c 信徒过半：城主挂这个项目的限量） */
	int32 AppeasementStockCount(const FXWWorld& World, FCivilizationHandle Civ)
	{
		int32 Count = 0;
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(Civ), Stock);
		for (FItemHandle H : Stock)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (Def && Def->Category == XWItems::GetAppeasementCategory()) { ++Count; }
		}
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle H : Cities)
		{
			if (const FCity* C = World.GetCities().Find(H))
			{
				for (const FActiveProject& P : C->Projects) { if (P.ProjectId == TEXT("CondenseReason")) { ++Count; } }
			}
		}
		return Count;
	}

	/** 本国有没有信徒及以上的人一件装备都没穿（L9c 多加安抚物获取甲4：凝固理性也给打造备料） */
	bool WantsGear(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return false; }
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Rank == ESequenceRank::Mortal || !XWLifeStage::IsAdult(*P)) { continue; }
			bool bWorn = false;
			for (const FItemHandle& Slot : P->EquipSlots) { bWorn |= Slot.IsSet(); }
			if (!bWorn) { return true; }
		}
		return false;
	}

	/** 项目（打造除外）：要花的那种货币 ≥ 花费 × 留钱倍数才挂；「秘藏神启」手里的图够了就不挂；「凝固理性」首都库够了、又没人差、也没人缺装备（或库已到装备备料线）就不挂 */
	bool WantsAppeasement(const FXWWorld& World, FCivilizationHandle CivHandle);

	/**
	 * 抄录图纸（第一版落地 L9c T1）：本国库里的抄本少于「抄本存几张」、城库的金币 ≥ 花费 × 留钱倍数，挑一张抄——
	 * 分 = 没有这张图纸的别国数 ×（品级序号 + 1），库里已有这张抄本的不抄、没有别国缺的不抄；同分照候选顺序（图纸表序）
	 */
	const FXWCommand* PickCopy(const FXWWorld& World, const FCityObservation& Obs, float Times, float& OutCost)
	{
		const FCivilizationHandle CivHandle = Obs_Civ(World, Obs);
		TArray<FItemHandle> Copies;
		XWSkillResearch::GetStoredCopies(World, CivHandle, Copies);
		if (Copies.Num() >= (int32)XWAIRules::GetThreshold(TEXT("BlueprintCopyStock"))) { return nullptr; }
		TSet<FName> InStock;
		for (FItemHandle H : Copies) { FName S; if (XWSkillResearch::IsCopy(World, H, &S)) { InStock.Add(S); } }
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const float Gold = XWHoldings::Get(World, FHolder::OfCity(Obs.City), EYieldType::Gold);
		const FXWCommand* Best = nullptr;
		int32 BestScore = 0;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::StartProject || C.Id != TEXT("CopyBlueprint") || !C.Ids.IsValidIndex(0) || InStock.Contains(C.Ids[0])) { continue; }
			const FName Skill = C.Ids[0];
			const float Cost = XWSkillResearch::GetCopyCost(World, Skill);
			if (Gold < Cost * Times) { continue; }
			int32 Missing = 0;
			for (FCivilizationHandle H : Civs)
			{
				const FCivilization* Other = World.GetEntities().FindCivilization(H);
				if (H != CivHandle && Other && !XWSkillResearch::HasBlueprint(*Other, Skill)) { ++Missing; }
			}
			const int32 Score = Missing * (XWSkillResearch::GetGradeIndex(Skill) + 1);
			if (Score > BestScore) { Best = &C; BestScore = Score; OutCost = Cost; }
		}
		return Best;
	}

	void DecideProjects(const FXWWorld& World, const FCityObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));
		float CopyCost = 0.0f;
		const FXWCommand* Copy = PickCopy(World, Obs, Times, CopyCost);
		if (Copy)   // 抄录图纸（术式研究 B6-19 起不挂项目，攒满点直接得）
		{
			const FNeutralSkillDef* Skill = XWNeutralSkills::Find(Copy->Ids[0]);
			Order(Out, *Copy, XWText::Fmt(TEXT("Rule.Why.CopyBlueprint"), TEXT("Skill"), FText::FromString(Skill ? Skill->Name : Copy->Ids[0].ToString()), TEXT("Cost"), XWText::Num(CopyCost)));
		}
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::StartProject) { continue; }
			if (C.Id == TEXT("CopyBlueprint")) { continue; }
			const FProjectDef* Def = XWProject::Find(C.Id);
			if (!Def) { continue; }
			if (C.Id == TEXT("HiddenOracle") && HeldMapCount(World, Obs_Civ(World, Obs)) >= (int32)XWAIRules::GetThreshold(TEXT("TreasureMapStockCap"))   // 图够了先探（d5）
				&& (HeldMapCount(World, Obs_Civ(World, Obs)) >= (int32)(XWAIRules::GetThreshold(TEXT("TreasureMapStockCap")) + XWAIRules::GetThreshold(TEXT("PromoteNeedExtraMaps"))) || !WantsAppeasement(World, Obs_Civ(World, Obs)))) { continue; }   // 有人晋升差安抚物：多挂几张（L8c6-5）
			if (C.Id == TEXT("CondenseReason"))
			{
				const int32 Stock = AppeasementStockCount(World, Obs_Civ(World, Obs));
				if (Stock >= (int32)XWAIRules::GetThreshold(TEXT("AppeasementStockCap")) && !WantsAppeasement(World, Obs_Civ(World, Obs))
					&& (Stock >= (int32)XWAIRules::GetThreshold(TEXT("AppeasementGearCap")) || !WantsGear(World, Obs_Civ(World, Obs)))) { continue; }   // 首都库够了、没人只差安抚物、也没人缺装备：不凝（L9c 信徒过半；缺装备那条 L9c 多加安抚物获取甲4）
			}
			if (C.Id == TEXT("CondenseReason") && Out.ContainsByPredicate([&C](const FXWCommand& O) { return O.Verb == ECommandVerb::StartProject && O.City == C.City && O.Id == TEXT("HiddenOracle"); })) { continue; }   // 圣地一次只挂一个：这回合挂了秘藏神启就不凝
			const float Cost = Def->CostYield == EYieldType::Num ? 0.0f : XWProject::GetCostAmount(World, Obs_Civ(World, Obs), *Def);
			const float Have = Def->CostYield == EYieldType::Num ? 0.0f : XWHoldings::Get(World, FHolder::OfCity(Obs.City), Def->CostYield);   // 本城的库（L4-1）
			if (Def->CostYield != EYieldType::Num && Have < Cost * Times) { continue; }
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Project"), TEXT("Project"), FText::FromString(Def->DisplayName),
				TEXT("Yield"), FText::FromString(Def->CostYield == EYieldType::Num ? XWText::Str(TEXT("Rule.Why.Free")) : FString(GetYieldName(Def->CostYield))), TEXT("Have"), XWText::Num(Have), TEXT("Cost"), XWText::Num(Cost), TEXT("Times"), XWText::Num(Times)));
		}
	}

	/** 开商路：照搬原来的自动规划（用户定甲）——人口够才派；国际优先。只从认识的城里挑 */
	void DecideTradeRoute(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, FRandomStream& Rand, TArray<FXWCommand>& Out)
	{
		if (City.GetPopulation() < World.TradeParams.MinPopulationToSend) { return; }
		const FXWCommand* Best = nullptr;
		bool bBestInternational = false;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::OpenTradeRoute) { continue; }
			const FCity* To = World.GetCities().Find(C.TargetCity);
			const bool bInternational = To && To->Civilization != City.Civilization;
			if (!Best || (bInternational && !bBestInternational)) { Best = &C; bBestInternational = bInternational; }
		}
		if (!Best) { return; }
		FXWCommand C = *Best;
		if (bBestInternational) { Rand.FRand(); }   // 渗透删了（冗余审计第 137 问），这一次掷骰先留着：规则随机流宣战扣使节也在用，删了会错位、长跑分叉；下次重记基线时一起删
		Order(Out, C, XWText::Str(bBestInternational ? TEXT("Rule.Why.RouteInternational") : TEXT("Rule.Why.RouteDomestic")));
	}
}

namespace
{
	// ---- 王那棵树的叶子（AI g3d：原来 DecideKing 依次调的 3 段，顺序由 Content/XW/Data/AI/King.json 定） ----

	/** 王树的上下文：一个文明这回合 */
	struct FKingTreeContext
	{
		const FXWWorld& World;
		const FCivObservation& Obs;
		const FCivilization& Civ;
		TArray<FXWCommand>& Out;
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
		if (const FPerson* K = World.GetEntities().FindPerson(King); !K || !XWLifeStage::IsAdult(*K)) { return; }   // 年幼的王不能亲手赠礼（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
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

	/** 王树的叶子：外交、信条是原来那一段原样调用；研究 L8c4 起走效用选择节点（`XWAIDecisions`，方针 D2-2 删了）；「做成」= 这一步多出了要下的令 */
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
			Add(TEXT("Diplomacy"), [](FKingTreeContext& X) { DecideDiplomacy(X.World, X.Obs, X.Civ, X.Out); }, TEXT("AITree.King.Diplomacy"));
			Add(TEXT("Gift"), [](FKingTreeContext& X) { DecideGift(X.World, X.Obs.Civ, X.Out); }, TEXT("AITree.King.Gift"));
		}
	};
	FKingLeaves GKingLeaves;

	/** 王树的效用选择节点（第一版落地 L8c4）：研究按游戏设计总纲重做，在 `XWAIDecisions` */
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
	FKingTreeContext Context{ World, Observation, *Civ, OutOrders };
	XWAITree::Run(EAITreeKind::King, &Context);
}

namespace
{
	/**
	 * 首都库里给晋升留的安抚物（e4，用户定甲；L9c-1c 起 2026-10-29 用户定甲：只给现在就能升的人留）：本国的人里除了安抚物都够了的，
	 * 照规则兜底的挑法挑出这几件、拿着它们一升就成的，留下这几件；没人能升就不占，打造、集市照常。
	 * MaxPeople：只给本国名单上前几个能升的人留（打造用，L9c 信徒过半用户定甲：每国每回合只升 1 人，给几百人同时留件会让打造永远拿不到料）
	 */
	TSet<FItemHandle> ReservedForPromotion(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock, int32 MaxPeople = MAX_int32, TMap<FItemHandle, FPersonHandle>* OutWho = nullptr);
	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock);
	const TSet<FItemHandle>& ReservedForContain(const FXWWorld& World, FCivilizationHandle Civ);

	/** 集市不挂给晋升留的安抚物（三级交易，L8c6b） */
	void HoldBackForPromotion(const FXWWorld& World, FCityHandle CityHandle, TArray<FItemHandle>& InOut)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const TSet<FItemHandle> Reserved = ReservedForPromotion(World, City->Civilization, InOut);
		InOut.RemoveAll([&Reserved](FItemHandle H) { return Reserved.Contains(H); });
		// 首都库里合本国途径的完美、神话叶子留着不挂（本国的天使晋升、准神容纳从首都库直接拿；不合本途径的挂出来，任何一国都能买；用户 11-15 第 58 问乙）
		const FCivilization* Civ = City->bIsCapital ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (!Civ || Civ->Pathway.IsNone()) { return; }
		const FName Pathway = Civ->Pathway;
		InOut.RemoveAll([&World, &Pathway](FItemHandle H)
		{
			const FItemInstance* It = World.Items.Find(H);
			return It && XWMarket::IsOpenGoods(World, H) && XWSequence::FitsPathway(Pathway, It->DefId);
		});
	}
	struct FMarketHoldBackHook { FMarketHoldBackHook() { XWMarket::SetHoldBack(&HoldBackForPromotion); } } GMarketHoldBackHook;

	/** 拍卖会买来送人照送礼算（L9c 交易第二轮）：规则兜底同时管交易与送礼，在这里登记，交易不回头调爱好与需求 */
	void AuctionGift(FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FItemHandle Item) { XWTastes::Give(World, Giver, Recipient, NAME_None, Item); }
	struct FAuctionGiftHook { FAuctionGiftHook() { XWCommerce::SetGiftHook(&AuctionGift); } } GAuctionGiftHook;

	/** 按品级从低到高排（同档保持原来的先后） */
	TArray<FItemHandle> LowestTierFirst(const FXWWorld& World, const TArray<FItemHandle>& Stock)
	{
		TArray<FItemHandle> Sorted = Stock;
		Algo::StableSortBy(Sorted, [&World](FItemHandle H) { const FItemInstance* It = World.Items.Find(H); return It ? (int32)It->Tier : 99; });
		return Sorted;
	}

	TSet<FItemHandle> ReservedForPromotion(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock, int32 MaxPeople, TMap<FItemHandle, FPersonHandle>* OutWho)
	{
		TSet<FItemHandle> Out;
		int32 People = 0;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return Out; }
		for (FItemHandle I : ReservedForContain(World, Civ)) { if (Stock.Contains(I)) { Out.Add(I); } }   // 先给被挑中的天使留容纳的那几件（用户 11-16 第 59 问甲）
		TArray<FItemHandle> Left = Stock;   // 前一个人留下的，后面的人不再算
		Left.RemoveAll([&Out](FItemHandle I) { return Out.Contains(I); });
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCityHandle City = World.GetCities().GetCityOf(H);
			if (!P || P->IsMonster() || !City.IsSet() || XWSequence::GetPathwayOf(World, H).IsNone()) { continue; }
			if (XWSequence::CanPromote(World, H, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }   // 安抚物之前的几关还没过
			const TArray<FItemHandle> Items = PickPromotionItems(World, H, *P, Left);
			if (Items.Num() == 0 || XWSequence::CanPromote(World, H, City, NAME_None, Items) != EBreakthroughResult::Ok) { continue; }   // 神性、理性还不够也不留
			for (FItemHandle I : Items)
			{
				if (Stock.Contains(I)) { Out.Add(I); if (OutWho) { OutWho->Add(I, H); } }
				Left.Remove(I);
			}
			if (++People >= MaxPeople) { break; }
		}
		return Out;
	}

	/** 本国有没有人下一次晋升要这一档的安抚物（打造挑安抚物，L8c6-6） */
	bool TierWantedForPromotion(const FXWWorld& World, const FCivilization& Civ, EAppeasementTier Tier)
	{
		for (FPersonHandle H : Civ.People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || XWSequence::GetPathwayOf(World, H).IsNone() || P->Rank >= ESequenceRank::QuasiGod) { continue; }
			const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
			if (Cost && Cost->Tier == Tier) { return true; }
		}
		return false;
	}

	float EquipValue(const FXWWorld& World, FItemHandle Item);
	float EquipValueFor(const FXWWorld& World, FPersonHandle H, FItemHandle Item);

	/**
	 * 他在集市上买得起的、这一格最好的那件（三级交易，L8c6b）：金币 ≥ 价钱 ×「项目留钱倍数」；没有返回空。
	 * 性能（L9c 货物流通收拢，用户叫停 b50l 后改）：适性倍数按装备种类每人只算一次（同一种装备倍数一样），先按「加值 × 倍数」从高往低排，
	 * 价钱与买得成买不成只从最好的往下查到第一件成的——挑出来的和原来逐件比一样（同值取先挂的）
	 */
	/** 一座城挂着的某一格装备：句柄、种类、底子值（不看人）。挂单缓存开着时按它的版本缓存，作废就重算（2.0 落地 B10：b10b 第 750 回合 BestBuyable 每次 0.43 毫秒） */
	struct FListedGear { FItemHandle Item; FName DefId; float Base = 0.0f; };
	const TArray<FListedGear>& ListedGearOf(const FXWWorld& World, FCityHandle City, EEquipSlot Slot)
	{
		struct FGearCache { int32 Stamp = INDEX_NONE; TMap<TTuple<FCityHandle, uint8>, TArray<FListedGear>> Lists; };
		static FGearCache Cache;
		static TArray<FListedGear> Scratch;
		auto Build = [&World, City, Slot](TArray<FListedGear>& Out)
		{
			Out.Reset();
			TArray<FItemHandle> Listed;
			XWMarket::GetListedIgnoringHoldBack(World, City, Listed);   // 只要装备：「给晋升留的」只挪安抚物，不过那一道，装备一件不差（性能，数值统一调 11-13）
			for (FItemHandle Item : Listed)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
				if (!Def || Def->Slot != Slot) { continue; }
				Out.Add({ Item, It->DefId, EquipValue(World, Item) });
			}
		};
		const int32 Stamp = XWMarket::GetListedCacheStamp();
		if (Stamp == INDEX_NONE) { Build(Scratch); return Scratch; }   // 没开挂单缓存：照旧每次现算
		if (Cache.Stamp != Stamp) { Cache.Lists.Reset(); Cache.Stamp = Stamp; }
		const TTuple<FCityHandle, uint8> Key(City, (uint8)Slot);
		if (const TArray<FListedGear>* Got = Cache.Lists.Find(Key)) { return *Got; }
		TArray<FListedGear>& Out = Cache.Lists.Add(Key);
		Build(Out);
		return Out;
	}

	FItemHandle BestBuyable(const FXWWorld& World, FPersonHandle H, EEquipSlot Slot, float* OutPrice = nullptr, float TimesOverride = -1.0f)
	{
		XW_DIAG_SCOPE("BestBuyable");   // 性能取样（L9c 货物流通收拢）
		const XWModifiers::FGetCacheScope ModifierCache;   // 只挑不改世界（性能）
		const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
		if (Gold <= 0.0f) { return FItemHandle(); }   // 没钱的不看集市
		TArray<FCityHandle> Markets;   // 全国集市（L9c 交易第二轮）：本国、同盟、开放边界的都看
		XWMarket::GetMarketsFor(World, H, Markets);
		const float Times = TimesOverride >= 0.0f ? TimesOverride : XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));
		struct FCand { FItemHandle Item; FCityHandle City; float Value; };
		TArray<FCand> Cands;
		TMap<FName, float> MultByDef;
		for (FCityHandle City : Markets)
		{
			for (const FListedGear& G : ListedGearOf(World, City, Slot))   // 这座城挂着的这一格装备与底子值（随挂单缓存一起作废，2.0 落地 B10 性能）
			{
				float* M = MultByDef.Find(G.DefId);
				if (!M) { M = &MultByDef.Add(G.DefId, XWAptitude::GetGearMultiplier(World, H, *World.Items.Find(G.Item))); }
				const float Value = G.Base * *M;
				if (Value > 0.0f) { Cands.Add({ G.Item, City, Value }); }
			}
		}
		Cands.StableSort([](const FCand& A, const FCand& B) { return A.Value > B.Value; });
		for (const FCand& C : Cands)
		{
			const float Price = XWMarket::GetPrice(World, C.City, C.Item, H);
			if (Price < 0.0f || Gold < Price * Times || !XWMarket::CheckBuy(World, H, C.Item).bOk) { continue; }
			if (OutPrice) { *OutPrice = Price; }
			return C.Item;
		}
		return FItemHandle();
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
			FItemInstance Probe;   // 打出来穿在他身上值多少（L9c 装备适性：照他这一类的适性折算）
			Probe.DefId = Def.Id;
			const float Mine = Value * XWAptitude::GetGearMultiplier(World, H, Probe);
			if ((Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f) >= Mine) { continue; }
			if (XWAptitude::GetGrade(World, H, Def.GearClass) > EAptitudeGrade::A) { continue; }   // 不合身（B、C）的不自己出钱打这一类
			if (const FItemHandle Ready = BestBuyable(World, H, Def.Slot); Ready.IsSet() && EquipValueFor(World, H, Ready) >= Mine) { continue; }   // 集市上有现成的就去买，不打（L8c6b）
			if (Have > BestGold || !Best.IsSet()) { Best = H; BestGold = Have; }
		}
		return Best;
	}

	/**
	 * 打造缺料去集市买（L9c 货不够 ②，用户定都做；货一律走集市）：这座城最想打的那件卡在安抚物或战略资源上，就这一回合先买缺的，下一回合再打。
	 * 谁付：个人出钱的那个人用自己的钱；国库出钱的由城主用他管的那座城的库（`MarketBuy` Slot = 1，买到的进国库）。
	 * 安抚物：缺的那一件按主属性找普通档、最便宜的一件；战略资源：别国集市上最便宜的一种，买够差的份数（本国首都的就是本国库存，不算）。价 × 留钱倍数要付得起
	 */
	bool BuyForCraft(const FXWWorld& World, const FCityObservation& Obs, FCivilizationHandle CivHandle, const FCivilization& Civ, const FEquipmentDef& Def, FPersonHandle Patron, bool bStrategic,
		const TArray<FItemHandle>& Have, const TSet<FItemHandle>& Reserved, TArray<FXWCommand>& Out)
	{
		const FPersonHandle Buyer = Patron.IsSet() ? Patron : Obs.Issuer;
		if (!Buyer.IsSet()) { return false; }
		const bool bCityFunds = !Patron.IsSet();
		FHolder Payer = FHolder::OfPerson(Buyer);
		if (bCityFunds)
		{
			const FCityHandle Home = XWCommerce::GetGovernedCity(World, Buyer);
			if (!Home.IsSet()) { return false; }
			Payer = FHolder::OfCity(Home);
		}
		const float Funds = XWHoldings::Get(World, Payer, EYieldType::Gold);
		const float Times = FMath::Max(1.0f, XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple")));
		TArray<FCityHandle> Markets;
		XWMarket::GetMarketsFor(World, Buyer, Markets);
		FXWCommand C;
		C.Verb = ECommandVerb::MarketBuy;
		C.Issuer = Buyer;
		C.Slot = bCityFunds ? 1 : 0;
		if (bStrategic)
		{
			float Owned = 0.0f;
			for (const FResourceDefinition& Res : XWResources::GetAll()) { if (Res.Class == EResourceClass::Strategic) { Owned += Civ.GetStockpile(Res.Name); } }
			const int32 Missing = FMath::CeilToInt(XWCrafting::GetRecipe(World, Def, EGearTier::Common).StrategicUnits - Owned);   // 照凡品的料单补（多数打的是凡品）
			if (Missing <= 0) { return false; }
			float BestPrice = MAX_flt;
			for (FCityHandle Market : Markets)
			{
				const FCity* M = World.GetCities().Find(Market);
				if (!M || M->Civilization == CivHandle) { continue; }
				for (const FResourceDefinition& Res : XWResources::GetAll())
				{
					if (Res.Class != EResourceClass::Strategic || XWMarket::GetLuxuryOnSale(World, Market, Res.Name) < Missing) { continue; }
					const float Price = XWMarket::GetStrategicPrice(World, Market, Res.Name, Buyer);
					if (Price < 0.0f || Price >= BestPrice || Price * Missing * Times > Funds || !XWMarket::CheckBuyLuxury(World, Buyer, Market, Res.Name, Missing, bCityFunds).bOk) { continue; }
					BestPrice = Price;
					C.City = Market;
					C.Id = Res.Name;
					C.Amount = (float)Missing;
				}
			}
			if (C.Id.IsNone()) { return false; }
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.CraftBuyStrategic"), TEXT("Item"), FText::FromString(Def.Name), TEXT("Units"), XWText::Int(Missing), TEXT("Gold"), XWText::Int(FMath::RoundToInt(BestPrice * Missing))));
			return true;
		}
		// 安抚物：缺的第一件（照打造挑料的顺序，普通档）
		EAttribute Want = EAttribute::Num;
		TArray<FItemHandle> Used;
		for (int32 Piece = 0; Piece < XWCrafting::GetRecipe(World, Def, EGearTier::Common).Appeasements; ++Piece)
		{
			const EAttribute A = XWEquipment::GetPieceAttribute(Def, Piece);
			bool bFound = false;
			for (FItemHandle H : Have)
			{
				if (Reserved.Contains(H) || Used.Contains(H)) { continue; }
				const FItemInstance* It = World.Items.Find(H);
				if (It && XWEquipment::GetLeadAttribute(It->DefId) == A && (int32)It->Tier == (int32)EAppeasementTier::Common) { Used.Add(H); bFound = true; break; }
			}
			if (!bFound) { Want = A; break; }
		}
		if (Want == EAttribute::Num) { return false; }
		float BestPrice = MAX_flt;
		for (FCityHandle Market : Markets)
		{
			TArray<FItemHandle> Listed;
			XWMarket::GetListed(World, Market, Listed);
			for (FItemHandle H : Listed)
			{
				const FItemInstance* It = World.Items.Find(H);
				const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (!ItemDef || ItemDef->Category != XWItems::GetAppeasementCategory() || (int32)It->Tier != (int32)EAppeasementTier::Common || XWEquipment::GetLeadAttribute(It->DefId) != Want) { continue; }
				if (Have.Contains(H)) { continue; }   // 本来就在国库里的
				const float Price = XWMarket::GetPrice(World, Market, H, Buyer);
				if (Price < 0.0f || Price >= BestPrice || Price * Times > Funds || !XWMarket::CheckBuy(World, Buyer, H, bCityFunds).bOk) { continue; }
				BestPrice = Price;
				C.Item = H;
			}
		}
		if (!C.Item.IsSet()) { return false; }
		Order(Out, C, XWText::Fmt(TEXT("Rule.Why.CraftBuyAppeasement"), TEXT("Item"), FText::FromString(Def.Name), TEXT("Piece"), FText::FromString(XWItems::Describe(World, C.Item)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(BestPrice))));
		return true;
	}

	/**
	 * 打造（e4）：观察层给了打造部件（有闲着的打造楼）才考虑；首都库没人穿的装备 ≥「装备存量上限」就不打。
	 * 解锁的装备里材料凑得齐（安抚物先扣掉给晋升留的；几件同一档、从高往低挑，无暇以上本国有人晋升要的留着，L8c6-6）、
	 * 出钱的人（城里自己出得起的人，否则国库）金币 ≥ 装备价 ×「项目留钱倍数」、过打造检查的，挑底值四维加值总和最高的（同分按装备表顺序）。奇珍：存量最多的
	 */
	void DecideCraft(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		XW_DIAG_SCOPE("DecideCraft");   // 性能取样（L9c 货物流通收拢）
		const XWModifiers::FGetCacheScope ModifierCache;   // 只出单子不改世界（性能）
		const FCraftParts& Parts = Obs.Craft;
		if (!Parts.bListed) { return; }
		const XWMarket::FListedCacheScope ListedCache;   // 这里只出单子、不改世界：挑出钱的人时每人每种装备都看集市，清单每城只算一次（性能，b50l 后加）
		const XWTastes::FNeedCacheScope NeedCache;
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
		// 库存上限按信徒数（L9c 货物流通收拢 G9，用户定）：本国信徒及以上的空槽（武器、防具）+ 信徒及以上人数 × 盈余比例；首都库没人穿的装备到这么多才不打
		{
			int32 Ranked = 0, Empty = 0;
			for (FPersonHandle H : Civ.People)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsMonster() || P->Rank < ESequenceRank::Believer) { continue; }
				++Ranked;
				Empty += (P->EquipSlots[(int32)EEquipSlot::Weapon].IsSet() ? 0 : 1) + (P->EquipSlots[(int32)EEquipSlot::Armor].IsSet() ? 0 : 1);
			}
			const int32 Cap = FMath::Max((int32)XWAIRules::GetThreshold(TEXT("EquipmentStockFloor")), Empty + FMath::CeilToInt(Ranked * XWAIRules::GetThreshold(TEXT("EquipmentStockSurplus"), &Civ)));   // 还没信徒时也留几件（凡人打仗也穿）
			if (Unworn >= Cap) { XWDiag::Count(TEXT("CraftSkipped"), TEXT("GearStockFull"), City.Civilization.Index); return; }
		}
		const TSet<FItemHandle> Reserved = ReservedForPromotion(World, City.Civilization, Stock, (int32)XWAIRules::GetThreshold(TEXT("CraftPromoteReserve")));   // 只给接下来要升的几个人留（L9c 信徒过半）
		FDistrictHandle District;
		XWProject::CanStart(World, Obs.City, Parts.Project, &District);
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));

		const FEquipmentDef* BestDef = nullptr;
		FCraftOrder BestOrder;
		float BestValue = -1.0f;
		// 长跑诊断 CraftSkipped（L9c 年龄链条一起加，用户定）：这座城有闲着的打造楼却没打成时，记各件装备里走得最远的那一关卡在哪
		int32 Deepest = 0;
		FName SkipWhy = TEXT("NoEquipment");
		auto Skip = [&Deepest, &SkipWhy](int32 Stage, FName Why) { if (Stage > Deepest) { Deepest = Stage; SkipWhy = Why; } };
		const FEquipmentDef* BlockedDef = nullptr;   // 最想打、卡在安抚物或战略资源上的那件：没打成就去集市买缺的（L9c 货不够 ②）
		FPersonHandle BlockedPatron;
		bool bBlockedStrategic = false;
		static const TCHAR* const CheckIds[] = { TEXT("Ok"), TEXT("UnknownEquipment"), TEXT("NotUnlocked"), TEXT("NoCraftBuilding"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("MixedTiers"),
			TEXT("WrongAppeasementKind"), TEXT("BadLuxury"), TEXT("NotEnoughLuxury"), TEXT("BadStrategic"), TEXT("NotEnoughStrategic"), TEXT("NoSmith") };
		static_assert(UE_ARRAY_COUNT(CheckIds) == (int32)ECraftCheck::Num, "ECraftCheck id table must change together with the enum");
		for (FName Id : Parts.Equipment)   // 装备表顺序
		{
			const FEquipmentDef* Def = XWEquipment::Find(Id);
			if (!Def) { continue; }
			float Value = 0.0f;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Value += Def->Bonus[A]; }
			if (Value <= BestValue) { continue; }
			// 谁出钱：城里有人自己出得起就他出（个人持有，L8c6-6），否则国库
			const FPersonHandle Patron = PickPatron(World, City, *Def, XWCrafting::GetGoldCost(Id), Value);   // 个人出钱的门槛是装备价，当场要买的料下面再加（L9c 货不够 ④，原来是装备价 × 留钱倍数）
			if (!Patron.IsSet() && XWHoldings::Get(World, FHolder::Treasury(Obs_Civ(World, Obs)), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) * Times) { Skip(1, TEXT("NoMoney")); continue; }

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
				const int32 Pieces = XWCrafting::GetRecipe(World, *Def, GetGearTierOf((EAppeasementTier)Tier)).Appeasements;   // 凡品减料（L9c 货物流通收拢 G8）
				for (int32 Piece = 0; Piece < Pieces && bOk; ++Piece)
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
			if (!bOk) { Skip(2, TEXT("NoAppeasement")); if (!BlockedDef) { BlockedDef = Def; BlockedPatron = Patron; bBlockedStrategic = false; } continue; }

			// 奇珍：存量最多的（同量按部件顺序；套 6g-1 删了）
			FName Lux;
			float LuxStock = -1.0f;
			for (FName L : Parts.Luxuries)
			{
				const float Have = Civ.GetStockpile(L);
				if (Have < XWCrafting::GetRecipe(World, *Def, XWCrafting::GetGearTier(World, Craft)).LuxuryUnits) { continue; }
				if (Lux.IsNone() || Have > LuxStock) { Lux = L; LuxStock = Have; }
			}
			if (Lux.IsNone()) { Skip(3, TEXT("NoLuxury")); continue; }
			Craft.Luxury = Lux;
			if (Craft.Patron.IsSet() && XWHoldings::Get(World, FHolder::OfPerson(Craft.Patron), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) + XWCrafting::GetPatronPurchaseCost(World, Obs.City, Craft))   // 料要照集市价买（L9c 交易第二轮）：买不起就国库出
			{
				Craft.Patron = FPersonHandle();
				if (XWHoldings::Get(World, FHolder::Treasury(Obs_Civ(World, Obs)), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) * Times) { Skip(4, TEXT("NoMoneyForMaterials")); continue; }
			}
			if (const ECraftCheck R = XWCrafting::Check(World, Obs.City, District, Craft); R != ECraftCheck::Ok)
			{
				Skip(5, FName(*(FString(TEXT("Check.")) + CheckIds[(int32)R])));
				if (R == ECraftCheck::NotEnoughStrategic && (!BlockedDef || !bBlockedStrategic)) { BlockedDef = Def; BlockedPatron = Craft.Patron; bBlockedStrategic = true; }
				continue;
			}
			BestDef = Def;
			BestOrder = Craft;
			BestValue = Value;
		}
		if (!BestDef)
		{
			XWDiag::Count(TEXT("CraftSkipped"), SkipWhy, City.Civilization.Index);
			if (BlockedDef && BuyForCraft(World, Obs, City.Civilization, Civ, *BlockedDef, BlockedPatron, bBlockedStrategic, Parts.Appeasements, Reserved, Out))
			{
				XWDiag::Count(TEXT("CraftBuy"), bBlockedStrategic ? TEXT("Strategic") : TEXT("Appeasement"), City.Civilization.Index);
			}
			return;
		}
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
			Add(TEXT("Projects"), [](FGovernorTreeContext& X) { DecideProjects(X.World, X.Obs, X.Civ, X.Out); }, TEXT("AITree.Governor.Projects"));
			Add(TEXT("TradeRoute"), [](FGovernorTreeContext& X) { DecideTradeRoute(X.World, X.Obs, X.City, X.Rand, X.Out); }, TEXT("AITree.Governor.TradeRoute"));
			Add(TEXT("Craft"), [](FGovernorTreeContext& X) { DecideCraft(X.World, X.Obs, X.City, X.Civ, X.Out); }, TEXT("AITree.Governor.Craft"));
			Add(TEXT("CityAttack"), [](FGovernorTreeContext& X)
			{
				if (const FXWCommand* Shot = PickCityAttack(X.World, X.Obs)) { Order(X.Out, *Shot, XWText::Str(TEXT("Rule.Why.CityShoots"))); }
			}, TEXT("AITree.Governor.CityAttack"));
		}
	};
	FGovernorLeaves GGovernorLeaves;

}

void DecideGovernor(const FXWWorld& World, const FCityObservation& Obs, FRandomStream& Rand, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip)
{
	const FCity* City = World.GetCities().Find(Obs.City);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!City || !Civ) { return; }
	// 跑城主那棵树（g3c，Content/XW/Data/AI/Governor.json）；摧毁不在这里（f5：规则从来不下）
	FGovernorTreeContext Context{ World, Obs, *City, *Civ, Rand, OutOrders, {} };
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
		Request.CostParams = XWMovement::GetMovementParamsFor(World, Handle);
		Request.IsBlocked.BindLambda([&World, Knowledge, Handle, Goal, Start = P.TileIndex](int32 Tile)
		{
			if (Tile != Goal && XWCityDefense::IsCityCenter(World, Tile)) { return true; }
			if (!Knowledge->IsExplored(Tile)) { return true; }
			if (!XWDiplomacy::MayEnterTerritory(World, Handle, Tile)) { return true; }
			return Tile != Start && !(Tile == Goal && XWCityDefense::IsCityCenter(World, Tile)) && !XWMovement::CanStandAt(World, Handle, Tile);   // 现在站不进去的格（被占）绕开；目标是城中心时是去进城，不看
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
	bool TryFight(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, bool& bOutAttacked);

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
		FPersonJob* Job = World.Errands.Walks.Find(C.Handle);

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
		if (Job && Job->Kind == EPersonJobKind::Return) { ReturnHome(World, C.Handle, P, Obs, XWText::Str(TEXT("Rule.Why.Recalled")), C.Out); return true; }   // 召回的不打，接着撤（L9c 第 11 行界面）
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
		if (Job) { World.Errands.Walks.Remove(C.Handle); ++C.Stats.Retreated; }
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
		FPersonJob* Job = World.Errands.Walks.Find(Handle);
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
		case EPersonJobKind::Return:    ReturnHome(World, Handle, P, Obs, XWText::Str(TEXT("Rule.Why.Recalled")), Out); bHandled = true; break;   // 召回：一路回城（L9c 第 11 行界面）
		default: break;   // 其余工作 d3 起逐种加
		}
		if (bHandled) { return true; }
		World.Errands.Walks.Remove(Handle);   // 做完或做不了：放下工作回城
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

	/** 寻访邻国（2.0 落地 B8-4）：探路的工作 Id 是这个时，TargetCity 是要找的那一国离首都最近的城（只当方向用，路照样只走见过的格） */
	const FName SeekNeighborJobId(TEXT("SeekNeighbor"));

	/** 自动探索这一回合：目标还是边缘就接着走；否则从近到远挑一个走得到的边缘（断崖上的高台走不上去就换下一个）；一个都走不到就停。
	 *  寻访邻国：认识了就收工；边缘按离那座城的远近挑（近的先） */
	bool DoScout(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd)
	{
		const FCity* Seek = Job.Id == SeekNeighborJobId ? World.GetCities().Find(Job.TargetCity) : nullptr;
		if (Job.Id == SeekNeighborJobId && (!Seek || XWDiplomacy::Knows(World, P.Civilization, Seek->Civilization))) { OutWhyEnd.Set(TEXT("MetNeighbor")); return false; }
		if (P.MovementLeft <= 0.0f) { return true; }
		const FCivilizationKnowledge* Known = World.GetKnowledge(P.Civilization);
		if (!Known) { OutWhyEnd.Set(TEXT("NoKnowledge")); return false; }
		const FString Why = XWText::Str(Seek ? TEXT("Rule.Why.SeekNeighbor") : TEXT("Rule.Why.AutoScout"));
		if (Seek && Known->IsExplored(Seek->CenterTile) && MoveToward(World, Handle, P, Obs, Seek->CenterTile, Why, Out)) { return true; }
		if (Job.TargetTile != P.TileIndex && IsScoutFrontier(World, *Known, Job.TargetTile)
			&& MoveToward(World, Handle, P, Obs, Job.TargetTile, Why, Out)) { return true; }
		TArray<int32> Candidates = ScoutCandidates(World, P, P.TileIndex);
		if (Seek) { Algo::StableSortBy(Candidates, [&World, Seek](int32 T) { return World.GetGrid().GetDistance(T, Seek->CenterTile); }); }
		for (int32 Tile : Candidates)
		{
			if (MoveToward(World, Handle, P, Obs, Tile, Why, Out)) { Job.TargetTile = Tile; return true; }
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
		FPersonJob* Job = World.Errands.Walks.Find(Handle);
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
		World.Errands.Walks.Remove(Handle);
		++Stats.JobEnds.FindOrAdd(FString::Printf(TEXT("Delegated %s: %s"), GetPersonJobKindId(Kind), *WhyEnd.Code));
		UE_LOG(LogXWCore, Log, TEXT("[XW.Rules] %s delegated job %s stopped: %s"), *P.Name, GetPersonJobKindId(Kind), *WhyEnd.Code);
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
		if (World.GetMap().IsArenaTile(P.TileIndex)) { return; }   // 在隐藏带子里打神迹的人：打仗由战斗区域管，打完由探索放回去（2.0 落地 B8c / B2-7）
		if (const FErrand* E = XWErrands::FindActiveOf(World, Handle))   // 正在办差事的人不调走，办完才有新安排（L2a-5b；修改良的人离开那一格就放弃）
		{
			const FErrandKindDef* Kind = XWErrands::FindKind(E->Kind);
			if (!Kind || !Kind->bWalks || E->Kind == TEXT("Assassinate") || E->Kind == TEXT("Relocate") || E->Kind == TEXT("Adrift")) { return; }   // 传教、出征的差事由外派工作带着走（L3b-6）；刺客由刺杀带着走（L7b）；搬家由搬家自己带着走（2.0 落地 B5-7）
			if (E->Kind == TEXT("Explore")) { World.Errands.Walks.Remove(Handle); return; }   // 探索的队由探索带着走、按章推进（L5d）：派他去的那份工作到此为止
		}
		FPersonTreeContext Context{ World, Handle, P, Stats, Out, {} };
		XWAITree::Run(EAITreeKind::Person, &Context);
	}

	/** 普通人下一条令：来源记「规则」，记统计；返回成没成。被拒的按「指令.拒绝码」记进长跑诊断 `RuleRejected`（L9c 信徒过半 b50f） */
	bool IssueOne(FXWWorld& World, FRuleStats& Stats, FXWCommand Order)
	{
		Order.Source = ECommandSource::Rule;
		bool bCapture = false;   // 挨着交战国城防空了的城，「进城」就是占城（f5）
		if (Order.Verb == ECommandVerb::EnterCity) { XWMovement::CanEnterCity(World, Order.Issuer, nullptr, &bCapture); }
		const FCommandResult R = XWCommand::Issue(World, Order);
		++Stats.Issued;
		if (R.bOk) { ++Stats.Succeeded; }
		else
		{
			const FPerson* Issuer = World.GetEntities().FindPerson(Order.Issuer);
			XWDiag::Count(TEXT("RuleRejected"), FName(*FString::Printf(TEXT("%s.%s"), GetCommandVerbId(Order.Verb), R.Code.IsEmpty() ? TEXT("Unknown") : *R.Code)), Issuer ? Issuer->Civilization.Index : INDEX_NONE);
		}
		if (Stats.ByVerb.IsValidIndex((int32)Order.Verb)) { ++Stats.ByVerb[(int32)Order.Verb]; }
		if (R.bOk && Order.Verb == ECommandVerb::EnterCity) { ++(bCapture ? Stats.Captures : Stats.Returned); }
		return R.bOk;
	}

	/** 别人的工作已经占了哪些目标格（同一格不派两个人） */
	TSet<int32> TakenTargets(const FXWWorld& World, FPersonHandle Except)
	{
		TSet<int32> Taken;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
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
		switch (Kind)   // L9c 派遣树：派出城的外派工作都记一桩差事（用户定）；建改良到了那一格开 TileWork，探宝、闯神迹到了探索点由探索开它自己的「探索」差事（这里再开会占住队长、进不去）
		{
		case EPersonJobKind::Preach:     return TEXT("Preach");
		case EPersonJobKind::Expedition: return TEXT("Expedition");
		case EPersonJobKind::FoundCity:  return TEXT("FoundCity");
		case EPersonJobKind::Rescue:     return TEXT("Rescue");
		case EPersonJobKind::Garrison:   return TEXT("Garrison");
		case EPersonJobKind::Scout:      return TEXT("Scout");
		default:                         return NAME_None;
		}
	}

	/**
	 * 「在路上」差事（2.0 落地 B5-5，主会话定）：外派工作里自己没有差事的几种——建改良、探查藏宝点、闯神迹在路上那一段，召回——
	 * 派出时开一桩 `Travel`（Goal = 去做什么，目标 = 去哪），到了地方开正式那一桩时自动收尾（差事账里城里的岗位那一套），召回进了城收尾。
	 * 让差事账看得到每个实际占着做事的人；走路的打算是差事账里的一段 `Errands.Walks`（2.0 落地 B8c）
	 */
	const FName TravelKind(TEXT("Travel"));

	bool NeedsTravelErrand(EPersonJobKind Kind)
	{
		return Kind == EPersonJobKind::Improve || Kind == EPersonJobKind::Explore || Kind == EPersonJobKind::Trial || Kind == EPersonJobKind::Return;
	}

	void EnsureTravelErrand(FXWWorld& World, FPersonHandle Who, const FPersonJob& Job)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P || !NeedsTravelErrand(Job.Kind) || XWErrands::FindActiveOf(World, Who) || XWErrands::FindOngoingOf(World, Who)) { return; }
		FErrandOrder Order;
		Order.Kind = TravelKind;
		Order.Issuer = FNetNode::Of(World.GetRulerOf(P->Civilization));
		Order.Beneficiary = FHolder::Treasury(P->Civilization);
		Order.Leader = Who;
		Order.Target = Job.TargetCity.IsSet() ? FNetNode::Of(Job.TargetCity) : Job.Kind == EPersonJobKind::Return ? FNetNode::Of(Job.Home) : FNetNode();
		Order.TargetTile = Job.TargetTile;
		Order.Goal = FName(GetPersonJobKindId(Job.Kind));   // 去做什么
		XWErrands::Start(World, Order);
	}

	/** 派出去传教、出征时开一桩差事：差事记期限、进展、结果，走路还是这里的外派工作带着（L3b-6） */
	void StartJobErrand(FXWWorld& World, FPersonHandle Who, const FPersonJob& Job)
	{
		EnsureTravelErrand(World, Who, Job);   // 建改良、探查、闯神迹、召回：先记「在路上」
		const FName Kind = JobErrandKind(Job.Kind);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (const FErrand* Old = XWErrands::FindOngoingOf(World, Who); Old && Old->Kind != Kind && (Old->Kind == TEXT("Garrison") || Old->Kind == TEXT("Scout")))
		{
			XWErrands::Finish(World, Old->Id, true);   // 换了外派工作（驻守、侦察换成别的）：旧的那桩收尾（一人一事，2.0 落地 B5-5）
		}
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
		const FMovementCostParams Walk = XWMovement::GetMovementParamsFor(World, Who);
		const FXWCommand* Best = nullptr;
		int32 BestDist = MAX_int32;
		// 没有目标格（寻访邻国只给了要找的那座城，路边走边找）：出城就行，挑第一格。
		// 原来拿 INDEX_NONE 去量距离会炸；机构的寻访邻国一直没人研到、走不到这里，数值统一调第一组修了文化树干以后才走到
		const bool bNoTarget = !World.GetGrid().IsValidIndex(TargetTile);
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::LeaveCity || !World.GetGrid().IsValidIndex(C.Tile)) { continue; }
			if (bNoTarget) { OutLeave = C; return true; }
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

	/** 一直做下去的外派工作（驻守、自动探索）：派遣一来先撂下（L9c 派遣树，用户定） */
	bool IsOngoingJob(EPersonJobKind Kind) { return Kind == EPersonJobKind::Garrison || Kind == EPersonJobKind::Scout || Kind == EPersonJobKind::Return; }   // 召回路上再派遣：照新的走

	/** 撂下一直做的活：驻守、自动探索的工作放下；当着专家的先离岗（L9c 派遣树） */
	void DropOngoingWork(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who)
	{
		if (const FErrand* E = XWErrands::FindOngoingOf(World, Who)) { XWErrands::Finish(World, E->Id, true); }   // 一直做的那一桩差事收尾
		if (const FPersonJob* Job = World.Errands.Walks.Find(Who); Job && IsOngoingJob(Job->Kind)) { World.Errands.Walks.Remove(Who); }
		if (const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(Who); Post.IsSet())   // 在楼里工作的先出来（2.0 落地 B5：离岗指令删了）
		{
			World.GetDistricts().RemoveSpecialist(Post, Who, World.GetEntities());
		}
	}

	/** 派一个人出城做这份工作（不过敕令）：成了就记上工作 */
	bool SendOutNow(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who, const FPersonJob& Job, const FString& Why)
	{
		FXWCommand C;
		if (!FindExit(World, Who, Job.TargetTile, C)) { return false; }
		C.Reason = Why;
		if (!IssueOne(World, Stats, C)) { return false; }
		World.Errands.Walks.Add(Who, Job);
		StartJobErrand(World, Who, Job);   // 传教、出征是一桩差事（第一版落地 L3b-6，用户定乙）
		++Stats.Dispatched;
		return true;
	}

	// ---- 派遣（第一版落地 L8c6-1 起；L9c 派遣树 P5：首都的人也下派遣）：王下派遣（过听令） ----

	struct FSendEdictDef { EPersonJobKind Kind; const TCHAR* Edict; };
	const FSendEdictDef SendEdictDefs[] = {
		{ EPersonJobKind::FoundCity, TEXT("SendFoundCity") }, { EPersonJobKind::Explore, TEXT("SendExplore") }, { EPersonJobKind::Preach, TEXT("Preach") },
		{ EPersonJobKind::Trial, TEXT("SendTrial") }, { EPersonJobKind::Rescue, TEXT("SendRescue") }, { EPersonJobKind::Expedition, TEXT("SendExpedition") },
		{ EPersonJobKind::Improve, TEXT("SendImprove") }, { EPersonJobKind::Garrison, TEXT("SendGarrison") }, { EPersonJobKind::Scout, TEXT("SendScout") },   // L9c 派遣树：让人做事的都进派遣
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

	/** 这个人派出去要不要王下派遣：有王、不是王本人（L9c 派遣树 P5，用户定丙：首都的人也下派遣、过听令）；
	 *  律令之前只有开国者、没有王（下不了敕令），照旧直接派 */
	bool NeedsSendEdict(const FXWWorld& World, FPersonHandle Who, EPersonJobKind Kind)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P || !P->Civilization.IsSet() || SendEdictOf(Kind).IsNone()) { return false; }
		const FPersonHandle King = XWGovernor::GetMonarch(World, P->Civilization);
		return King.IsSet() && King != Who && World.GetEntities().FindPerson(King);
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
			if (Job.TargetTile == INDEX_NONE && Job.Kind == EPersonJobKind::Preach)   // 只给了城（玩家下的传教）：站到城边能站的一格（L9c 派遣树：原来敕令传教在差事里排）
			{
				const FCity* City = World.GetCities().Find(C.TargetCity);
				const FPerson* P = World.GetEntities().FindPerson(OutTeam[I]);
				TArray<int32> Ring;
				if (City) { World.GetGrid().GetRing(City->CenterTile, 1, Ring); }
				for (int32 T : Ring) { if (P && (XWMovement::CanStandAt(World, OutTeam[I], T) || T == P->TileIndex)) { Job.TargetTile = T; break; } }
			}
			Job.Id = C.Ids.Num() > 0 ? C.Ids[0] : NAME_None;
			Job.SinceTurn = World.GetCurrentTurn();
		}
	}

	/** 他手上的工作挡不挡这次派遣：没有、或是一直做的都不挡 */
	bool JobBlocksSend(const FXWWorld& World, FPersonHandle Who)
	{
		const FPersonJob* Job = World.Errands.Walks.Find(Who);
		return Job && !IsOngoingJob(Job->Kind);
	}

	/** 已经在城外（驻守路上、自动探索中）：不用出城，直接换成这份工作 */
	bool IsOutside(const FXWWorld& World, FPersonHandle Who)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		return P && P->IsOnMap() && !World.GetCities().GetCityOf(Who).IsSet();
	}

	/** 改良这类在城里管的派遣由谁经手（两个入口梳理 T5；改良归城主是 D7-2 第七节，起草人推断照城主空缺的规则走）：
	 *  城主在任且不是王 → 城主；城主是王本人或空缺 → 机构代管（CityStandIn）；别的派遣不在这里填 */
	FPersonHandle CityHandlerFor(const FXWWorld& World, const FPersonJob& Job)
	{
		if (Job.Kind != EPersonJobKind::Improve) { return FPersonHandle(); }
		const FCity* City = World.GetCities().Find(Job.Home);
		if (!City || !City->Civilization.IsSet()) { return FPersonHandle(); }
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
		if (Governor.IsSet() && XWGovernor::IsGovernorPresent(Job.Home, World) && Governor != World.GetRulerOf(City->Civilization)) { return Governor; }
		return CityStandIn(World, City->Civilization);
	}

	bool CheckSendEdict(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		TArray<FPersonHandle> Team;
		TArray<FPersonJob> Jobs;
		SendTeamOf(World, C, Team, Jobs);
		for (int32 I = 0; I < Team.Num(); ++I)
		{
			FXWCommand Leave;
			if (Jobs[I].Kind == EPersonJobKind::Num || JobBlocksSend(World, Team[I]) || (!IsOutside(World, Team[I]) && !FindExit(World, Team[I], Jobs[I].TargetTile, Leave)))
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
		for (FPersonJob& J : Jobs) { J.Delegate = C.Delegate; }   // 经手人跟着这一趟走（第 188 问甲）
		for (int32 I = 0; I < Team.Num(); ++I)
		{
			DropOngoingWork(World, Stats, Team[I]);   // 先撂下手头一直做的活（L9c 派遣树）
			const bool bOk = IsOutside(World, Team[I]) ? (World.Errands.Walks.Add(Team[I], Jobs[I]), StartJobErrand(World, Team[I], Jobs[I]), ++Stats.Dispatched, true) : SendOutNow(World, Stats, Team[I], Jobs[I], C.Reason);
			if (I == 0) { bLead = bOk; }
		}
		return bLead;
	}

	/** 城里的岗位（L9c 派遣树）：派遣「耕地」「专家岗」就是替他下原来的个人指令（耕这一格 / 当专家），来源记规则 */
	FXWCommand PostOrderOf(const FXWCommand& C)
	{
		FXWCommand O;
		O.Verb = ECommandVerb::WorkTile;   // 进楼、耕地都是「在这一格工作」（2.0 落地 B5）
		O.Issuer = C.Actor;
		O.Source = ECommandSource::Rule;
		O.Tile = C.Tiles.Num() > 0 ? C.Tiles[0] : C.Tile;
		O.City = C.TargetCity.IsSet() ? C.TargetCity : C.City;
		O.Reason = C.Reason;
		return O;
	}

	bool CheckPostEdict(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		const FCommandResult R = XWCommand::Check(World, PostOrderOf(C));
		if (!R.bOk) { OutFail = R; return false; }
		return true;
	}

	bool RunPostEdict(FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Actor);
		if (!P) { return false; }
		FRuleStats& Stats = World.RuleStats.FindOrAdd(P->Civilization);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
		DropOngoingWork(World, Stats, C.Actor);
		const FXWCommand O = PostOrderOf(C);
		if (!XWCommand::Issue(World, O).bOk) { return false; }
		FErrandOrder Order;   // 记一桩一直做的差事（L9c 派遣树，用户定每种派遣都记账）
		Order.Kind = FName(TEXT("Farm"));   // 去格上工作：地或楼都记这一种（内容审核第 8 批，用户 11-12 定乙）
		Order.Issuer = FNetNode::Of(C.Issuer);
		Order.Beneficiary = FHolder::Treasury(P->Civilization);
		Order.Leader = C.Actor;
		Order.Target = O.City.IsSet() ? FNetNode::Of(O.City) : FNetNode::Of(World.GetCities().GetCityOf(C.Actor));
		Order.TargetTile = O.Tile;
		XWErrands::Start(World, Order);
		return true;
	}

	/** 召回（L9c 第 11 行界面，用户定：给玩家打断派遣，AI 不用）：对象是本国在外面、或手上有外派工作 / 差事的人 */
	bool CheckRecall(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Target);
		const FPerson* King = World.GetEntities().FindPerson(C.Issuer);
		const bool bHasWork = World.Errands.Walks.Contains(C.Target) || XWErrands::FindActiveOf(World, C.Target) || XWErrands::FindOngoingOf(World, C.Target);
		if (!P || !King || P->Civilization != King->Civilization || P->bProtagonist || (!bHasWork && !P->IsOnMap()))
		{
			OutFail.bOk = false;
			OutFail.Code = TEXT("NothingToRecall");
			OutFail.Text = XWText::Str(TEXT("Command.EdictNothingToRecall"));
			return false;
		}
		return true;
	}

	bool RunRecall(FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Target);
		if (!P) { return false; }
		if (const FErrand* E = XWErrands::FindActiveOf(World, C.Target)) { XWErrands::Abandon(World, E->Id); }   // 差事作罢
		if (const FErrand* E = XWErrands::FindOngoingOf(World, C.Target)) { XWErrands::Finish(World, E->Id, true); }   // 一直做的收尾
		World.Errands.Walks.Remove(C.Target);
		if (!P->IsOnMap()) { return true; }   // 在城里：撤下手头的活就完了
		FPersonJob Job;
		Job.Kind = EPersonJobKind::Return;
		Job.Home = P->FromCity;
		Job.SinceTurn = World.GetCurrentTurn();
		World.Errands.Walks.Add(C.Target, Job);
		EnsureTravelErrand(World, C.Target, Job);   // 召回也记「在路上」，进了城收尾（B5-5）
		return true;
	}

	struct FRegisterSendEdicts
	{
		FRegisterSendEdicts()
		{
			XWEdicts::FEdictDispatch D;
			D.Check = &CheckSendEdict;
			D.Run = &RunSendEdict;
			for (const FSendEdictDef& Def : SendEdictDefs) { XWEdicts::SetDispatch(Def.Edict, D); }
			XWEdicts::FEdictDispatch Post;
			Post.Check = &CheckPostEdict;
			Post.Run = &RunPostEdict;
			XWEdicts::SetDispatch(TEXT("AssignTile"), Post);
			XWEdicts::FEdictDispatch Recall;
			Recall.Check = &CheckRecall;
			Recall.Run = &RunRecall;
			XWEdicts::SetDispatch(TEXT("Recall"), Recall);
		}
	} GRegisterSendEdicts;

	/** 派人的上下文（两个入口梳理 T1、T3）：经手的主事、只列候选不派（谕令单、单独一格先数一遍）、这一趟最多派几队、派成了几队 */
	struct FSendContext
	{
		FPersonHandle Delegate;
		TArray<XWRules::FExpandCandidate>* Collect = nullptr;
		int32 Budget = -1;
		int32 Sent = 0;
	};
	FSendContext& SendContext() { static FSendContext C; return C; }
	/** 开拓类那几片（探查、探索点、探路、建城、出征、闯神迹、从城里派人救人）只在机构职守、别国的单独一格、列候选时跑（T1）；派人树本身不再以王的名义下 */
	bool& DutyRunning() { static bool b = false; return b; }
	bool& SlotRunning() { static bool b = false; return b; }
	bool LeftToDuty(const FXWWorld& World, FCivilizationHandle Civ) { (void)World; (void)Civ; return !DutyRunning() && !SlotRunning() && !SendContext().Collect; }

	/**
	 * 派一队人出城做这份工作（Team[0] 领头）：王本人直接走；别的人王下一道派遣（L9c 起首都的人也是）（领头的人听令）。
	 * 机构职守派的记经手人（T3，不替王答讨价还价）；列候选时只记下不派。返回领头的派没派成
	 */
	bool SendTeamNow(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why);
	FPersonHandle CityHandlerFor(const FXWWorld& World, const FPersonJob& Job);
	bool SendTeam(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why)
	{
		if (Team.Num() == 0 || Jobs.Num() != Team.Num()) { return false; }
		FSendContext& Ctx = SendContext();
		if (Ctx.Collect)   // 只列候选（T1）：记下这一队，不派
		{
			XWRules::FExpandCandidate& X = Ctx.Collect->AddDefaulted_GetRef();
			X.Edict = SendEdictOf(Jobs[0].Kind);
			X.Team = Team;
			for (const FPersonJob& J : Jobs) { X.Tiles.Add(J.TargetTile); }
			X.Home = Jobs[0].Home;
			X.TargetCity = Jobs[0].TargetCity;
			X.Id = Jobs[0].Id;
			X.Why = Why;
			return true;
		}
		if (Ctx.Budget == 0) { return false; }
		const bool bOk = SendTeamNow(World, Stats, Team, Jobs, Why);
		if (bOk) { ++Ctx.Sent; if (Ctx.Budget > 0) { --Ctx.Budget; } }
		return bOk;
	}

	bool SendTeamNow(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why)
	{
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
		E.Delegate = SendContext().Delegate.IsSet() ? SendContext().Delegate : CityHandlerFor(World, Jobs[0]);   // 经手人（T3）；改良由城主经手（T5，推断）
		if (!E.Delegate.IsSet() && World.IsPlayerControlled(P->Civilization) && Jobs[0].Kind == EPersonJobKind::Improve) { return false; }   // 犹格之国的城没人经手：今年不派（第 174 问甲）
		FCommandResult R = XWAIDecisions::IssueAsKing(World, E);   // 讨价还价不再替玩家答（T8）：机构代下的按拖延算，王亲自下的进谕令单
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
			if ((Tile != To && XWCityDefense::IsCityCenter(World, Tile)) || !Knowledge.IsExplored(Tile)) { return true; }
			return Walker.IsSet() && !XWDiplomacy::MayEnterTerritory(World, Walker, Tile);
		});
		return Pathfinder.FindPath(Request).bSuccess;
	}

	/** 本文明的人一般怎么走：世界通用参数 + 点没点亮航海、攀岩，各神的地形特色 */
	FMovementCostParams CivWalkParams(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		FMovementCostParams Walk = XWMovement::GetBaseMovementParams(World);   // 路按世界时代（内容审核第 9 批）
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return Walk; }
		Walk.bAbyssEnterable = true;   // 寻路不避开吞舟渊（用户 11-12 定 D 乙）
		Walk.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"), Civ->Progress, World.GetTrees());
		Walk.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ->Progress, World.GetTrees());   // 攀岩（L2a-3）
		XWHomeTerrain::FillMovement(World, CivHandle, Walk);   // 各神的地形特色（2.0 落地 B2-12）：克苏鲁的海、哈斯塔的山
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
		// 人得站得上去才建得了（渔船在海岸、湖泊：没点亮航海就到不了）
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
		// 出城是直接站到城周围一格，再从那里走：所以「走得到」= 从城周围某一格走得到（城中心不能穿过，周围的格可能在别的台子上）
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(City.CenterTile, Ring);
		Ring.RemoveAll([&World, &Walk](int32 T) { return !XWMovement::IsStandable(World.GetMap(), T, Walk); });
		const FCityHandle CityHandle = World.GetCities().GetTileOwner(City.CenterTile);
		const bool bFloodRisk = XWDisasters::IsEligible(World, CityHandle, EDisasterKind::Flood);   // 减灾的改良估分（2.0 落地 B5-10）
		const bool bDroughtRisk = XWDisasters::IsEligible(World, CityHandle, EDisasterKind::Drought);
		const bool bFireRisk = XWDisasters::IsEligible(World, CityHandle, EDisasterKind::Fire);   // 会烧的城：林场的防火（2.0 落地 B8b）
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
				const FYields AfterYields = FYieldTable::GetPlaceholder().ComputeTileYields(After, &Civ->Progress);
				const float Gain = XWAIRules::WeightedYield(AfterYields, Civ) - Before;
				const bool bWorked = Worked.Contains(Tile);
				float Score = Gain * (bWorked ? WorkedBonus : 1.0f);
				if (const FResourceDefinition* Res = Seen.Resource.IsValid() ? XWResources::Find(Seen.Resource) : nullptr;   // 开战略资源、奇珍：进的是存量不是产出，另加分（L9c 货物流通收拢：b50l 各国领土里的战略资源格大多没开，打造卡在战略资源）
					Res && (Res->Class == EResourceClass::Strategic || Res->Class == EResourceClass::Luxury) && Def.Improves(Res->Name) && XWResources::IsVisibleTo(*Res, &Civ->Progress))
				{
					Score += XWAIRules::GetThreshold(Res->Class == EResourceClass::Strategic ? TEXT("ImproveStrategicBonus") : TEXT("ImproveLuxuryBonus"));
				}
				for (const FModifierEntry& M : Def.Mitigation)   // 减灾的改良（堤坝、水渠，2.0 落地 B5-10）：这城会闹这种灾、这一格还没被护着才加分
				{
					const bool bRisk = M.Effect == TEXT("FloodGuard") ? bFloodRisk : M.Effect == TEXT("DroughtGuard") ? bDroughtRisk : M.Effect == TEXT("FireSpreadBlock") ? bFireRisk : false;
					if (bRisk && !XWDisasters::IsGuarded(World, Tile, M.Effect)) { Score += XWAIRules::GetThreshold(TEXT("MitigationBonus"), Civ); break; }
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

	/** 他的主神爱不爱这种关系变化（神 → 兴趣「所爱」；L9c 神性与理性：求注视的人照这个去做事） */
	bool GazeGodLoves(const FXWWorld& World, FPersonHandle H, const TCHAR* Change)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const int32 I = XWInterests::Find(Change);
		return P && P->MainGod.IsSet() && I != INDEX_NONE && XWNetwork::Get(World, FNetNode::Of(P->MainGod), TEXT("Desire"), FNetNode::OfInterest(I)) > 0.0f;
	}

	/**
	 * 主教候选（L9c 神性与理性，用户定排岗）：司祭、理性容量 + 身上凝固的理性够主教门槛、体内神性还没到——在修行岗、圣地当专家凝聚最快
	 */
	bool IsBishopCandidate(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->Rank != ESequenceRank::Priest) { return false; }
		const float Thr = GetDivinityThreshold(ESequenceRank::Bishop);
		float Stored = 0.0f;
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, H, Held);
		for (FItemHandle I : Held) { if (const FItemInstance* It = World.Items.Find(I)) { Stored += It->StoredReason; } }
		return P->ReasonCapacity + Stored >= Thr && P->GetHeldDivinity() < Thr;
	}

	/** 这个人做这类工作的倾向倍数（个人目标；教派的教义倾向 2026-11-08 删，D2-6） */
	float JobLean(const FXWWorld& World, FPersonHandle H, EPersonJobKind Kind)
	{
		float Lean = 1.0f;
		const FName Goal = XWAIDecisions::GetGoal(World, H);   // 个人目标（L8c6-7，题 3 甲）：求知的先去探索、闯神迹，敬神的先去传教
		if ((Goal == TEXT("AimKnowledge") && (Kind == EPersonJobKind::Explore || Kind == EPersonJobKind::Trial)) || (Goal == TEXT("AimFaith") && Kind == EPersonJobKind::Preach))
		{
			Lean *= XWAIRules::GetThreshold(TEXT("GoalJobLean"));
		}
		else if (Goal == TEXT("AimGaze") && Kind == EPersonJobKind::Preach && GazeGodLoves(World, H, TEXT("Change.Faith")))   // 求注视：主神爱「信仰传开」的先去传教（L9c 神性与理性）
		{
			Lean *= XWAIRules::GetThreshold(TEXT("GoalJobLean"));
		}
		return Lean;
	}

	/** 派谁出城：「耕作的那格产出最低」的市民，没分到格的优先；城主和王不派（用户 2026-10-04 定甲）；驻军不够时不派驻守要留的人（1e-2c-2）；教义倾向这类工作的人更先派（5j） */
	/** 派得出去的人（派遣的承办人要的，L9c 派遣树）：不是主角、成年、手上没有差事在办（人不能分身） */
	bool IsSendable(const FXWWorld& World, FPersonHandle H, const FPerson& P)
	{
		return !P.bProtagonist && !XWCommand::IsGranted(World, H) && XWLifeStage::IsAdult(P) && !XWErrands::IsBusy(World, H);   // 神授的人归玩家（L9c 神授）
	}

	/** 在办不走路的差事（地块经营、历练……）：DecidePerson 不调走他，派了别的工作也不动 */
	bool IsStuckOnErrand(const FXWWorld& World, FPersonHandle H)
	{
		const FErrand* E = XWErrands::FindActiveOf(World, H);
		const FErrandKindDef* Kind = E ? XWErrands::FindKind(E->Kind) : nullptr;
		return E && !(Kind && Kind->bWalks);
	}

	FPersonHandle PickWorker(const FXWWorld& World, const FCity& City, const FCivilization& Civ, FPersonHandle King, EPersonJobKind Kind)
	{
		FPersonHandle Pick;
		float PickValue = TNumericLimits<float>::Max();
		const FCityGarrison Garrison = City.Citizens.Num() > 0 ? XWLoyalty::GetGarrison(World.GetCities().GetCityOf(City.Citizens[0]), World) : FCityGarrison();
		const float GarrisonNeed = XWAIRules::GetThreshold(TEXT("GarrisonStrengthPerLeaning")) * (float)Garrison.Leaning;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, City) || H == King) { continue; }   // 未成年不出城（2c）；在办差事的不派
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
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks) { if (J.Value.Home == CityHandle) { ++Out; } }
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
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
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
		if (LeftToDuty(World, CivHandle)) { return; }   // 职守「建城」或别国的单独一格才派（两个入口梳理 T1、T2）
		int32 Settlers = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (P && P->Civilization == CivHandle && J.Value.Kind == EPersonJobKind::FoundCity) { ++Settlers; }
		}
		if (Settlers >= (int32)XWAIRules::GetThreshold(TEXT("MaxSettlers"), Civ)) { return; }
		if (XWRelocation::CivHasRoom(World, CivHandle)) { return; }   // 本国还有城能接人：人先搬过去，都满了才建新城（2.0 落地 B5-7）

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

		FPersonHandle Pick = PickWorker(World, *From, *Civ, XWGovernor::GetMonarch(World, CivHandle), EPersonJobKind::FoundCity);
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
		const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			int32 Builders = 0;
			for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
			{
				if (J.Value.Home == CityHandle && J.Value.Kind == EPersonJobKind::Improve) { ++Builders; }
			}
			if (DispatchRoom(World, CityHandle, *City) <= 0 || Builders >= BuilderCap) { continue; }

			const FImproveTarget Target = FindImproveTarget(World, CivHandle, *City, TakenTargets(World, FPersonHandle()));
			if (Target.Tile == INDEX_NONE || Target.Score < MinGain) { continue; }
			if (XWHoldings::Get(World, FHolder::OfCity(Target.Tile != INDEX_NONE ? World.GetCities().GetTileOwner(Target.Tile) : CityHandle), EYieldType::Gold) < XWImprove::GetGoldCost(World, Target.Id)) { continue; }   // 那一格所属的城的库不够修这一档就不派（L2a-5b 按档，L4-1 改城库）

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
		/** 神话叶子保底投的那一处：先去挖（数值统一调 11-13：大国压着十几张图，按远近排会一等几十年） */
		bool bGift = false;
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
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
		for (const FLeafSite& Site : World.Exploration.Leaves)   // 生成序：确定
		{
			if (!Site.Map.IsSet() || !IsMapOf(World, Site.Map, CivHandle) || Taken.Contains(Site.Tile) || !Knowledge->IsExplored(Site.Tile)) { continue; }
			if (Site.Explorer.IsSet() && Site.Explorer != Walker && World.GetEntities().FindPerson(Site.Explorer)) { continue; }
			const int32 Distance = World.GetGrid().GetDistance(Origin, Site.Tile);
			if (Distance > Range || !XWMovement::IsStandable(World.GetMap(), Site.Tile, Walk)) { continue; }
			if (World.GetOccupancy().GetPeopleAt(Site.Tile).ContainsByPredicate([Walker](FPersonHandle H) { return H != Walker; })) { continue; }   // 有别人站着：站不进去
			if (Threats.ContainsByPredicate([&World, &Site, SafeDistance](int32 T) { return World.GetGrid().GetDistance(T, Site.Tile) <= SafeDistance; })) { continue; }
			Candidates.Add({ Site.Tile, Site.Map, Distance, !Site.GiftPathway.IsNone() });
		}
		Algo::StableSortBy(Candidates, [](const FExploreChoice& C) { return C.Distance; });
		Algo::StableSortBy(Candidates, [](const FExploreChoice& C) { return C.bGift ? 0 : 1; });   // 保底那一处排最前，其余照远近（数值统一调 11-13）
		return Candidates;
	}

	/** 从 Starts 里任一格走不走得到（带上本人：不进不让进的领土） */
	bool ReachableFrom(const FXWWorld& World, FCivilizationHandle CivHandle, const TArray<int32>& Starts, int32 Tile, FPersonHandle Walker)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return false; }
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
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
	/** 内容审核第 4 批：玩家国的传教、探索由办这件事的人（指派专人或机构主事）每年派，派人树那一片不再替他派；别国照旧 */

	void DispatchExplorers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		if (LeftToDuty(World, CivHandle)) { return; }
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		// 同时在外探查的上限跟城数走（2.0 落地 B10-5：b10a 两个 12 城的大国各压着 30 多张没探的宝图，上限原来一国 4 人）
		const int32 Cap = FMath::Max((int32)XWAIRules::GetThreshold(TEXT("MaxExplorers")), FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("MaxExplorersPerCity")) * Cities.Num()));
		TOptional<bool> bWantsLeaves;
		for (FCityHandle CityHandle : Cities)   // 注册表序：确定
		{
			int32 Explorers = 0;
			for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
			{
				const FPerson* P = World.GetEntities().FindPerson(J.Key);
				if (J.Value.Kind == EPersonJobKind::Explore && P && P->Civilization == CivHandle) { ++Explorers; }
			}
			if (Explorers >= Cap)   // 到了上限：本国有人晋升只差理性之叶就多派几个（晋升补给 L8c6-5，第 140 问接回；只在到上限时判一次，WantsAppeasement 对本国每人跑晋升检查）
			{
				if (!bWantsLeaves.IsSet()) { bWantsLeaves = WantsAppeasement(World, CivHandle); }
				if (!bWantsLeaves.GetValue() || Explorers >= Cap + (int32)XWAIRules::GetThreshold(TEXT("PromoteNeedExtraExplorers"))) { return; }
			}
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
					if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, *City) || H == King) { continue; }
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

	/** 这个人能不能去传（信本文明主神、有布道、信徒以上——D2-6 起不看教派；5c 起一次传教只给信仰度加点，不再看能不能当场转人） */
	bool CanPreachFor(const FXWWorld& World, FPersonHandle H, const FPerson& P, const FCivilization& Civ)
	{
		return Civ.PrimaryGod.IsSet() && P.MainGod == Civ.PrimaryGod
			&& XWMissionary::GetPreach(World, H) > 0.0f && P.Rank >= ESequenceRank::Believer;
	}

	/**
	 * 离 Origin「传教最远距离」格内、能去传的城（本国城里还有不信本国主神的人也算，2.0 落地 B6-3），从近到远取第一个有落脚格的：别国的城要这个文明见过；不跳过的话，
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
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
		TArray<FPreachChoice> Candidates;
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All)   // 注册表序：同距离取先登记的
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || H == Except || !City->Civilization.IsSet()) { continue; }
			if (City->Civilization == CivHandle)   // 本国的城也传（2.0 落地 B6-3）：城里还有不信本国主神的人才去
			{
				if (!City->Citizens.ContainsByPredicate([&World, Civ](FPersonHandle C) { const FPerson* Q = World.GetEntities().FindPerson(C); return Q && !Q->IsMonster() && Q->MainGod != Civ->PrimaryGod; })) { continue; }
			}
			else
			{
				if (!Knowledge->IsExplored(City->CenterTile)) { continue; }
				if (XWRelations::IsAtWar(World.GetEntities(), CivHandle, City->Civilization)) { continue; }   // 打仗归第 f 步
				if (XWDiplomacy::HasAgreement(World, CivHandle, City->Civilization, EDealItemKind::NoPreachPromise)) { continue; }   // 承诺过不传：去了就违约
			}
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
				if (Spot == INDEX_NONE || !Knowledge->IsExplored(Spot) || XWCityDefense::IsCityCenter(World, Spot) || !XWMovement::IsStandable(World.GetMap(), Spot, Walk)) { continue; }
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
		if (LeftToDuty(World, CivHandle)) { return; }
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ || !Civ->PrimaryGod.IsSet() || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Missionary"), Civ->Progress, World.GetTrees())) { return; }
		int32 Preachers = 0;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Preach && P && P->Civilization == CivHandle) { ++Preachers; }
		}
		if (Preachers >= (int32)XWAIRules::GetThreshold(TEXT("MaxPreachers"), Civ)) { return; }

		const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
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
				if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, *City) || H == King) { continue; }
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
		if (P.PreachCity == Job.TargetCity) { return true; }   // 在传：站着等判定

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
		const bool bInvalid = !Target || !Owner.IsSet() || (Owner != P.Civilization && XWRelations::IsAtWar(World.GetEntities(), P.Civilization, Owner))   // 本国的城也能传（2.0 落地 B6-3）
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
	/** 配队时挑人看的四维（轮着挑，队里四维齐全） */
	EAttribute TrialAttribute(int32 Index) { static const EAttribute Order[] = { EAttribute::Strength, EAttribute::Agility, EAttribute::Intelligence, EAttribute::Endurance }; return Order[FMath::Abs(Index) % 4]; }
	/** 对本国结束了：探完了（谁探完都关闭）、本国还没发现 */
	bool TrialDoneFor(const FXWWorld& World, FCivilizationHandle Civ, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return !S || S->bDone || !XWExploration::IsKnownBy(*S, Civ); }
	/** 这一队打得过守卫的几率（估的：全队神性对守卫的血，2.0 落地 B2-6） */
	float TrialChance(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName Landmark) { const FExploreSite* S = TrialSite(World, Landmark); return S ? XWExploration::EstimateChance(World, S->Id, Team) : 0.0f; }

	/** 神性不多于这么多的人不派（难度 × `BadDivinityPerDifficulty`，照原来的口径） */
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
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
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
				if (Taken.Contains(T) || !Knowledge->IsExplored(T) || XWCityDefense::IsCityCenter(World, T) || !XWMovement::IsStandable(World.GetMap(), T, Walk)) { continue; }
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
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Trial && J.Value.Id == Landmark && P && P->Civilization == CivHandle) { Team.Add(J.Key); }
		}
		Team.Sort();
		return Team;
	}

	/**
	 * 闯神迹配队（d7）：最多 Room 人，第 i 个挑「第 Stage + i 关（剩下几关里轮着）考的属性」最高的（城主、王、专家、倒下的、
	 * 神性不多于 档 × 10 的）；落脚格按人分（带上本人从 Ring 查走得到）
	 */
	void BuildTrialTeam(const FXWWorld& World, FCivilizationHandle CivHandle, const FCity* City, FPersonHandle King, const FSeenLandmark& Inst, int32 Room,
		int32 Origin, const TArray<int32>& Ring, TArray<FPersonHandle>& Team, TArray<int32>& Spots)
	{
		const float Risk = TrialRisk(World, Inst.Id);
		TSet<int32> TakenSpots;
		for (int32 I = 0; I < Room; ++I)
		{
			FPersonHandle Who;
			if (City)
			{
				const EAttribute Attr = TrialAttribute(I);
				float Best = -1.0f;
				for (FPersonHandle H : City->Citizens)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || Team.Contains(H) || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, *City) || H == King) { continue; }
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
		if (LeftToDuty(World, CivHandle)) { return; }   // 职守「闯神迹」才派（两个入口梳理 T2）
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return; }
		TSet<FName> Teams;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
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
		const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);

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
				const FExploreSite* Site = TrialSite(World, Inst.Id);
				if (Teams.Contains(Inst.Id) || TrialDoneFor(World, CivHandle, Inst.Id) || (Site && Site->Errand != INDEX_NONE)) { continue; }   // 没探完、本国发现了、没人在探的才去
				TArray<FPersonHandle> Team;
				TArray<int32> Spots;
				BuildTrialTeam(World, CivHandle, City, King, Inst, Room, City->CenterTile, Ring, Team, Spots);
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
					TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Inst.Id.ToString()), TEXT("Tier"), XWText::Int(Tier), TEXT("Team"), XWText::Int(Team.Num()), TEXT("Chance"), XWText::Num(Chance * 100.0f)));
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
			for (FPersonHandle H : Team) { if (H != Handle) { World.Errands.Walks.Remove(H); } }   // 整队回城（他们下回合没工作就回城）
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
		if (!Team.Contains(Handle) || (!bLeader && !World.Errands.Walks.Contains(Team[0]))) { OutWhyEnd.Set(TEXT("TeamBroken")); return false; }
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
				Order(Out, C, XWText::Fmt(TEXT("Rule.Why.TrialHere"), TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Job.Id.ToString()), TEXT("Team"), XWText::Int(Here.Num())));
				Job.SinceTurn = World.GetCurrentTurn();   // 从这回合起等这一次的结果
			}
			return true;
		}
		if (P.MovementLeft <= 0.0f) { return true; }
		if (World.GetOccupancy().GetPeopleAt(Job.TargetTile).ContainsByPredicate([Handle](FPersonHandle O) { return O != Handle; }) && Inst)
		{
			TSet<int32> Taken;
			for (FPersonHandle H : Team) { if (const FPersonJob* J = World.Errands.Walks.Find(H)) { if (H != Handle) { Taken.Add(J->TargetTile); } } }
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
	/** 挑攻击目标：小队的队长这一仗打的那个优先（L7b）；其次打得着的仇人（仇恨度 ≥ GrudgeTargetLine，最恨的先，1e-4）；都没有挑血最少的、再近的 */
	const FXWCommand* PickAttack(const FPersonObservation& Obs, int32 From, const FXWWorld& World, FPersonHandle Self)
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
			if (SquadFocus.IsSet() && Target->Handle == SquadFocus) { return &C; }   // 小队集火：队长打的那个（L7b）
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
	bool TryFight(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, bool& bOutAttacked)
	{
		bOutAttacked = false;
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return false; }
		FPersonObservation Obs = XWObserve::ObservePerson(World, H);
		if (const FXWCommand* Attack = PickAttack(Obs, P->TileIndex, World, H))
		{
			FXWCommand C = *Attack;
			C.Reason = XWText::Str(TEXT("Rule.Why.ShootInRange"));
			bOutAttacked = IssueOne(World, Stats, C);
			return bOutAttacked;
		}
		// 走过去打：这回合能走到的格（移动候选）里，离某个站着的敌人在射程内的；敌人按上面的顺序，落脚格近的先
		const int32 Range = XWCombat::GetAttackRange(World, H);
		const FXWCommand* Step = nullptr;
		int32 StepDist = MAX_int32;
		for (const FObservedPerson& O : Obs.People)
		{
			if (!O.bHostile || O.bDowned) { continue; }
			for (const FXWCommand& C : Obs.Actions)
			{
				if (C.Verb != ECommandVerb::Move || XWSpatial::GetDistance(World, C.Tile, O.Tile, ESpatialDistance::Cliff) > Range) { continue; }   // 射程按断崖距离（4b）
				const int32 D = World.GetGrid().GetDistance(P->TileIndex, C.Tile);
				if (D < StepDist) { Step = &C; StepDist = D; }
			}
		}
		if (!Step) { return false; }
		FXWCommand M = *Step;
		M.Reason = XWText::Str(TEXT("Rule.Why.MoveToShoot"));
		if (!IssueOne(World, Stats, M)) { return false; }
		P = World.GetEntities().FindPerson(H);
		if (!P) { return true; }
		Obs = XWObserve::ObservePerson(World, H);
		if (const FXWCommand* Attack = PickAttack(Obs, P->TileIndex, World, H))
		{
			FXWCommand C = *Attack;
			C.Reason = XWText::Str(TEXT("Rule.Why.ShootAfterMove"));
			bOutAttacked = IssueOne(World, Stats, C);
		}
		return true;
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
				if (const FPersonJob* Job = X.World.Errands.Walks.Find(X.Handle); Job && Job->Kind == EPersonJobKind::Return) { return false; }   // 召回的不打，往下走「撤」（L9c 第 11 行界面）
				bool bAttacked = false;
				const bool bFought = TryFight(X.World, X.Handle, X.Stats, bAttacked);
				if (bAttacked) { ++X.Stats.BattleAttacks; X.bActed = true; }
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
				const FPersonObservation Obs = XWObserve::ObservePerson(X.World, X.Handle);
				const bool bEnemySeen = Obs.People.ContainsByPredicate([](const FObservedPerson& O) { return O.bHostile && !O.bDowned; });
				const FPersonJob* Job = X.World.Errands.Walks.Find(X.Handle);
				const bool bExpedition = Job && Job->Kind == EPersonJobKind::Expedition;   // 出征的人不撤，照出征的规矩接着朝目标走（f4）
				if (!bEnemySeen || bExpedition) { return false; }
				const float Stay = XWAIRules::GetThreshold(TEXT("CherishedStayDistance"));   // 在乎的人倒在身边：这一场不撤（L8c7-1，L7b 待审 h28）
				if (Obs.People.ContainsByPredicate([&](const FObservedPerson& O)
					{ return O.bDowned && !O.bHostile && P->IsOnMap() && X.World.GetGrid().GetDistance(O.Tile, P->TileIndex) <= Stay && XWNetwork::Cares(X.World, X.Handle, O.Handle, XWParams::Get<FMoraleParams>().CherishedLine); }))
				{
					return false;
				}
				TArray<FXWCommand> Out;
				ReturnHome(X.World, X.Handle, *P, Obs, XWText::Str(TEXT("Rule.Why.RetreatOutOfReach")), Out);
				++X.Stats.BattleRetreats;
				for (const FXWCommand& Order : Out) { IssueOne(X.World, X.Stats, Order); }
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
	void ActInBattle(FXWWorld& World, FPersonHandle H, FRuleStats& Stats)
	{
		FBattleTreeContext Context{ World, H, Stats };
		XWAITree::Run(EAITreeKind::Battle, &Context);
	}

	/**
	 * 交战区域里轮到本文明的人（不含失控者、怪物）就替他出手或撤，直到没有区域在等本文明的人。
	 * 轮到城（城出手归第 f3 步）先空过，免得后面的人轮不到
	 */
	void RunBattles(FXWWorld& World, const FRuleSkip& Skip)
	{
		// 2.0 落地 B8-11：战斗不再等玩家，犹格文明的人与城也由规则兜底的战术打（原来主角、神授的人、主角的家那座城停下等玩家）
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
				if (P && P->Civilization.IsSet() && !P->IsMonster() && P->IsOnMap() && P->IsStanding()) { Actor = A; }
			}
			if (bCityPassed) { continue; }
			if (!Actor.IsSet()) { return; }
			const FPerson* P = World.GetEntities().FindPerson(Actor);
			FRuleStats& Stats = World.RuleStats.FindOrAdd(P->Civilization);
			if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
			ActInBattle(World, Actor, Stats);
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
		if (XWMovement::CanEnterCity(World, H, nullptr, &bCapture) != ECityPassResult::Ok || !bCapture) { return false; }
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
		// 俘获（第一版落地 L7b）：倒下的是信徒以上的就俘，凡人处决；投降的一律俘（L8c7-1，用户定，L7b 待审 h9）
		auto FindExecute = [&World](const FPersonObservation& O)
		{
			const FXWCommand* Take = O.Actions.FindByPredicate([&World](const FXWCommand& C)
			{
				const FPerson* T = C.Verb == ECommandVerb::CaptureFallen ? World.GetEntities().FindPerson(C.Target) : nullptr;
				return T && ((T->IsIncapacitated() && T->Rank >= ESequenceRank::Believer) || XWMorale::IsSurrendered(World, C.Target));
			});
			return Take ? Take : O.Actions.FindByPredicate([](const FXWCommand& C) { return C.Verb == ECommandVerb::ExecuteFallen; });
		};
		if (const FXWCommand* Exec = FindExecute(Obs))
		{
			FXWCommand C = *Exec;
			C.Reason = XWText::Str(TEXT("Rule.Why.ExecuteHere"));
			return IssueOne(World, Stats, C);
		}
		for (const FObservedPerson& O : Obs.People)
		{
			if (!O.bHostile || !O.bDowned || World.GetGrid().GetDistance(O.Tile, P->TileIndex) != 1) { continue; }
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
		const bool bFromCity = !LeftToDuty(World, CivHandle);   // 两个入口梳理 T2：派人树只做 ①（在外的人自己去，个人的事），② 从城里派归职守「救人」
		int32 Rescuers = 0;
		TSet<int32> Targeted;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Rescue && P && P->Civilization == CivHandle) { ++Rescuers; Targeted.Add(J.Value.TargetTile); }
		}
		const int32 Cap = (int32)XWAIRules::GetThreshold(TEXT("MaxRescuers"));
		if (Rescuers >= Cap) { return; }
		const int32 Range = (int32)XWAIRules::GetThreshold(TEXT("RescueMaxDistance"));
		const int32 SafeDistance = (int32)XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance")) + 1;
		const TArray<TPair<FPersonHandle, int32>> Threats = VisibleThreats(World, CivHandle);
		const FMovementCostParams Walk = CivWalkParams(World, CivHandle);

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
				if (!P || !P->IsOnMap() || !P->IsStanding() || IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE || P->bProtagonist || IsStuckOnErrand(World, H)) { continue; }   // 在办不走路的差事的不挑：那种差事的人整回合不动（L9c 派遣树：派出城的都记差事）
				const int32 Dist = World.GetGrid().GetDistance(P->TileIndex, Tile);
				const float Care = FMath::Max(0.0f, XWBonds::GetCare(World, H, D));
				if (Dist > Range || Care < NearCare || (Care == NearCare && Dist >= NearDist)) { continue; }
				if (Dist > 0 && !PathExists(World, *Knowledge, Walk, P->TileIndex, Tile, H)) { continue; }
				Near = H;
				NearDist = Dist;
				NearCare = Care;
			}
			if (Near.IsSet() && !bFromCity)
			{
				const FPersonJob* Old = World.Errands.Walks.Find(Near);
				Job.Home = Old ? Old->Home : World.GetCities().GetCityOf(Near);
				World.Errands.Walks.Add(Near, Job);   // 有别的工作就改成救人
				++Stats.Dispatched;
				++Rescuers;
				continue;
			}

			if (!bFromCity || Near.IsSet()) { continue; }   // 有人自己去了不再从城里派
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
			const FPersonHandle Pick = PickWorker(World, *From, *Civ, XWGovernor::GetMonarch(World, CivHandle), EPersonJobKind::Rescue);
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
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks) { if (J.Value.Home == CityHandle) { ++Out; } }
		const int32 Ratio = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("OutworkPopulationRatio")));
		const int32 Pop = City.Citizens.Num();
		return FMath::Min((Pop + Out) / Ratio - Out, Pop - (int32)XWAIRules::GetThreshold(TEXT("MinStayInCity")));
	}

	/** 一队出征的人（同一个 Id 的「出征」工作，按句柄排） */
	TArray<FPersonHandle> ExpeditionTeam(const FXWWorld& World, FName Id)
	{
		TArray<FPersonHandle> Team;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks) { if (J.Value.Kind == EPersonJobKind::Expedition && J.Value.Id == Id) { Team.Add(J.Key); } }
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

	/** 出征挑人（f4）：From 城里四维总和高的先；三档要先挑一个初阶以上的。凑不够 Need 返回 false */
	bool PickSquad(const FXWWorld& World, const FCity& From, FPersonHandle King, int32 Need, bool bNeedExtraordinary, TArray<FPersonHandle>& Squad)
	{
		TArray<FPersonHandle> Pool;
		for (FPersonHandle H : From.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || !IsSendable(World, H, *P) || H == XWGovernor::GetGovernor(World, From) || H == King || World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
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
		if (bNeedExtraordinary)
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
		if (LeftToDuty(World, CivHandle)) { return; }   // 出征是王的事：别国的单独一格、列候选才跑（两个入口梳理 T4）
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return; }
		TSet<FName> Teams;
		TSet<int32> Targeted;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			if (J.Value.Kind == EPersonJobKind::Expedition && P && P->Civilization == CivHandle) { Teams.Add(J.Value.Id); Targeted.Add(J.Value.TargetTile); }
		}
		if (Teams.Num() >= (int32)XWAIRules::GetThreshold(TEXT("MaxExpeditions"), Civ)) { return; }

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		const TArray<FExpeditionTarget> Targets = ExpeditionTargets(World, CivHandle);

		const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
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
			if (!PickSquad(World, *From, King, Need, bNeedExtraordinary, Squad)) { continue; }
			// 全队要都出得了城：城周围能站、从那里走得到目标附近的格要够人数（一格只站一人），不够就别派，免得派一半当回合收队、下回合又派
			{
				const FPersonObservation LeaveObs = XWObserve::ObservePerson(World, Squad[0]);
				const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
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
		auto Disband = [&World, &Team, Handle]() { for (FPersonHandle H : Team) { if (H != Handle) { World.Errands.Walks.Remove(H); } } };

		int32 TargetTile = INDEX_NONE;
		const FPersonHandle Target = FindTargetNear(World, P.Civilization, Job.TargetTile, &TargetTile);
		if (!Target.IsSet())
		{
			OutWhyEnd.Set(TEXT("TargetGone"));
			if (bLeader) { ++Stats.ExpeditionDone; Disband(); }
			return false;
		}
		Job.TargetTile = TargetTile;
		for (FPersonHandle H : Team) { if (FPersonJob* J = World.Errands.Walks.Find(H)) { J->TargetTile = TargetTile; } }

		int32 Alive = 0;
		bool bExtraordinary = false;
		for (FPersonHandle H : Team)
		{
			const FPerson* M = World.GetEntities().FindPerson(H);
			if (M && M->IsOnMap() && M->IsStanding()) { ++Alive; if (M->Rank != ESequenceRank::Mortal) { bExtraordinary = true; } }
		}
		bool bNeedExtraordinary = false;   // 每回合按目标最新的位置重算那一群要几个人（用户 2026-10-05 定甲）
		const FErrand* March = XWErrands::FindActiveOf(World, Handle);   // 出征的做法（L9c 派遣树 P6）：强攻剩 ExpeditionAssaultNeed 成人也接着追，稳进照常
		const float NeedScale = March && March->Kind == TEXT("Expedition") && March->PlanMethod == TEXT("Assault") ? XWAIRules::GetThreshold(TEXT("ExpeditionAssaultNeed")) : 1.0f;
		if (Alive < FMath::CeilToInt(GroupNeed(World, P.Civilization, Target, TargetTile, bNeedExtraordinary) * NeedScale) || (bNeedExtraordinary && !bExtraordinary))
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

	/** 一个在这栋楼里工作的人值多少：楼表 WorkerYields，按产出权重（2.0 落地 B5） */
	float SpecialistValue(const FXWWorld& World, const FBuildingDef& Def, const FCivilization& Civ)
	{
		return XWAIRules::WeightedYield(Def.WorkerYields, &Civ);
	}

	/** 这格楼是不是侍奉的地方（带「侍奉」的楼：祈祷殿、大圣堂；2.0 落地 B5：原圣地区域） */
	bool IsServePost(const FXWWorld& World, FDistrictHandle DH)
	{
		const FDistrict* D = World.GetDistricts().Find(DH);
		const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
		return Def && Def->Tags.Contains(TEXT("Serve"));
	}

	/** 本城领土里能耕、没人耕的格里最好的一格值多少（口径同市民分配；没有就 0） */
	float BestFreeTileValue(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const FCivilization& Civ, int32* OutTile = nullptr)
	{
		TArray<int32> Workable;
		World.GetCities().GetWorkableTiles(CityHandle, World.GetGrid(), World.CityParams, Workable);
		TSet<int32> Worked;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments) { Worked.Add(W.Value); }
		float Best = 0.0f;
		for (int32 Tile : Workable)
		{
			if (Tile == City.CenterTile || Worked.Contains(Tile) || World.GetCities().GetTileOwner(Tile) != CityHandle) { continue; }
			if ((!XWCityYields::IsTileWorkable(World.GetMap().GetTile(Tile), World.GetDistricts().CityHasBuildingTag(CityHandle, TEXT("WaterWork"))) && !XWBuildingTiles::IsHomeWorkable(World, CityHandle, Tile)) || World.GetMap().HasConstructedWonder(Tile)
				|| World.GetDistricts().HasDistrictAt(Tile) || World.GetCities().IsTileReserved(Tile)) { continue; }   // 区域格、在建占着的格不能耕（2026-10-07）
			const float V = TileValue(World, Tile, Civ);
			if (V > Best) { Best = V; if (OutTile) { *OutTile = Tile; } }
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
		return XWCityYields::ComputeCityYields(World, CityHandle).Get(EYieldType::Food) - Eaters * World.GrowthParams.FoodPerCitizen;
	}

	/**
	 * 这个区域的空位该派谁：没分到地的先，再挑耕的那格最差的；城主、王、倒下的、已经是专家的、这回合刚离岗的不挑。
	 * 净收益 = 专家值 −「机会」（他耕的那格与空着的最好一格取高）≥「当专家最低净收益」，从地里抽人还要抽完净食物 ≥ 0。没人合适返回空
	 */
	FPersonHandle FindStaff(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const FCivilization& Civ, FPersonHandle King,
		float Value, const TSet<FPersonHandle>& Skip, FString& OutWhy)
	{
		FPersonHandle Pick;
		float PickTile = TNumericLimits<float>::Max();
		int32 PickWork = INDEX_NONE;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || H == XWGovernor::GetGovernor(World, City) || H == King || P->IsIncapacitated() || Skip.Contains(H) || P->bPostLocked) { continue; }   // 锁了岗的不挪（L9c 神授）
			if (!XWLifeStage::IsAdult(*P) || XWErrands::IsOccupied(World, H)) { continue; }   // 未成年、在办历练的不接这条令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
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
		const FBuildingDef* Def = XWBuilding::Find(D->Building);
		if (Def && !Def->WorkerYields.IsZero())
		{
			const float Value = SpecialistValue(World, *Def, Civ);
			// 铁匠（4d-2）：打造要有铁匠在岗——首都库里有安抚物时，工匠区岗位至少值 SmithPostValue
			if (Craft == TEXT("Craft.Smithing") && CapitalHasAppeasement(World, CityHandle)) { return FMath::Max(Value, XWAIRules::GetThreshold(TEXT("SmithPostValue"))); }
			// 守城（城墙删了以后守卫挪到兵营线，用户 11-11）：城受威胁时兵营线的岗位至少值 GuardPostValue
			if (Craft == TEXT("Craft.Drill") && CityThreatened(World, CityHandle)) { return FMath::Max(Value, XWAIRules::GetThreshold(TEXT("GuardPostValue"))); }
			return Value;
		}
		if (Craft == TEXT("Craft.Contemplation")) { return XWSerenity::ComputeCityMorale(CityHandle, World).Level > ESerenityLevel::Calm ? XWAIRules::GetThreshold(TEXT("HermitPostValue")) : 0.0f; }
		return 0.0f;
	}

	/** 城里的人当专家 / 离岗：每座城每回合一遍，在派外出工作之后（外出先挑人） */
	bool NeedsService(const FXWWorld& World, FPersonHandle H);
	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock);

	/** 侍奉（晋升补给，第一版落地 L8c6-5）：这座城里只差侍奉的人，凑得齐安抚物的先（市民名单序）；王、城主、外派或办差事的不算；在别的楼当专家的也算（挪过来，2.0 落地 B10） */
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
			if (!P || Skip.Contains(H) || P->bPostLocked || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			// 在别的楼当专家的也挑，挪去圣堂（2.0 落地 B10：信徒多半已在别的楼当专家，原来一律跳过，圣堂岗让凡人坐着、信徒攒不上侍奉）；已在侍奉楼里的不挑
			if (const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H); Post.IsSet() && IsServePost(World, Post)) { continue; }
			if (World.Errands.Walks.Contains(H) || XWErrands::IsBusy(World, H) || !NeedsService(World, H)) { continue; }
			if (XWAIDecisions::GetGoal(World, H) == TEXT("AimFaith") || PickPromotionItems(World, H, *P, Stock).Num() > 0) { return H; }   // 敬神的先（L8c6-7）
			if (!Fallback.IsSet()) { Fallback = H; }
		}
		return Fallback;
	}

	/** 带「修行」标签的楼所在的区域（大圣堂、林中隐所；凝聚 6） */
	bool IsCultivatePost(const FXWWorld& World, FDistrictHandle DH)
	{
		static const FName Cultivate(TEXT("Cultivate"));
		const FDistrict* D = World.GetDistricts().Find(DH);
		const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
		return Def && Def->Tags.Contains(Cultivate);
	}

	/** 修行与侍奉（L9c 神性与理性）：这座城里还没当专家的主教候选；圣地再看求注视、主神爱侍奉的司祭（市民名单序） */
	FPersonHandle FindCultivator(const FXWWorld& World, const FCity& City, FPersonHandle King, const TSet<FPersonHandle>& Skip, bool bHolySite)
	{
		FPersonHandle Seeker;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || Skip.Contains(H) || P->bPostLocked || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City)) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || World.Errands.Walks.Contains(H) || XWErrands::IsBusy(World, H)) { continue; }
			if (IsBishopCandidate(World, H)) { return H; }
			if (bHolySite && !Seeker.IsSet() && XWAIDecisions::GetGoal(World, H) == TEXT("AimGaze") && GazeGodLoves(World, H, TEXT("Change.Served"))) { Seeker = H; }
		}
		return Seeker;
	}

	void StaffSpecialists(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const float MinGain = XWAIRules::GetThreshold(TEXT("SpecialistMinNetGain"));
		const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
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
				const bool bServe = IsServePost(World, DH);
				const FBuildingDef* PostDef = XWBuilding::Find(World.GetDistricts().Find(DH)->Building);
				const float Value = PostValues[DH];

				// 离岗：空着的好地比当专家强（皈依神启 2.0 落地 B6-2 删）
				const TArray<FPersonHandle> Staff = World.GetDistricts().Find(DH)->Workers;
				for (FPersonHandle H : Staff)
				{
					const FCity* City = World.GetCities().Find(CityHandle);
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!City || !P || P->bPostLocked) { continue; }   // 锁了岗的不离岗（L9c 神授）
					if (bServe && NeedsService(World, H)) { continue; }   // 侍奉还没满：不离岗（L8c6-5）
					if ((bServe || IsCultivatePost(World, DH)) && IsBishopCandidate(World, H)) { continue; }   // 主教候选在修行岗、圣地凝聚，不离岗（L9c 神性与理性排岗）
					FString Why;
					int32 FreeTile = INDEX_NONE;
					const float Free = BestFreeTileValue(World, CityHandle, *City, *Civ, &FreeTile);
					if (Free - Value >= MinGain)
					{
						Why = XWText::Fmt(TEXT("Rule.Why.TileBetter"), TEXT("Free"), XWText::Num(Free, 1), TEXT("Value"), XWText::Num(Value, 1));
					}
					if (Why.IsEmpty()) { continue; }
					bool bLeft = false;
					if (FreeTile != INDEX_NONE)   // 离开楼 = 去耕那格最好的空地（2.0 落地 B5：离岗指令删了，换一处工作就离开原来那处）
					{
						FXWCommand C;
						C.Verb = ECommandVerb::WorkTile;
						C.Issuer = H;
						C.City = CityHandle;
						C.Tile = FreeTile;
						C.Reason = Why;
						bLeft = IssueOne(World, Stats, C);
					}
					else if (const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H); Post.IsSet())
					{
						bLeft = World.GetDistricts().RemoveSpecialist(Post, H, World.GetEntities());
					}
					if (bLeft) { LeftThisTurn.Add(H); }
				}

				// 让位：侍奉岗满了、本城有只差侍奉的人等着，不用侍奉的人让一个位子（2.0 落地 B10-5：b10a 圣地岗九成坐着非信徒，信徒攒不满侍奉）
				if (bServe && World.GetDistricts().GetFreeSpecialistSlots(DH) <= 0)
				{
					const FCity* City = World.GetCities().Find(CityHandle);
					if (City && FindServant(World, *City, King, LeftThisTurn).IsSet())
					{
						const TArray<FPersonHandle> Holders = World.GetDistricts().Find(DH)->Workers;
						for (FPersonHandle H : Holders)
						{
							const FPerson* P = World.GetEntities().FindPerson(H);
							if (!P || P->bPostLocked || NeedsService(World, H) || IsBishopCandidate(World, H)) { continue; }
							if (World.GetDistricts().RemoveSpecialist(DH, H, World.GetEntities())) { LeftThisTurn.Add(H); break; }
						}
					}
				}

				// 当专家：空位从高到低填，没人合适就停
				while (World.GetDistricts().GetFreeSpecialistSlots(DH) > 0)
				{
					const FCity* City = World.GetCities().Find(CityHandle);
					if (!City) { break; }
					FString Why;
					FPersonHandle Pick;
					if (!Pick.IsSet() && (bServe || IsCultivatePost(World, DH))) { Pick = FindCultivator(World, *City, King, LeftThisTurn, bServe); if (Pick.IsSet()) { Why = XWText::Str(TEXT("Rule.Why.Cultivate")); } }   // 主教候选先进修行岗、圣地；求注视、主神爱侍奉的先进圣地（L9c 神性与理性）
					if (!Pick.IsSet() && bServe) { Pick = FindServant(World, *City, King, LeftThisTurn); if (Pick.IsSet()) { Why = XWText::Str(TEXT("Rule.Why.Serve")); } }   // 只差侍奉的人先（L8c6-5）
					if (!Pick.IsSet()) { Pick = FindStaff(World, CityHandle, *City, *Civ, King, Value, LeftThisTurn, Why); }
					if (!Pick.IsSet()) { break; }
					FXWCommand C;
					C.Verb = ECommandVerb::WorkTile;   // 进楼工作（2.0 落地 B5）
					C.Issuer = Pick;
					C.City = CityHandle;
					C.Tile = World.GetDistricts().Find(DH)->TileIndex;
					const FString PostName = PostDef ? PostDef->DisplayName : FString();
					C.Reason = XWText::Fmt(TEXT("Rule.Why.Specialist"), TEXT("District"), FText::FromString(PostName), TEXT("Specialist"), FText::FromString(PostName), TEXT("Why"), FText::FromString(Why));
					if (!IssueOne(World, Stats, C)) { LeftThisTurn.Add(Pick); }   // 被拒：这回合跳过他、试下一个，不再整个区域停下（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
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

	/**
	 * 首都库里给本国被神挑中的天使留的容纳叶子（用户 11-16 第 59 问甲）：晋升表天使那一行（神话 2 件、种类不同、首项属性对本途径），
	 * 他身上已带的种类先算上，缺几件就从首都库里按句柄序留几件；晋升（`PickPromotionItems`）、打造与集市、拍卖（`ReservedForPromotion`）都不拿。
	 * 按回合 + 道具摆放版本 + 国缓存（耗时：每国每回合至多算一次，扫一遍首都库）
	 */
	const TSet<FItemHandle>& ReservedForContain(const FXWWorld& World, FCivilizationHandle Civ)
	{
		struct FCache { const FXWWorld* World = nullptr; int32 Turn = INDEX_NONE; uint32 Version = 0; TMap<FCivilizationHandle, TSet<FItemHandle>> ByCiv; };
		static FCache Cache;
		if (Cache.World != &World || Cache.Turn != World.GetCurrentTurn() || Cache.Version != XWItems::GetPlacementVersion())
		{
			Cache.World = &World; Cache.Turn = World.GetCurrentTurn(); Cache.Version = XWItems::GetPlacementVersion(); Cache.ByCiv.Reset();
		}
		if (const TSet<FItemHandle>* Hit = Cache.ByCiv.Find(Civ)) { return *Hit; }
		TSet<FItemHandle>& Out = Cache.ByCiv.Add(Civ);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Angel);
		if (!Capital.IsSet() || !Cost) { return Out; }
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);   // 登记序：确定
		TArray<FItemHandle> Stored;
		for (FGodHandle G : Gods)
		{
			const FPersonHandle Angel = XWSequence::GetChosenOf(World, G);
			const FPerson* A = World.GetEntities().FindPerson(Angel);
			const FName Pathway = A ? XWSequence::GetPathwayOf(World, Angel) : NAME_None;
			if (!A || A->Civilization != Civ || Pathway.IsNone()) { continue; }
			auto KindOf = [&World, &Pathway, Cost](FItemHandle I) -> FName
			{
				const FItemInstance* It = World.Items.Find(I);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				return Def && Def->Category == XWItems::GetAppeasementCategory() && XWSequence::FitsPromotion(Pathway, *Cost, *It) ? It->DefId : NAME_None;
			};
			TSet<FName> Kinds;
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, Angel, Held);
			for (FItemHandle I : Held) { const FName K = KindOf(I); if (!K.IsNone()) { Kinds.Add(K); } }
			if (Stored.Num() == 0) { XWItems::GetStoredIn(World, Capital, Stored); Stored.Sort(); }
			for (FItemHandle I : Stored)
			{
				if (Kinds.Num() >= Cost->Count) { break; }
				const FName K = KindOf(I);
				if (K.IsNone() || Kinds.Contains(K) || Out.Contains(I)) { continue; }
				Kinds.Add(K);
				Out.Add(I);
			}
		}
		return Out;
	}

	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock)
	{
		TArray<FItemHandle> Out;
		const FName Pathway = XWSequence::GetPathwayOf(World, H);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P.Rank);
		if (Pathway.IsNone() || !Cost) { return Out; }
		TArray<FItemHandle> Stock;   // 先用自己身上带的，再用首都国库的（补完 C3b-0）
		XWItems::GetHeldBy(World, H, Stock);
		Stock.Sort();
		Stock.Append(SharedStock);
		if (const TSet<FItemHandle>& Kept = ReservedForContain(World, P.Civilization); Kept.Num() > 0)   // 给被挑中的天使留的容纳叶子谁都不拿（用户 11-16 第 59 问甲）
		{
			Stock.RemoveAll([&Kept](FItemHandle I) { return Kept.Contains(I); });
		}
		// 先筛掉用不上的再按档排（2.0 落地 B10 性能：首都库存上千件时整份排序太慢）；稳定排序，筛掉的本来就跳过，挑出来的不变
		Stock.RemoveAll([&World, &Pathway, Cost](FItemHandle I)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return !Def || Def->Category != XWItems::GetAppeasementCategory() || !XWSequence::FitsPromotion(Pathway, *Cost, *It);
		});
		TSet<FName> Used;
		for (FItemHandle I : LowestTierFirst(World, Stock))   // 先挑低档，省着高档（L9c-1c）；同一档里照旧先用自己身上带的
		{
			if (Out.Num() >= Cost->Count) { break; }
			const FItemInstance* It = World.Items.Find(I);
			if (Used.Contains(It->DefId)) { continue; }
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
		const float Minus = FMath::Max3(FMath::Max(0.0f, -XWBonds::GetEffective(World, King, TEXT("Trust"), H)), XWBonds::GetEffective(World, King, TEXT("Rivalry"), H), XWBonds::GetGrudge(World, King, H));
		return Plus - Minus;
	}

	/**
	 * 晋升（e2；重做落地 3c）：本文明的城里市民就地晋升，每个文明每回合最多 1 人。候选 = 有途径、没倒下、首都库里凑得齐安抚物的人，
	 * 按王有多想升他（`PromoteWish`）从高到低排，一样再按理性容量从高到低（同分按城登记序、市民名单序）；
	 * 挨个试：首都库里的件赐到他身上，带着件过 `CanPromote` 就下令，不过（理性、神性等别的关）就退回首都库、试下一个（L9c 信徒过半 b50d 查出：原来只试排第一的，卡住就整国不升）
	 */
	void PromoteOne(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		if (!Capital.IsSet()) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		Stock.Sort();
		struct FCandidate { FPersonHandle Person; FCityHandle City; float Wish = 0.0f; float Capacity = 0.0f; };
		TArray<FCandidate> Candidates;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsIncapacitated() || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不接个人指令（L9c 信徒过半 b50f：王在乎自己的孩子，原来常挑中孩子、令被拒）
				const float Wish = PromoteWish(World, CivHandle, King, H) + (XWAIDecisions::GetGoal(World, H) == TEXT("AimRise") ? XWAIRules::GetThreshold(TEXT("GoalRisePromoteWish")) : 0.0f);   // 往上爬的排在前面（L8c6-7）
				Candidates.Add({ H, CityHandle, Wish, P->ReasonCapacity });
			}
		}
		Candidates.StableSort([](const FCandidate& A, const FCandidate& B) { return A.Wish > B.Wish || (A.Wish == B.Wish && A.Capacity > B.Capacity); });
		{   // 王挑司祭先看理性（L9c 神性与理性，用户定）：这条途径司祭名额剩到 PriestQuotaTight 以下，理性够主教的信徒排在别的信徒前面
			const FCivilization* CivP = World.GetEntities().FindCivilization(CivHandle);
			const FName Pathway = CivP ? CivP->Pathway : NAME_None;
			const int32 Left = Pathway.IsNone() ? 0 : GetSequenceQuota(ESequenceRank::Priest) - XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::Priest);
			if (!Pathway.IsNone() && Left <= FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("PriestQuotaTight"))))
			{
				const float Thr = GetDivinityThreshold(ESequenceRank::Bishop);
				const FPromotionParams& PP = XWParams::Get<FPromotionParams>();
				const float Ahead = 2.0f * PP.TierStoredReason[1] + 2.0f * PP.TierStoredReason[2];   // 到主教前还要吃的凝固理性：优秀 2 件（升司祭）+ 无暇 2 件（升主教）；普通 2 件已经吃过
				auto Unfit = [&World, Thr, Ahead](const FCandidate& C) { const FPerson* P = World.GetEntities().FindPerson(C.Person); return P && P->Rank == ESequenceRank::Believer && P->ReasonCapacity + Ahead < Thr; };
				Candidates.StableSort([&Unfit](const FCandidate& A, const FCandidate& B) { return !Unfit(A) && Unfit(B); });
			}
		}
		{   // 王挑主教也先看理性（用户 11-16 第 73 问甲，照上面司祭那条）：主教名额剩到 BishopQuotaTight 以下，理性够天使的司祭排在别的司祭前面；
			// 一条途径主教只有 9 位、活 600 年，不够格的先占满了就出不了天使（aqq 瓦卢西亚）；只排先后，没有够格的照旧升别的
			const FCivilization* CivB = World.GetEntities().FindCivilization(CivHandle);
			const FName Pathway = CivB ? CivB->Pathway : NAME_None;
			const int32 Left = Pathway.IsNone() ? 0 : GetSequenceQuota(ESequenceRank::Bishop) - XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::Bishop);
			if (!Pathway.IsNone() && Left <= FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("BishopQuotaTight"))))
			{
				const float Thr = GetDivinityThreshold(ESequenceRank::Angel);
				const FPromotionParams& PP = XWParams::Get<FPromotionParams>();
				const float Ahead = 2.0f * PP.TierStoredReason[2] + 2.0f * PP.TierStoredReason[3];   // 到天使前还要吃的凝固理性：无暇 2 件（升主教）+ 完美 2 件（升天使）
				auto Unfit = [&World, Thr, Ahead](const FCandidate& C) { const FPerson* P = World.GetEntities().FindPerson(C.Person); return P && P->Rank == ESequenceRank::Priest && P->ReasonCapacity + Ahead < Thr; };
				Candidates.StableSort([&Unfit](const FCandidate& A, const FCandidate& B) { return !Unfit(A) && Unfit(B); });
			}
		}
		Candidates.StableSort([&World, King](const FCandidate& A, const FCandidate& B)   // 王点名优先晋升的排在最前（内容审核第 1 批：敕令「优先晋升」）
		{
			return XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("PromoteFirst"), FNetNode::Of(A.Person)) && !XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("PromoteFirst"), FNetNode::Of(B.Person));
		});
		for (const FCandidate& Cand : Candidates)
		{
			const FPerson* P = World.GetEntities().FindPerson(Cand.Person);
			if (!P) { continue; }
			const TArray<FItemHandle> Items = PickPromotionItems(World, Cand.Person, *P, Stock);
			if (Items.Num() == 0) { continue; }
			const bool bAllHeld = !Items.ContainsByPredicate([&World, &Cand](FItemHandle I) { return !XWItems::IsAvailableTo(World, I, Cand.Person); });
			if (bAllHeld ? XWSequence::CanPromote(World, Cand.Person, Cand.City, NAME_None, Items) != EBreakthroughResult::Ok   // 首都库里的件还没赐到他身上：先只看安抚物之前的几关（L9c 交易第二轮）
				: XWSequence::CanPromote(World, Cand.Person, Cand.City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			if (P->Rank == ESequenceRank::Priest && XWSequence::PickGodSkillFor(World, Cand.Person, XWSequence::GetPathwayOf(World, Cand.Person)).IsNone()) { continue; }   // 主教要有神赐术式可选
			TArray<FItemHandle> Granted;
			for (FItemHandle Item : Items)   // 首都库里的那几件王先赐到他身上（L9c 交易第二轮：国库的不再人人能用）；不走敕令「赐安抚物」——那道敕令要星解锁，前期就升不了人
			{
				const FItemInstance* It = World.Items.Find(Item);
				if (!It || It->Where.Place != EItemPlace::City) { continue; }
				if (XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Cand.Person))) { Granted.Add(Item); }
			}
			if (XWSequence::CanPromote(World, Cand.Person, Cand.City, NAME_None, Items) != EBreakthroughResult::Ok)   // 赐了还升不了（别的关）：退回首都库，试下一个
			{
				for (FItemHandle Item : Granted) { XWItems::MoveTo(World, Item, FItemLocation::InCity(Capital)); }
				continue;
			}
			FXWCommand C;
			C.Verb = ECommandVerb::Promote;
			C.Issuer = Cand.Person;
			C.City = Cand.City;
			C.Items = Items;
			if (P->Rank == ESequenceRank::Priest) { C.Id = XWSequence::PickGodSkillFor(World, Cand.Person, XWSequence::GetPathwayOf(World, Cand.Person)); }   // 按四维挑（用户定乙，3c-2c）
			const FCity* City = World.GetCities().Find(Cand.City);
			C.Reason = XWText::Fmt(TEXT("Rule.Why.Promote"), TEXT("Wish"), XWText::Num(Cand.Wish), TEXT("City"), FText::FromString(City ? City->Name : FString()), TEXT("Items"), XWText::Int(Items.Num()));
			if (IssueOne(World, Stats, C)) { return; }
			for (FItemHandle Item : Granted)   // 令被拒（指令层的权限等）：赐的件退回首都库，试下一个（L9c 信徒过半 b50f）
			{
				const FItemInstance* It = World.Items.Find(Item);
				if (It && It->Where.Place == EItemPlace::Held && It->Where.Person == Cand.Person) { XWItems::MoveTo(World, Item, FItemLocation::InCity(Capital)); }
			}
		}
	}

	/**
	 * 他对自己晋升有没有信心（L9c 晋升信心，2026-10-30 用户定甲、线 40；Bandura 自我效能的来源，只读关系网络与他自己的目标，C0-13）：
	 *   喜悦 − max(绝望, 恐惧)（情绪）+ `ConfidenceOffice` 有职位（Office 组，教派的不算）或是王的宠臣（被看重）
	 *   + `ConfidencePeer` 朋友、挚友、战友、结义、师父里有人比他高一阶（身边的人升上去了）+ `ConfidenceRise` 目标「往上爬」/ `ConfidenceFaith`「敬神」；
	 *   ≥ `ConfidenceLine` 算有信心
	 */
	bool IsConfidentToPromote(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H, const FPerson& P)
	{
		const FNetNode Me = FNetNode::Of(H), Self = FNetNode::MakeSelf();
		float Score = XWNetwork::Get(World, Me, TEXT("Joy"), Self) - FMath::Max(XWNetwork::Get(World, Me, TEXT("Despair"), Self), XWNetwork::Get(World, Me, TEXT("Terror"), Self));
		const FPersonHandle King = World.GetRulerOf(Civ);
		bool bOffice = King.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), Me);
		bool bPeer = false;
		static const FName OfficeGroup(TEXT("Office"));
		static const TArray<FName> Peers = { FName(TEXT("Friend")), FName(TEXT("BestFriend")), FName(TEXT("SwornSibling")), FName(TEXT("Mentor")) };
		if (const FRelationBook* Book = XWNetwork::FindBook(World, Me))
		{
			for (const FRelationTie& T : Book->Ties)
			{
				for (FName L : T.Labels)
				{
					if (!bOffice)
					{
						const FRelationKindDef* K = XWNetwork::FindKind(L);
						bOffice = K && K->Group == OfficeGroup;
					}
					if (!bPeer && Peers.Contains(L))
					{
						const FPerson* O = World.GetEntities().FindPerson(T.Target.AsPerson());
						bPeer = O && O->Rank > P.Rank;
					}
				}
			}
		}
		const FName Goal = XWAIDecisions::GetGoal(World, H);
		Score += (bOffice ? XWAIRules::GetThreshold(TEXT("ConfidenceOffice")) : 0.0f) + (bPeer ? XWAIRules::GetThreshold(TEXT("ConfidencePeer")) : 0.0f)
			+ (Goal == TEXT("AimRise") ? XWAIRules::GetThreshold(TEXT("ConfidenceRise")) : Goal == TEXT("AimFaith") ? XWAIRules::GetThreshold(TEXT("ConfidenceFaith")) : 0.0f);
		return Score >= XWAIRules::GetThreshold(TEXT("ConfidenceLine"));
	}

	/**
	 * 交回用不上的安抚物（L9c 第三轮 3-2，2026-10-30 用户定）：每年年头，本国的人（主角除外）身上的安抚物，
	 * 下一阶用得上的那几件（安抚物之前的几关都过了、照晋升的挑法挑得出来的）：带着它们马上能升就留着；卡在理性、神性的，对自己晋升有信心才留（`IsConfidentToPromote`，L9c 晋升信心）；
	 * 其余挂到他所在那座本国城的集市寄卖（L9c 交易第二轮；原来交回首都库）。长跑诊断 `AppeasementReturn`：每件 KeptReady / KeptConfident / ConsignedUnsure / Consigned
	 */
	// 按人的晋升信心诊断（L9c 晋升信心，用户定加）：只记不存档、不影响规则；世界回合倒退（新开一局）时清空
	struct FConfidenceWatch { int32 JudgedRank = -1; int32 StartTurn = 0; bool bOpen = false; };
	TMap<FPersonHandle, FConfidenceWatch> GConfidenceWatch;
	XWRules::FConfidenceDiag GConfidenceDiag;
	int32 GConfidenceTurn = -1;

	float YearsSince(const FXWWorld& World, int32 Turn) { return (World.GetCurrentTurn() - Turn) / (float)FMath::Max(1, World.AgingParams.TurnsPerYear); }

	void CloseConfidence(const FXWWorld& World, FConfidenceWatch& W, int32 XWRules::FConfidenceDiag::* Reason)
	{
		if (!W.bOpen) { return; }
		W.bOpen = false;
		++(GConfidenceDiag.*Reason);
		GConfidenceDiag.EndedYears += YearsSince(World, W.StartTurn);
	}

	/** 每个年头一次：升了一阶的、死了的结掉 */
	void TickConfidenceWatch(const FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		if (Turn < GConfidenceTurn) { GConfidenceWatch.Reset(); GConfidenceDiag = XWRules::FConfidenceDiag(); }
		if (Turn == GConfidenceTurn) { return; }
		GConfidenceTurn = Turn;
		for (TPair<FPersonHandle, FConfidenceWatch>& E : GConfidenceWatch)
		{
			const FPerson* P = World.GetEntities().FindPerson(E.Key);
			if (!P) { CloseConfidence(World, E.Value, &XWRules::FConfidenceDiag::Died); }
			else if ((int32)P->Rank > E.Value.JudgedRank) { CloseConfidence(World, E.Value, &XWRules::FConfidenceDiag::Promoted); }
		}
	}

	/** 交回安抚物时判了一次信心：这一阶第一次判的记一笔；卡着的人这一年判成没信心 = 交出件 */
	void NoteConfidence(const FXWWorld& World, FPersonHandle H, const FPerson& P, bool bConfident)
	{
		FConfidenceWatch& W = GConfidenceWatch.FindOrAdd(H);
		if ((int32)P.Rank != W.JudgedRank)
		{
			CloseConfidence(World, W, &XWRules::FConfidenceDiag::Promoted);
			W.JudgedRank = (int32)P.Rank;
			++(bConfident ? GConfidenceDiag.Confident : GConfidenceDiag.Unsure);
			++(bConfident ? GConfidenceDiag.ConfidentByRank : GConfidenceDiag.UnsureByRank)[FMath::Min(W.JudgedRank, 3)];
			if (bConfident) { W.bOpen = true; W.StartTurn = World.GetCurrentTurn(); }
		}
		else if (!bConfident) { CloseConfidence(World, W, &XWRules::FConfidenceDiag::GaveUp); }
	}

	void ReturnAppeasement(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		if (!XWAging::IsNewYear(World)) { return; }
		TickConfidenceWatch(World);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Capital.IsSet() || !Civ) { return; }
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		Stock.Sort();
		const TArray<FPersonHandle> People = Civ->People;   // 注册表序：确定
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不寄卖，件先留在身上（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			if (P->Rank >= ESequenceRank::Angel) { continue; }   // 天使身上的叶子留着等容纳（神话叶子的保底交到他手上；数值统一调 11-13）
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, H, Held);
			Held.Sort();
			Held.RemoveAll([&World](FItemHandle I)
			{
				const FItemInstance* It = World.Items.Find(I);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				return !Def || Def->Category != XWItems::GetAppeasementCategory();
			});
			if (Held.Num() == 0) { continue; }
			const FCityHandle City = World.GetCities().GetCityOf(H);
			TArray<FItemHandle> Keep, Unsure;
			FName Kept = TEXT("KeptReady");
			if (City.IsSet() && !XWSequence::GetPathwayOf(World, H).IsNone() && XWSequence::CanPromote(World, H, City, NAME_None, {}) == EBreakthroughResult::WrongAppeasementCount)
			{
				Keep = PickPromotionItems(World, H, *P, Stock);
				const bool bAllHeld = !Keep.ContainsByPredicate([&World, H](FItemHandle I) { return !XWItems::IsAvailableTo(World, I, H); });
				if (Keep.Num() > 0 && !(bAllHeld && XWSequence::CanPromote(World, H, City, NAME_None, Keep) == EBreakthroughResult::Ok))   // 带着这几件还升不了（理性、神性等）：看信心
				{
					Kept = TEXT("KeptConfident");
					const bool bConfident = IsConfidentToPromote(World, CivHandle, H, *P);
					NoteConfidence(World, H, *P, bConfident);
					if (!bConfident) { Unsure = MoveTemp(Keep); Keep.Reset(); }
				}
			}
			// 身上合本人下一阶配方的（种类不同、低档先、留够配方件数）一律留着，不因首都库里有别的、或这会儿升不了就挂出去（用户 11-16 第 75 问丙）
			TArray<FItemHandle> KeepOwn;
			if (const FSequencePromotionDef* OwnCost = XWSequencePromotion::FindFor(P->Rank); OwnCost && !XWSequence::GetPathwayOf(World, H).IsNone())
			{
				const FName OwnPath = XWSequence::GetPathwayOf(World, H);
				TArray<FItemHandle> Fitting = Held.FilterByPredicate([&World, &OwnPath, OwnCost](FItemHandle I)
				{
					const FItemInstance* It = World.Items.Find(I);
					return It && XWSequence::FitsPromotion(OwnPath, *OwnCost, *It);
				});
				TSet<FName> Kinds;
				for (FItemHandle I : LowestTierFirst(World, Fitting))
				{
					if (KeepOwn.Num() >= OwnCost->Count) { break; }
					const FItemInstance* It = World.Items.Find(I);
					if (!It || Kinds.Contains(It->DefId)) { continue; }
					Kinds.Add(It->DefId);
					KeepOwn.Add(I);
				}
			}
			const FCityHandle Market = City.IsSet() && World.GetCities().Find(City) && World.GetCities().Find(City)->Civilization == CivHandle ? City : Capital;
			for (FItemHandle I : Held)   // L9c 交易第二轮：用不上的挂集市寄卖（原来交回首都库）；已经挂着的不动
			{
				if (Keep.Contains(I)) { XWDiag::Count(TEXT("AppeasementReturn"), Kept, CivHandle.Index); continue; }
				if (KeepOwn.Contains(I)) { XWDiag::Count(TEXT("AppeasementReturn"), TEXT("KeptOwn"), CivHandle.Index); continue; }
				if (XWMarket::IsConsigned(World, I) || XWCommerce::IsOnAuction(World, I) || !XWMarket::CheckConsign(World, H, I, Market, false).bOk) { continue; }
				XWDiag::Count(TEXT("AppeasementReturn"), Unsure.Contains(I) ? TEXT("ConsignedUnsure") : TEXT("Consigned"), CivHandle.Index);
				FXWCommand C;
				C.Verb = ECommandVerb::MarketConsign;
				C.Issuer = H;
				C.Item = I;
				C.City = Market;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.Consign"), TEXT("Item"), FText::FromString(XWItems::Describe(World, I)));
				IssueOne(World, Stats, C);
			}
		}
	}

	// ---- 装术式（e3） ----

	/**
	 * 构筑术式槽空着的（重做落地 3c：凡人没有槽，信徒 1 · 司祭 2；在城里、在地图上都算）：本文明已解开、他还没装、过 `XWSkillSlots::CanEquip` 的构筑术式里，
	 * 按搭配打分挑一条装进第一个空槽（L9c 术式搭配；同分照术式表顺序）；每人每回合一条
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
			if (!P || P->Civilization != CivHandle || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			int32 Slot = INDEX_NONE;
			for (int32 S = 0; S < FMath::Min(GetSequenceConstructSlots(P->Rank), FPerson::SkillSlotCount); ++S) { if (P->SkillSlots[S].IsNone()) { Slot = S; break; } }
			if (Slot == INDEX_NONE) { continue; }
			// 按搭配打分（L9c 术式搭配；B6-20 改流派）：流派和他穿着的武器一样 +2（配装 +10%）；
			// 和他已装的同一类 −1（同类别重复）；同城的本国人已装着同一条 −1（同一回合重复施加会冲突）；同分照术式表顺序
			const FName WantSchool = XWAptitude::GetWeaponSchool(World, H);
			const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(H));
			FName Best;
			int32 BestScore = MIN_int32;
			for (FName Skill : Known)
			{
				bool bHave = false;
				for (int32 S = 0; S < FPerson::SkillSlotCount; ++S) { bHave |= P->SkillSlots[S] == Skill; }
				if (bHave || XWSkillSlots::CanEquip(World, H, Slot, Skill) != ESkillSlotResult::Ok) { continue; }
				const FNeutralSkillDef* D = XWNeutralSkills::Find(Skill);
				if (!D) { continue; }
				int32 Score = !WantSchool.IsNone() && D->School == WantSchool ? 2 : 0;
				for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
				{
					const FNeutralSkillDef* Mine = P->SkillSlots[S].IsNone() ? nullptr : XWNeutralSkills::FindAny(P->SkillSlots[S]);
					if (Mine && Mine->Kind == D->Kind) { --Score; break; }
				}
				for (FPersonHandle Mate : Home ? Home->Citizens : TArray<FPersonHandle>())
				{
					const FPerson* M = Mate != H ? World.GetEntities().FindPerson(Mate) : nullptr;
					bool bSame = false;
					for (int32 S = 0; M && S < FPerson::SkillSlotCount; ++S) { bSame |= M->SkillSlots[S] == Skill; }
					if (bSame) { --Score; break; }
				}
				if (Score > BestScore) { Best = Skill; BestScore = Score; }
			}
			if (!Best.IsNone())
			{
				const FName Skill = Best;
				const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
				FXWCommand C;
				C.Verb = ECommandVerb::SlotSkill;
				C.Issuer = H;
				C.Slot = Slot;
				C.Id = Skill;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.SlotSkill"), TEXT("Slot"), XWText::Int(Slot + 1), TEXT("Skill"), FText::FromString(Def ? Def->Name : Skill.ToString()));
				IssueOne(World, Stats, C);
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

	/** 穿在他身上实际加多少（L9c 装备适性：加值 × 他那一类的适性倍数）；换装、买、寄卖、拍卖出价都按它比 */
	float EquipValueFor(const FXWWorld& World, FPersonHandle H, FItemHandle Item)
	{
		const FItemInstance* It = World.Items.Find(Item);
		return It ? EquipValue(World, Item) * XWAptitude::GetGearMultiplier(World, H, *It) : 0.0f;
	}

	/**
	 * 穿装备（L9c 交易第二轮起不再从首都库白发）：在集市买比穿着的好的；身上带着、比穿着的好就换上；身上带着、比穿着的差的挂集市寄卖或卖给城
	 */
	void EquipFromVault(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		if (!Civ || !Capital.IsSet()) { return; }
		const XWMarket::FListedCacheScope ListedCache;   // 集市清单每城只算一次（L9c 地图 M4）
		const XWTastes::FNeedCacheScope NeedCache;   // 估价时「本国有没有人用得上」每件只算一次（性能，L9c 货物流通收拢）
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 在集市买（三级交易，L8c6b）：这一格没穿或穿的比集市上买得起的差，个人目标不是敛财
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
			for (EEquipSlot Slot : { EEquipSlot::Weapon, EEquipSlot::Armor })
			{
				float Price = 0.0f;
				const FItemHandle Worn = P->EquipSlots[(int32)Slot];
				// 这一格还空着：钱 ≥ 价钱 × `GearEmptySlotReserve`（1）就买；穿着了想换更好的照「项目留钱倍数」（L9c 货物流通收拢：b50l 国库堆着装备没人买得起）
				const FItemHandle Item = BestBuyable(World, H, Slot, &Price, Worn.IsSet() ? -1.0f : XWAIRules::GetThreshold(TEXT("GearEmptySlotReserve")));
				if (!Item.IsSet() || EquipValueFor(World, H, Item) <= (Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f)) { continue; }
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
			if (const FPerson* Who = World.GetEntities().FindPerson(H); !Who || !XWLifeStage::IsAdult(*Who)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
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
				if (EquipValueFor(World, H, Item) <= (Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f) || XWEquip::CanEquip(World, H, Item) != EEquipResult::Ok) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::Equip;
				C.Issuer = H;
				C.Item = Item;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.EquipOwn"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Value"), XWText::Num(EquipValueFor(World, H, Item), 1));
				IssueOne(World, Stats, C);
			}
		}
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 身上带着、比穿着的差的装备卖给城（L8c6b）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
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
				if (!Worn.IsSet() || EquipValueFor(World, H, Item) > EquipValueFor(World, H, Worn) || XWMarket::IsConsigned(World, Item)) { continue; }   // 穿着的更好（按适性折算）：这件不合身就寄卖
				const FCityHandle Here = World.GetCities().GetCityOf(H);
				const FCityHandle Market = Here.IsSet() && World.GetCities().Find(Here)->Civilization == CivHandle ? Here : Capital;
				if (XWMarket::CheckConsign(World, H, Item, Market, false).bOk)   // 寄卖（九成归自己），比卖给城（五成）划算（L9c 交易第二轮）
				{
					FXWCommand K;
					K.Verb = ECommandVerb::MarketConsign;
					K.Issuer = H;
					K.Item = Item;
					K.City = Market;
					K.Reason = XWText::Fmt(TEXT("Rule.Why.Consign"), TEXT("Item"), FText::FromString(Def->Name));
					IssueOne(World, Stats, K);
					continue;
				}
				if (!XWMarket::CheckSell(World, H, Item).bOk) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::MarketSell;
				C.Issuer = H;
				C.Item = Item;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketSell"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(XWMarket::GetBuyback(World, XWMarket::GetMarketOf(World, H), Item))));
				IssueOne(World, Stats, C);
			}
		}
		// 首都库里的装备不再白发给人（L9c 交易第二轮，用户定 2：装备走人与人之间的买卖；玩家要集中赏一批照样能下赐物敕令）：全挂集市
	}

	// ---- 派人那棵树的叶子（AI g3b：原来 RunPeople 开头依次调的 11 个函数，顺序由 Content/XW/Data/AI/Dispatch.json 定） ----

	/** 探索点的一队：这座城里空着的成年人（不是王、城主、专家、留着的人，手上没有工作与差事），四维平均高的领头；队友不恨领头的人；人数 = 难度 + 1（不超过上限与这座城能派的） */
	void PickExploreTeam(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, FPersonHandle King, int32 Difficulty, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		TArray<TPair<FPersonHandle, float>> Pool;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City)) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || World.Errands.Walks.Contains(H) || XWErrands::IsBusy(World, H)) { continue; }
			Pool.Add({ H, ExplorerScore(*P, NAME_None) * JobLean(World, H, EPersonJobKind::Explore) });
		}
		Algo::StableSortBy(Pool, [](const TPair<FPersonHandle, float>& X) { return -X.Value; });
		const int32 Size = FMath::Min3(FMath::Max(1, Difficulty + 1), FMath::Max(1, XWExploration::GetParams().MaxTeam), DispatchRoom(World, CityHandle, City));
		for (const TPair<FPersonHandle, float>& X : Pool)
		{
			if (Out.Num() >= Size) { break; }
			if (Out.Num() > 0 && (XWNetwork::Get(World, FNetNode::Of(X.Key), TEXT("Hatred"), FNetNode::Of(Out[0])) >= XWParams::Get<FEdictParams>().TeamRefuseLine)) { continue; }   // 不肯跟他去（同敕令的关卡）
			Out.Add(X.Key);
		}
	}

	/**
	 * 探索主动找（第一版落地 L8c6-4，探索卡新设计）：本国发现了、没探完、没人在探的探索点（神迹归闯神迹那片叶子，海渊走不到）里，
	 * 按 估计打赢的几率 ÷（1 + 距离 ÷ 10）挑一处，王下「差遣·探索」敕令，队从离它最近的城出（在城里就能派，探索带着出城）；
	 * 一处都没有、在外面的队与手里的图也没有时，从首都派一个人去没见过的地方（自动探索）。挂「秘藏神启」是城主的项目（已有）
	 */
	void ExploreInitiative(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		if (!Civ || !King.IsSet() || !World.GetEntities().FindPerson(King) || LeftToDuty(World, CivHandle)) { return; }   // 职守「探索」才派（两个入口梳理 T2）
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
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);

		bool bAnySite = false;
		const FExploreSite* Best = nullptr;
		TArray<FPersonHandle> BestTeam;
		float BestScore = -1.0f, BestChance = 0.0f;
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			if (S.Kind == EExploreSiteKind::Wonder || S.bDone || S.Errand != INDEX_NONE || !XWExploration::IsKnownBy(S, CivHandle)) { continue; }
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
			if (!From || Dist > Range) { continue; }
			TArray<FPersonHandle> Team;
			PickExploreTeam(World, FromHandle, *From, King, S.Difficulty, Team);
			if (Team.Num() == 0) { continue; }
			const float Chance = XWExploration::EstimateChance(World, S.Id, Team);
			if (Chance < MinChance) { continue; }
			const float Score = Chance / (1.0f + (float)Dist / 10.0f);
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
				TEXT("Chance"), XWText::Num(BestChance * 100.0f));
			const FName Kind = GetExploreSiteKindId(Best->Kind);
			FSendContext& Ctx = SendContext();
			if (Ctx.Collect)   // 只列候选（T1）
			{
				XWRules::FExpandCandidate& X = Ctx.Collect->AddDefaulted_GetRef();
				X.Edict = E.Id;
				X.Team = BestTeam;
				X.Tiles.Add(E.Tile);
				X.Why = E.Reason;
				return;
			}
			if (Ctx.Budget == 0) { return; }
			E.Delegate = Ctx.Delegate;   // 经手人（T3）；讨价还价不再替玩家答（T8）
			FCommandResult Result = XWAIDecisions::IssueAsKing(World, E);
			if (Result.bOk) { ++Ctx.Sent; if (Ctx.Budget > 0) { --Ctx.Budget; } }
			++Stats.Issued;
			if (Result.bOk) { ++Stats.Succeeded; }
			XWDiag::Count(TEXT("ExploreInitiative"), FName(*(FString(TEXT("Site.")) + Kind.ToString() + TEXT(".") + (Result.bOk ? FString(TEXT("Ok")) : Result.Code))), CivHandle.Index);
			return;
		}
		if (bAnySite || Running > 0 || HeldMapCount(World, CivHandle) > 0) { return; }
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)   // 已经有人在探路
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

	/**
	 * 寻访邻国（2.0 落地 B8-4，世界构造第十二节 1；机构每年办事 `Duty.SeekNeighbors`，外交与宗教部）：
	 * 首都 `SeekNeighborDistance` 格内有还没认识的国，就从首都派一个人朝它离首都最近的城走（一年 Count 人，已经在路上的算进去）；走进对方领土就认识
	 */
	void SeekNeighborsDuty(FXWWorld& World, FCivilizationHandle CivHandle, FPersonHandle Doer, int32 Count)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCityHandle CapitalHandle = World.GetCities().GetCapitalOf(CivHandle);
		const FCity* Capital = World.GetCities().Find(CapitalHandle);
		if (!Civ || !Capital) { return; }
		int32 Going = 0;
		TSet<FCivilizationHandle> Sought;
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)
		{
			const FPerson* P = World.GetEntities().FindPerson(J.Key);
			const FCity* T = J.Value.Id == SeekNeighborJobId ? World.GetCities().Find(J.Value.TargetCity) : nullptr;
			if (P && T && P->Civilization == CivHandle) { ++Going; Sought.Add(T->Civilization); }
		}
		const int32 Range = World.DiplomacyParams.SeekNeighborDistance;
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		FRuleStats Stats;
		while (Going < Count && DispatchRoom(World, CapitalHandle, *Capital) >= 2)   // 同探路：不占最后一个外派名额
		{
			FCityHandle Target;
			int32 Best = Range + 1;
			for (FCityHandle H : All)   // 注册表序：同距离取前面的
			{
				const FCity* C = World.GetCities().Find(H);
				if (!C || C->Civilization == CivHandle || Sought.Contains(C->Civilization) || XWDiplomacy::Knows(World, CivHandle, C->Civilization)) { continue; }
				const int32 D = World.GetGrid().GetDistance(C->CenterTile, Capital->CenterTile);
				if (D < Best) { Best = D; Target = H; }
			}
			if (!Target.IsSet()) { return; }
			const FPersonHandle Who = PickWorker(World, *Capital, *Civ, World.GetRulerOf(CivHandle), EPersonJobKind::Scout);
			if (!Who.IsSet()) { return; }
			FPersonJob Job;
			Job.Kind = EPersonJobKind::Scout;
			Job.Id = SeekNeighborJobId;
			Job.Home = CapitalHandle;
			Job.TargetCity = Target;
			Job.SinceTurn = World.GetCurrentTurn();
			if (!SendOut(World, Stats, Who, Job, XWText::Str(TEXT("Rule.Why.SeekNeighbor")))) { return; }
			XWDiag::Count(TEXT("ExploreInitiative"), TEXT("SeekNeighbor"), CivHandle.Index);
			Sought.Add(World.GetCities().Find(Target)->Civilization);
			++Going;
		}
	}

	struct FSeekRegistrar { FSeekRegistrar() { XWInstitutions::RegisterDuty(TEXT("Duty.SeekNeighbors"), &SeekNeighborsDuty); } } GSeekNeighbors;

	// --- 内容审核第 4 批：传教、探索、驻守由办这件事的人每年办（Count、偏近、偏本党先不接，见方案第九节）---
	void StaffGarrisons(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);   // 定义在后面（派人树的驻守）
	/** 职守办一年（两个入口梳理 T2、T3）：经手人记主事或被指派的人，派了几队记 [XW.AI] Duty <职守>.<几队> */
	template <typename F>
	void RunDuty(FCivilizationHandle Civ, FPersonHandle Doer, const TCHAR* Name, F&& Body)
	{
		FSendContext& Ctx = SendContext();
		TGuardValue<bool> Guard(DutyRunning(), true);
		TGuardValue<FPersonHandle> Who(Ctx.Delegate, Doer);
		const int32 Before = Ctx.Sent;
		Body();
		XWDiag::Count(TEXT("Duty"), FName(*FString::Printf(TEXT("%s.%d"), Name, Ctx.Sent - Before)), Civ.Index);
	}
	/** 开拓类职守在回合里办（两个入口梳理 T9 修：原来派人树在人行动之前派，挪到年头 TickYear 以后城里的人已排进岗位、外派的量掉一半）：
	 *  在派人树原来那几片的位置，找这件职守现在办事的人（指派专人或接手机构的主事），由他经手照原来的挑法派；没人就不办 */
	template <typename F>
	void RunFieldDuty(const FXWWorld& World, FCivilizationHandle Civ, const TCHAR* Duty, const TCHAR* Name, F&& Body)
	{
		int32 Count = 1;
		const FPersonHandle Doer = XWInstitutions::GetDutyDoer(World, Civ, Duty, &Count);
		if (!Doer.IsSet()) { return; }
		RunDuty(Civ, Doer, Name, [&]() { Body(Count); });
	}
	void FieldFoundCity(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats) { RunFieldDuty(World, Civ, TEXT("Duty.FoundCity"), TEXT("FoundCity"), [&](int32) { DispatchSettler(World, Civ, Stats); }); }
	void FieldExplore(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats) { RunFieldDuty(World, Civ, TEXT("Duty.Explore"), TEXT("Explore"), [&](int32) { DispatchExplorers(World, Civ, Stats); }); }
	void FieldExploreSites(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats) { RunFieldDuty(World, Civ, TEXT("Duty.Explore"), TEXT("ExploreSites"), [&](int32) { ExploreInitiative(World, Civ, Stats); }); }
	void FieldTrial(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats) { RunFieldDuty(World, Civ, TEXT("Duty.Trial"), TEXT("Trial"), [&](int32) { DispatchTrialTeam(World, Civ, Stats); }); }
	void FieldPreach(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats)
	{
		RunFieldDuty(World, Civ, TEXT("Duty.Preach"), TEXT("Preach"), [&](int32 Count)
		{
			for (int32 I = 0; I < FMath::Max(1, Count); ++I)
			{
				const int32 Before = SendContext().Sent;
				DispatchPreachers(World, Civ, Stats);
				if (SendContext().Sent == Before) { break; }
			}
		});
	}
	/** 救人：① 在外的人看见倒下的同胞自己去（个人的事），再 ② 职守「救人」从城里派 */
	void FieldRescue(FXWWorld& World, FCivilizationHandle Civ, FRuleStats& Stats)
	{
		DispatchRescuers(World, Civ, Stats);
		RunFieldDuty(World, Civ, TEXT("Duty.Rescue"), TEXT("Rescue"), [&](int32) { DispatchRescuers(World, Civ, Stats); });
	}
	/** 年头不办（在回合里办，见上）：登记它们只为让「有人办」、接手与诊断照常 */
	void FieldDutyInTurn(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count) { (void)World; (void)Civ; (void)Doer; (void)Count; }
	void GarrisonDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		(void)Doer; (void)Count;
		FRuleStats Stats;
		StaffGarrisons(World, Civ, Stats);
	}
	void CapitalBuildDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		(void)World; (void)Civ; (void)Doer; (void)Count;   // 有人负责时首都照规划排产（DecideProduction 读 HasDutyDoer）；登记它只为让「有人办」成立
	}
	struct FDutyRegistrarK4
	{
		FDutyRegistrarK4()
		{
			XWInstitutions::RegisterDuty(TEXT("Duty.Preach"), &FieldDutyInTurn);
			XWInstitutions::RegisterDuty(TEXT("Duty.Explore"), &FieldDutyInTurn);
			XWInstitutions::RegisterDuty(TEXT("Duty.Garrison"), &GarrisonDuty);
			XWInstitutions::RegisterDuty(TEXT("Duty.CapitalBuild"), &CapitalBuildDuty);
			XWInstitutions::RegisterDuty(TEXT("Duty.FoundCity"), &FieldDutyInTurn);
			XWInstitutions::RegisterDuty(TEXT("Duty.Trial"), &FieldDutyInTurn);
			XWInstitutions::RegisterDuty(TEXT("Duty.Rescue"), &FieldDutyInTurn);
		}
	} GDutyRegistrarK4;

	struct FDispatchTreeContext
	{
		FXWWorld& World;
		FCivilizationHandle Civ;
		FRuleStats& Stats;
	};

	// ---- 交易与拍卖（第一版落地 L9c T3 ~ T5，2026-10-30 用户定；需求表的数在 AIRules.csv 的 Trade* 行）----

	/** 加上这件安抚物，他这一次晋升就凑得齐（安抚物之前的几关都过了；没加之前凑不齐）。东西不在他手上也能问 */
	bool PromotesIfAdded(const FXWWorld& World, FPersonHandle Person, FItemHandle Item)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		const FCityHandle City = World.GetCities().GetCityOf(Person);
		if (!P || P->IsMonster() || !City.IsSet() || XWSequence::GetPathwayOf(World, Person).IsNone()) { return false; }
		if (XWSequence::CanPromote(World, Person, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { return false; }
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(P->Civilization), Stock);
		Stock.Sort();
		if (PickPromotionItems(World, Person, *P, Stock).Num() > 0) { return false; }   // 已经凑得齐
		Stock.Add(Item);
		return PickPromotionItems(World, Person, *P, Stock).Contains(Item);
	}

	/** 缺两件时（L9c 货不够 ③）：加上 Item 和 Other 两件就凑得齐，而且两件都用得上。Base 是首都国库排好序的库存（调用方整理一次，性能） */
	bool PromotesIfAddedPair(const FXWWorld& World, FPersonHandle Person, FItemHandle Item, FItemHandle Other, const TArray<FItemHandle>& Base)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		if (!P || Item == Other) { return false; }
		TArray<FItemHandle> Stock = Base;
		Stock.Add(Item);
		Stock.Add(Other);
		const TArray<FItemHandle> Picked = PickPromotionItems(World, Person, *P, Stock);
		return Picked.Contains(Item) && Picked.Contains(Other);
	}

	/** 这个文明有没有这种奇珍（领土里改良了的，或国库里至少一份；同安宁的读法） */
	bool HasLuxuryKind(const FXWWorld& World, FCivilizationHandle Civ, FName Lux)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (C && C->GetStockpile(Lux) >= 1.0f) { return true; }
		TSet<FName> Kinds;
		XWSerenity::GetCivilizationLuxuries(Civ, World, Kinds);
		return Kinds.Contains(Lux);
	}

	/** 打一件装备最多要几份奇珍（装备表 LuxuryUnits 的最大值） */
	int32 CraftLuxuryUnits()
	{
		int32 Most = 0;
		for (const FEquipmentDef& D : XWEquipment::GetAll()) { Most = FMath::Max(Most, D.LuxuryUnits); }
		return Most;
	}

	/** 需求表的一条：出价上限 = 估价 × Mult；拿什么付；买来送谁 */
	struct FTradeNeed
	{
		float Mult = 0.0f;
		EAuctionPurse Purse = EAuctionPurse::Own;
		FPersonHandle Recipient;
		FName Why;
	};

	void TakeNeed(FTradeNeed& Best, float Mult, EAuctionPurse Purse, FName Why, FPersonHandle Recipient = FPersonHandle())
	{
		if (Mult > Best.Mult) { Best.Mult = Mult; Best.Purse = Purse; Best.Why = Why; Best.Recipient = Recipient; }
	}

	/**
	 * 需求表（L9c T3，用户定）：这个王或城主对这件拍品要到什么程度，取最高的一条——
	 * 自己晋升 2.0 · 在乎的人晋升 1 + 在乎度 ÷ 100（自己的钱，买了送他）· 王：本国有人能升 1.5（城的钱）· 自己换装 1 + 好多少（封顶）·
	 * 打造缺料 1.3（奇珍有一些、不够打一件）· 王：国里没有的奇珍种类 1 + 安宁 × 0.2 · 城主：城里有人喜欢、国里没有的奇珍 1 + 喜欢的人数 × 0.05 ·
	 * 国：没有的图纸 D 1.0 ~ A 2.0（城的钱）· 敛财：低于估价 × 0.8 的都要（自己的钱）
	 */
	FTradeNeed GetLotNeed(const FXWWorld& World, FPersonHandle H, const FAuctionLot& Lot, const TArray<FPersonHandle>& Cared)
	{
		FTradeNeed Best;
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return Best; }
		const FCivilizationHandle Civ = P->Civilization;
		const bool bKing = World.GetRulerOf(Civ) == H;
		const FCityHandle Mine = XWCommerce::GetGovernedCity(World, H);
		if (Lot.Kind == EAuctionLotKind::Item)
		{
			const FItemInstance* It = World.Items.Find(Lot.Item);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def) { return Best; }
			if (Def->Category == XWItems::GetAppeasementCategory())
			{
				if (PromotesIfAdded(World, H, Lot.Item)) { TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedSelfPromote")), EAuctionPurse::Own, TEXT("SelfPromote")); }
				for (FPersonHandle C : Cared)
				{
					if (PromotesIfAdded(World, C, Lot.Item)) { TakeNeed(Best, 1.0f + XWBonds::GetCare(World, H, C) * XWAIRules::GetThreshold(TEXT("TradeNeedCarePerPoint")), EAuctionPurse::Own, TEXT("CarePromote"), C); }
				}
				if (bKing && Best.Mult < XWAIRules::GetThreshold(TEXT("TradeNeedCivPromote")))
				{
					const FCivilization* C = World.GetEntities().FindCivilization(Civ);
					for (FPersonHandle X : C ? C->People : TArray<FPersonHandle>())
					{
						if (PromotesIfAdded(World, X, Lot.Item)) { TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedCivPromote")), EAuctionPurse::City, TEXT("CivPromote")); break; }
					}
				}
			}
			else if (const FEquipmentDef* Gear = XWEquipment::Find(It->DefId))
			{
				const FItemHandle Worn = P->EquipSlots[(int32)Gear->Slot];
				const float Old = Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f, New = EquipValueFor(World, H, Lot.Item);   // 按适性折算（L9c 装备适性）
				if (New > Old) { TakeNeed(Best, FMath::Min(XWAIRules::GetThreshold(TEXT("TradeNeedGearMax")), 1.0f + (New - Old) / FMath::Max(1.0f, Old)), EAuctionPurse::Own, TEXT("Gear")); }
			}
			else if (FName Skill; XWSkillResearch::IsCopy(World, Lot.Item, &Skill))
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				TArray<FItemHandle> Have;
				XWSkillResearch::GetStoredCopies(World, Civ, Have);
				const bool bHaveCopy = Have.ContainsByPredicate([&World, Skill](FItemHandle X) { FName S; return XWSkillResearch::IsCopy(World, X, &S) && S == Skill; });
				if (C && !XWSkillResearch::HasBlueprint(*C, Skill) && !bHaveCopy)
				{
					TakeNeed(Best, 1.0f + XWSkillResearch::GetGradeIndex(Skill) * XWAIRules::GetThreshold(TEXT("TradeNeedBlueprintPerGrade")), EAuctionPurse::City, TEXT("Blueprint"));
				}
			}
			if (Best.Mult <= 0.0f && XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth") && XWItems::CanMoveTo(World, Lot.Item, FItemLocation::HeldBy(H)))   // 敛财：便宜就收
			{
				TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedHoard")), EAuctionPurse::Own, TEXT("Hoard"));
			}
		}
		else if (Lot.Kind == EAuctionLotKind::Luxury)
		{
			if (!HasLuxuryKind(World, Civ, Lot.Thing))
			{
				if (bKing)
				{
					const FResourceDefinition* Res = XWResources::Find(Lot.Thing);
					TakeNeed(Best, 1.0f + (Res ? Res->Serenity : 0.0f) * XWAIRules::GetThreshold(TEXT("TradeNeedLuxuryPerSerenity")), EAuctionPurse::City, TEXT("LuxuryKind"));
				}
				const FCity* City = World.GetCities().Find(Mine);
				int32 Likers = 0;
				for (FPersonHandle X : City ? City->Citizens : TArray<FPersonHandle>()) { if (XWInterests::GetTaste(World, X, XWInterests::Find(Lot.Thing)) > 0.0f) { ++Likers; } }
				if (Likers > 0) { TakeNeed(Best, 1.0f + Likers * XWAIRules::GetThreshold(TEXT("TradeNeedLikerShare")), EAuctionPurse::City, TEXT("LuxuryLiked")); }
			}
			else
			{
				const FCivilization* C = World.GetEntities().FindCivilization(Civ);
				if (bKing && C && C->GetStockpile(Lot.Thing) < CraftLuxuryUnits()) { TakeNeed(Best, XWAIRules::GetThreshold(TEXT("TradeNeedCraftLack")), EAuctionPurse::City, TEXT("CraftLack")); }
			}
		}
		return Best;
	}

	/** 这个文明能参加拍卖会的人：王，再是各城城主（城登记序；主角不算，他自己下令） */
	void GetAuctionJoiners(const FXWWorld& World, FCivilizationHandle CivHandle, TArray<FPersonHandle>& Out)
	{
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		if (King.IsSet()) { Out.Add(King); }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle City : Cities)
		{
			const FPersonHandle G = XWGovernor::GetGovernor(World, City);
			if (G.IsSet()) { Out.AddUnique(G); }
		}
		Out.RemoveAll([&World](FPersonHandle H) { const FPerson* P = World.GetEntities().FindPerson(H); return !P || P->bProtagonist || !XWLifeStage::IsAdult(*P) || !XWCommerce::CanJoin(World, H, EAuctionPurse::Own); });   // 年幼的王、城主不交拍品、不出价（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
	}

	/**
	 * 交拍品（L9c T5，供给）：年头那一回合，每人照「用不上的」交，交满一场的件数为止——
	 * 城库里的图纸抄本（在本国库里的都是本国已有的）；王：国库里奇珍超过「留几份」的那几份（一种一件）；
	 * 城库里的安抚物、装备：不留给晋升（`ReservedForPromotion`）、本国没人用得上（`IsNeededInCiv`）；身上带着、比穿着的差的装备（自己的）
	 */
	void SubmitLots(FXWWorld& World, FCivilizationHandle CivHandle, const TArray<FPersonHandle>& Joiners, FRuleStats& Stats)
	{
		const int32 Cap = XWCommerce::GetParams().AuctionLotsPerSeller;
		const int32 Keep = FMath::Max(1, (int32)XWAIRules::GetThreshold(TEXT("TradeLuxuryKeep")));
		for (FPersonHandle H : Joiners)
		{
			auto Count = [&World, H]() { return World.Commerce.Lots.FilterByPredicate([H](const FAuctionLot& L) { return L.Seller == H; }).Num(); };
			auto Try = [&World, &Stats, H](EAuctionPurse Purse, FItemHandle Item, FName Thing, int32 Units)
			{
				if (!XWCommerce::CheckSubmit(World, H, Purse, Item, Thing, Units).bOk) { return; }
				FXWCommand C;
				C.Verb = ECommandVerb::AuctionSubmit;
				C.Issuer = H;
				C.Slot = (int32)Purse;
				C.Item = Item;
				C.Id = Thing;
				C.Amount = (float)Units;
				FAuctionLot Probe;
				Probe.Kind = Item.IsSet() ? EAuctionLotKind::Item : EAuctionLotKind::Luxury;
				Probe.Item = Item;
				Probe.Thing = Thing;
				Probe.Units = Units;
				C.Reason = XWText::Fmt(TEXT("Rule.Why.AuctionSubmit"), TEXT("Item"), FText::FromString(XWCommerce::DescribeLot(World, Probe)));
				IssueOne(World, Stats, C);
			};
			const FCityHandle City = XWCommerce::GetGovernedCity(World, H);
			const FCity* CityData = World.GetCities().Find(City);
			if (!CityData) { continue; }
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, City, Stock);
			Stock.Sort();
			for (FItemHandle Item : Stock) { if (Count() < Cap && XWSkillResearch::IsCopy(World, Item)) { Try(EAuctionPurse::City, Item, NAME_None, 0); } }
			if (CityData->bIsCapital)
			{
				const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
				TArray<TPair<FName, float>> Lux;
				for (const TPair<FName, float>& S : Civ ? Civ->ResourceStockpile : TMap<FName, float>())
				{
					const FResourceDefinition* Res = XWResources::Find(S.Key);
					if (Res && Res->Class == EResourceClass::Luxury && S.Value >= Keep + 1) { Lux.Add(S); }
				}
				Lux.Sort([](const TPair<FName, float>& A, const TPair<FName, float>& B) { return A.Value != B.Value ? A.Value > B.Value : A.Key.LexicalLess(B.Key); });
				for (const TPair<FName, float>& S : Lux)
				{
					const bool bListed = World.Commerce.Lots.ContainsByPredicate([&S, CivHandle](const FAuctionLot& L) { return L.Kind == EAuctionLotKind::Luxury && L.Civ == CivHandle && L.Thing == S.Key; });
					if (Count() < Cap && !bListed) { Try(EAuctionPurse::City, FItemHandle(), S.Key, FMath::FloorToInt(S.Value) - Keep); }
				}
			}
			const TSet<FItemHandle> Reserved = ReservedForPromotion(World, CivHandle, Stock);
			for (FItemHandle Item : Stock)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (Count() >= Cap || !Def || Reserved.Contains(Item) || XWCommerce::IsOnAuction(World, Item)) { continue; }
				if (Def->Category != XWItems::GetAppeasementCategory() && Def->Category != XWItems::GetEquipmentCategory()) { continue; }
				if (XWTastes::IsNeededInCiv(World, CivHandle, Item)) { continue; }
				Try(EAuctionPurse::City, Item, NAME_None, 0);
			}
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, H, Held);
			Held.Sort();
			const FPerson* P = World.GetEntities().FindPerson(H);
			for (FItemHandle Item : Held)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Gear = It ? XWEquipment::Find(It->DefId) : nullptr;
				if (Count() >= Cap || !Gear || !P) { continue; }
				const FItemHandle Worn = P->EquipSlots[(int32)Gear->Slot];
				if (Worn.IsSet() && EquipValueFor(World, H, Item) <= EquipValueFor(World, H, Worn)) { Try(EAuctionPurse::Own, Item, NAME_None, 0); }
			}
		}
	}

	/**
	 * 出价（L9c T5）：开拍那一回合，每件别国的拍品，本国能参加的人里需要最高的那一个出价（一国只出一个价，自家人不抬价）：
	 * 出价 = min(估价 × 需要倍数, 那种钱 × 「出价最多用几成」)，够起拍价才出
	 */
	void PlaceBids(FXWWorld& World, FCivilizationHandle CivHandle, const TArray<FPersonHandle>& Joiners, FRuleStats& Stats)
	{
		const float Share = XWAIRules::GetThreshold(TEXT("TradeBidGoldShare"));
		const float CareLine = XWAIRules::GetThreshold(TEXT("TradeCareLine"));
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		TMap<FPersonHandle, TArray<FPersonHandle>> CaredBy;   // 每人在乎的本国人（在乎度够线）
		for (FPersonHandle H : Joiners)
		{
			TArray<FPersonHandle>& List = CaredBy.Add(H);
			for (FPersonHandle X : Civ->People) { if (X != H && XWBonds::GetCare(World, H, X) >= CareLine) { List.Add(X); } }
		}
		const TArray<FAuctionLot> Lots = World.Commerce.Lots;
		for (const FAuctionLot& Lot : Lots)
		{
			if (Lot.Civ == CivHandle) { continue; }
			const float Value = XWCommerce::GetLotValue(World, Lot);
			FPersonHandle BestWho;
			FTradeNeed Best;
			for (FPersonHandle H : Joiners)
			{
				const FTradeNeed N = GetLotNeed(World, H, Lot, CaredBy.FindRef(H));
				if (N.Mult > Best.Mult) { Best = N; BestWho = H; }
			}
			if (!BestWho.IsSet()) { continue; }
			const FCityHandle City = XWCommerce::GetGovernedCity(World, BestWho);
			const float Gold = XWHoldings::Get(World, Best.Purse == EAuctionPurse::Own ? FHolder::OfPerson(BestWho) : FHolder::OfCity(City), EYieldType::Gold);
			const float Amount = FMath::FloorToFloat(FMath::Min(Value * Best.Mult, Gold * Share));
			if (Amount < XWCommerce::GetReserve(World, Lot)) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::AuctionBid;
			C.Issuer = BestWho;
			C.Slot = Lot.Id;
			C.Tile = (int32)Best.Purse;
			C.Amount = Amount;
			C.Target = Best.Recipient;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.AuctionBid"), TEXT("Item"), FText::FromString(XWCommerce::DescribeLot(World, Lot)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Amount)),
				TEXT("Why"), FText::FromString(XWText::Str(*(TEXT("Rule.Why.TradeNeed.") + Best.Why.ToString()))), TEXT("Times"), XWText::Num(Best.Mult, 2));
			IssueOne(World, Stats, C);
		}
	}

	/**
	 * 集市接需求（L9c T4）：自己晋升用得上的安抚物（加上就凑得齐），集市上的价 ≤ 估价 × 「自己晋升」倍数、自己的钱够就买；
	 * 换装那一条照旧在「穿装备」那片叶子里
	 */
	/** 首都库存里对得上「这条途径 × 这一阶配方」的安抚物（句柄序）；按道具摆放的版本缓存（2.0 落地 B10 性能） */
	TArray<FItemHandle> CapitalBucket(const FXWWorld& World, FCivilizationHandle Civ, FName Pathway, const FSequencePromotionDef& Cost)
	{
		struct FBucketCache { const FXWWorld* World = nullptr; uint32 Version = 0; TMap<TTuple<FCivilizationHandle, FName, const FSequencePromotionDef*>, TArray<FItemHandle>> Buckets; };
		static FBucketCache Cache;
		if (Cache.World != &World || Cache.Version != XWItems::GetPlacementVersion()) { Cache.World = &World; Cache.Version = XWItems::GetPlacementVersion(); Cache.Buckets.Reset(); }
		const TTuple<FCivilizationHandle, FName, const FSequencePromotionDef*> Key(Civ, Pathway, &Cost);
		if (const TArray<FItemHandle>* Hit = Cache.Buckets.Find(Key)) { return *Hit; }
		TArray<FItemHandle> Out;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(Civ), Out);
		Out.Sort();
		Out.RemoveAll([&World, &Pathway, &Cost](FItemHandle I)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return !Def || Def->Category != XWItems::GetAppeasementCategory() || !XWSequence::FitsPromotion(Pathway, Cost, *It);
		});
		Cache.Buckets.Add(Key, Out);
		return Out;
	}

	void BuyForPromotion(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		XW_DIAG_SCOPE("Trade: BuyForPromotion");   // 性能取样（L9c 货物流通收拢）
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ || Civ->People.Num() == 0) { return; }
		const float Times = XWAIRules::GetThreshold(TEXT("TradeNeedSelfPromote"));
		// 一国只整理一次（L9c 地图 M4 性能）：本国能远程买的集市（全国集市：本国、同盟、开放边界）上的安抚物、价钱、估价；外国加价对一国的人都一样
		struct FOffer { FItemHandle Item; float Price; };
		TArray<FOffer> Offers;
		{
			XW_DIAG_SCOPE("Trade: BuyForPromotion offers");   // 第 129 问：细分计时
			const FPersonHandle Probe = Civ->People[0];
			TArray<FCityHandle> Markets;
			XWMarket::GetMarketsFor(World, Probe, Markets);
			const int32 Reachable = Markets.Num();
			if (XWAging::IsNewYear(World))   // 别国集市上的完美、神话叶子每年年头看一次（任何一国都能买，用户 11-15 第 58 问乙；耗时：一国一年一次）
			{
				TArray<FCityHandle> All;
				World.GetCities().GetAllCities(All);   // 注册表序：确定
				for (FCityHandle C : All) { if (!Markets.Contains(C)) { Markets.Add(C); } }
			}
			for (int32 MI = 0; MI < Markets.Num(); ++MI)
			{
				const FCityHandle Market = Markets[MI];
				const FCity* M = World.GetCities().Find(Market);
				if (!M) { continue; }
				TArray<FItemHandle> Listed;
				XWMarket::GetListed(World, Market, Listed);
				for (FItemHandle Item : Listed)
				{
					const FItemInstance* It = World.Items.Find(Item);
					const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
					if (!Def || Def->Category != XWItems::GetAppeasementCategory()) { continue; }
					if (MI >= Reachable && !XWMarket::IsOpenGoods(World, Item)) { continue; }   // 够不着的集市只看对所有国开放的那两档
					const float Price = XWMarket::GetPrice(World, Market, Item, Probe);
					FDealItem D;
					D.Kind = (uint8)EDealItemKind::Item;
					D.Item = Item;
					if (Price < 0.0f || Price > XWDiplomacy::ValueDealItem(World, M->Civilization, CivHandle, D, false) * Times) { continue; }
					Offers.Add({ Item, Price });
				}
			}
		}
		if (Offers.Num() == 0) { return; }
		// 对得上「途径 × 这一阶」配方的报价下标（升序，挑法不变）：一组只筛一次（2.0 落地 B10：叶子放大成占位以后集市上几百件，每人逐件筛占「晋升买叶子」大半）
		TMap<TPair<FName, int32>, TArray<int32>> FitByGroup;
		TMap<TPair<FName, int32>, TArray<int32>> ByPriceOfGroup;   // 第 129 问第四步：年头配两件用，同一组按价排一次
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCityHandle Here = World.GetCities().GetCityOf(H);
			const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || !Here.IsSet() || Gold <= 0.0f) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			const FName Pathway = XWSequence::GetPathwayOf(World, H);
			const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
			if (Pathway.IsNone() || !Cost) { continue; }
			const TPair<FName, int32> GroupKey(Pathway, (int32)P->Rank);
			if (!FitByGroup.Contains(GroupKey))
			{
				TArray<int32>& Fill = FitByGroup.Add(GroupKey);
				for (int32 I = 0; I < Offers.Num(); ++I)
				{
					const FItemInstance* It = World.Items.Find(Offers[I].Item);
					if (It && XWSequence::FitsPromotion(Pathway, *Cost, *It)) { Fill.Add(I); }
				}
			}
			const TArray<int32>& Group = FitByGroup[GroupKey];
			bool bAny = false;   // 先用便宜的检查筛：买得起、对得上他这一阶的配方
			for (int32 I : Group)
			{
				if (World.Items.Find(Offers[I].Item) && Offers[I].Price <= Gold) { bAny = true; break; }
			}
			if (!bAny && P->Rank == ESequenceRank::Bishop && XWAging::IsNewYear(World) && XWDiag::IsOn() && XWSequence::CanPromote(World, H, Here, NAME_None, {}) == EBreakthroughResult::WrongAppeasementCount)
			{
				XWDiag::Count(TEXT("Leaf"), TEXT("NoOffer.Bishop"), CivHandle.Index);   // 条件链通查：主教只差叶子、集市上买不到合用的（一年记一次）
			}
			if (!bAny) { continue; }
			{
				XW_DIAG_SCOPE("Trade: BuyForPromotion CanPromote");   // 第 129 问：细分计时
				if (XWSequence::CanPromote(World, H, Here, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			}
			{   // 只给带上叶子就升得了（理性、神性、名额）的人买，不看信心（用户 11-16 第 72 问乙）：原来有信心但还升不了的也买，没用上就寄卖回去、别人再买，aqp 一局来回 14223 次
				const ESequenceRank Next = (ESequenceRank)((int32)P->Rank + 1);
				const float Thr = GetDivinityThreshold(Next);
				const bool bReady = P->ReasonCapacity + Cost->Count * XWAppeasement::GetTierStoredReason(Cost->Tier) >= Thr && P->GetHeldDivinity() >= Thr && XWSequence::HasQuotaOnPathway(World, Pathway, Next);
				if (!bReady) { XWDiag::Count(TEXT("Leaf"), TEXT("SkipNotReady"), CivHandle.Index); continue; }
			}
			XW_DIAG_SCOPE("Trade: BuyForPromotion fits and pick");   // 第 129 问：细分计时（到这个人的循环末尾）
			// 对得上他这一阶配方、他买得起的（第 129 问第四步：不再先对每一件都跑 CheckBuy；单件照组里的先后惰性判，年头配两件时才全建）
			auto Cheap = [&World, H, Gold](const FOffer& O) { const FItemInstance* It = World.Items.Find(O.Item); return It && O.Price <= Gold && !XWItems::IsAvailableTo(World, O.Item, H); };
			auto BuyOne = [&](const FOffer& O, const TCHAR* Key)
			{
				FXWCommand C;
				C.Verb = ECommandVerb::MarketBuy;
				C.Issuer = H;
				C.Item = O.Item;
				C.Reason = XWText::Fmt(Key, TEXT("Item"), FText::FromString(XWItems::Describe(World, O.Item)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(O.Price)));
				IssueOne(World, Stats, C);
			};
			bool bBought = false;
			// 首都国库每人只整理一次；「已经凑得齐」也只判一次（PromotesIfAdded 前面那几关调用方都查过了，性能，L9c b50m 第 400 回合这片 4.7 秒）
			// 只留对得上他这一阶配方的那一桶（途径 × 这一阶，2.0 落地 B10 性能）：晋升挑件本来就跳过别的，挑出来的不变
			TArray<FItemHandle> Base;
			Base = CapitalBucket(World, P->Civilization, Pathway, *Cost);
			TOptional<bool> AlreadyCache;   // 「已经凑得齐」只判一次，用到才判（原来 Fits 非空才判；Fits 空时本来也买不成，结果不变）
			auto Already = [&]() { if (!AlreadyCache.IsSet()) { AlreadyCache = PickPromotionItems(World, H, *P, Base).Num() > 0; } return AlreadyCache.GetValue(); };
			// 加上一件凑不凑得齐只看它的种类与档（挑法按档排、同种只用一件、新加的排在同档最后），同种同档只算一次
			TMap<TPair<FName, int32>, bool> AddedFits;
			auto CompletesWith = [&](FItemHandle Item) -> bool
			{
				if (Already()) { return false; }
				const FItemInstance* It = World.Items.Find(Item);
				if (!It) { return false; }
				const bool bInBase = Algo::BinarySearch(Base, Item) != INDEX_NONE;   // 挂在首都、本来就在库里的那件位置不同，不进缓存
				const TPair<FName, int32> Key(It->DefId, (int32)It->Tier);
				if (const bool* Hit = bInBase ? nullptr : AddedFits.Find(Key)) { return *Hit; }
				TArray<FItemHandle> Stock = Base;
				Stock.Add(Item);
				const bool bFits = PickPromotionItems(World, H, *P, Stock).Contains(Item);
				if (!bInBase) { AddedFits.Add(Key, bFits); }
				return bFits;
			};
			for (int32 I : Group)   // 加上这一件就凑齐：照组里的先后，便宜的检查 → 凑得齐（有缓存）→ CheckBuy，第一件都过的就买（同原来「先建 Fits 再挑第一件凑得齐的」）
			{
				const FOffer& O = Offers[I];
				if (!Cheap(O)) { continue; }
				if (!CompletesWith(O.Item)) { continue; }
				if (!XWMarket::CheckBuy(World, H, O.Item).bOk) { continue; }
				BuyOne(O, TEXT("Rule.Why.MarketBuyPromote"));
				bBought = true;
				break;   // 一人一回合买一件
			}
			if (bBought || !XWAging::IsNewYear(World)) { continue; }
			XW_DIAG_SCOPE("Trade: BuyForPromotion year pairs");   // 第 129 问：细分计时（年头配两件）
			// 年头配两件：只看最便宜的前 PromotePairLook 件（第 129 问第四步：先按价排便宜的检查过的、再按价从低往高跑 CheckBuy 凑够就停；
			// 原来先对每一件都跑 CheckBuy 再排——StableSort 保组里先后，挑出来的前几件不变）
			TArray<int32>* ByPrice = ByPriceOfGroup.Find(GroupKey);   // 这一组按价排好（StableSort 保组里先后）：一组只排一次，各人照这个先后筛
			if (!ByPrice) { ByPrice = &ByPriceOfGroup.Add(GroupKey, Group); ByPrice->StableSort([&Offers](int32 A, int32 B) { return Offers[A].Price < Offers[B].Price; }); }
			const int32 Want = (int32)XWAIRules::GetThreshold(TEXT("PromotePairLook"));
			TArray<const FOffer*> Fits;
			{ for (int32 I : *ByPrice) { if (Fits.Num() >= Want) { break; } const FOffer& O = Offers[I]; if (Cheap(O) && XWMarket::CheckBuy(World, H, O.Item).bOk) { Fits.Add(&O); } } }
			const int32 Look = FMath::Min(Fits.Num(), (int32)XWAIRules::GetThreshold(TEXT("PromotePairLook")));
			// 两件凑不凑得齐只看两件的种类与档与先后（同 CompletesWith：挑法按档排、同种只用一件、新加的排在同档最后）；都不在首都库里时按种类配对缓存（第 129 问第四步：原来每对都重算一遍晋升挑法）
			TMap<FString, bool> PairFits;
			auto PairCompletes = [&](FItemHandle X, FItemHandle Y) -> bool
			{
				const FItemInstance* IX = World.Items.Find(X);
				const FItemInstance* IY = World.Items.Find(Y);
				if (!IX || !IY || X == Y) { return false; }
				const bool bInBase = Algo::BinarySearch(Base, X) != INDEX_NONE || Algo::BinarySearch(Base, Y) != INDEX_NONE;
				const FString Key = FString::Printf(TEXT("%s|%d|%s|%d"), *IX->DefId.ToString(), (int32)IX->Tier, *IY->DefId.ToString(), (int32)IY->Tier);
				if (const bool* Hit = bInBase ? nullptr : PairFits.Find(Key)) { return *Hit; }
				const bool bOk = PromotesIfAddedPair(World, H, X, Y, Base);
				if (!bInBase) { PairFits.Add(Key, bOk); }
				return bOk;
			};
			for (int32 A = 0; A < Look && !bBought; ++A)
			{
				for (int32 B = 0; B < Look; ++B)
				{
					if (A == B || Fits[A]->Price + Fits[B]->Price > Gold || !PairCompletes(Fits[A]->Item, Fits[B]->Item)) { continue; }
					BuyOne(*Fits[A], TEXT("Rule.Why.MarketBuyPromoteFirst"));
					bBought = true;
					break;
				}
			}
		}
	}

	/**
	 * 个人买喜欢的奇珍（L9c 货不够 ①，用户定「直接开始」）：每年年头，本国成年的人（主角、个人目标敛财的除外）对某种奇珍是最爱或喜欢、
	 * 身上还没有这一种，就在他去得了的集市（本国、同盟、开放边界那几国的首都）里买 1 份，单价 ≤ 身上金币 ÷「项目留钱倍数」；
	 * 最爱的先，同档按资源表顺序；每人每年最多一份。买到以后年头照「个人身上的奇珍」给喜悦，钱进卖方首都
	 */
	void BuyLovedLuxury(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		XW_DIAG_SCOPE("Trade: BuyLovedLuxury");   // 性能取样（L9c 货物流通收拢）
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const float Times = FMath::Max(1.0f, XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple")));
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
			const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
			if (Gold <= 0.0f) { continue; }
			TArray<FCityHandle> Markets;
			XWMarket::GetMarketsFor(World, H, Markets);
			if (Markets.Num() == 0) { continue; }
			bool bBought = false;
			for (ETasteTier Want : { ETasteTier::Love, ETasteTier::Like })
			{
				for (const FResourceDefinition& Res : XWResources::GetAll())   // 资源表顺序
				{
					if (bBought) { break; }
					if (Res.Class != EResourceClass::Luxury || XWHoldings::GetOwnLuxury(World, H, Res.Name) > 0) { continue; }
					const int32 Interest = XWInterests::Find(Res.Name);
					if (Interest == INDEX_NONE || XWInterests::GetTasteTier(XWInterests::GetTaste(World, H, Interest)) != Want) { continue; }
					for (FCityHandle Market : Markets)
					{
						if (XWMarket::GetLuxuryOnSale(World, Market, Res.Name) < 1) { continue; }
						const float Price = XWMarket::GetLuxuryPrice(World, Market, Res.Name, H);
						if (Price < 0.0f || Price * Times > Gold || !XWMarket::CheckBuyLuxury(World, H, Market, Res.Name, 1).bOk) { continue; }
						FXWCommand C;
						C.Verb = ECommandVerb::MarketBuy;
						C.Issuer = H;
						C.City = Market;
						C.Id = Res.Name;
						C.Amount = 1.0f;
						C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketBuyLovedLuxury"), TEXT("Luxury"), FText::FromString(Res.DisplayName), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Price)));
						bBought = IssueOne(World, Stats, C);
						if (bBought) { break; }
					}
				}
				if (bBought) { break; }
			}
		}
	}

	/**
	 * 王替一个人凑晋升 / 容纳的叶子（用户 11-15 第 57 问甲、11-16 第 61 问甲，同一套做法）：Cost 那一行的件数、品级、种类不同、首项属性对本途径；
	 * 他身上已有的种类先算上；首都库里合用的王先赐到他身上（Skip 里的不拿：给别人留着的容纳叶子）；还缺的在所有能买的集市
	 * （本国、同盟、开放边界，加上完美与神话叶子任何一国都能买）里从便宜的买起，国库出钱，买到当即赐到他身上；国库不够这一年先不买。
	 * 计数 `AngelWonder.<Tag>Granted / Bought / NoOffer / NoGold`
	 */
	void KingSuppliesLeaves(FXWWorld& World, FCivilizationHandle CivHandle, FPersonHandle King, FCityHandle Capital, FPersonHandle Who, const FSequencePromotionDef& Cost,
		const TSet<FItemHandle>* Skip, const TCHAR* Tag, const TCHAR* WhyKey, FRuleStats& Stats)
	{
		const FName Pathway = XWSequence::GetPathwayOf(World, Who);
		if (Pathway.IsNone()) { return; }
		auto Diag = [CivHandle, Tag](const TCHAR* What) { XWDiag::Count(TEXT("AngelWonder"), FName(*(FString(Tag) + What)), CivHandle.Index); };
		auto Fits = [&World, &Pathway, &Cost](FItemHandle I, FName* OutKind)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!Def || Def->Category != XWItems::GetAppeasementCategory() || !XWSequence::FitsPromotion(Pathway, Cost, *It)) { return false; }
			if (OutKind) { *OutKind = It->DefId; }
			return true;
		};
		TSet<FName> Have;   // 他身上已经有的种类（容纳、晋升都只认身上带的或王赐的）
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, Who, Held);
		for (FItemHandle I : Held) { FName Kind; if (Fits(I, &Kind)) { Have.Add(Kind); } }
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, Capital, Stored);
		Stored.Sort();
		for (FItemHandle I : Stored)
		{
			if (Have.Num() >= Cost.Count) { break; }
			FName Kind;
			if ((Skip && Skip->Contains(I)) || !Fits(I, &Kind) || Have.Contains(Kind) || !XWItems::MoveTo(World, I, FItemLocation::HeldBy(Who))) { continue; }
			Have.Add(Kind);
			Diag(TEXT("Granted"));
		}
		int32 Need = Cost.Count - Have.Num();
		if (Need <= 0) { return; }
		struct FOffer { FItemHandle Item; float Price; FName Kind; };
		TArray<FOffer> Offers;
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);   // 注册表序：确定
		for (FCityHandle Market : All)
		{
			TArray<FItemHandle> Listed;
			XWMarket::GetListed(World, Market, Listed);
			for (FItemHandle I : Listed)
			{
				FName Kind;
				if (!Fits(I, &Kind) || Have.Contains(Kind)) { continue; }
				const float Price = XWMarket::GetPrice(World, Market, I, King);
				if (Price >= 0.0f) { Offers.Add({ I, Price, Kind }); }
			}
		}
		if (Offers.Num() == 0) { Diag(TEXT("NoOffer")); return; }
		Offers.StableSort([](const FOffer& X, const FOffer& Y) { return X.Price < Y.Price; });
		for (const FOffer& O : Offers)
		{
			if (Need <= 0) { break; }
			if (Have.Contains(O.Kind)) { continue; }
			const FCommandResult Check = XWMarket::CheckBuy(World, King, O.Item, true);
			if (!Check.bOk)
			{
				if (Check.Code == TEXT("NotEnoughGold")) { Diag(TEXT("NoGold")); break; }
				continue;
			}
			const FPerson* P = World.GetEntities().FindPerson(Who);
			if (!P) { break; }
			FXWCommand C;
			C.Verb = ECommandVerb::MarketBuy;
			C.Issuer = King;
			C.Item = O.Item;
			C.Slot = 1;   // 国库出钱，买到进首都库
			C.Reason = XWText::Fmt(WhyKey, TEXT("Item"), FText::FromString(XWItems::Describe(World, O.Item)), TEXT("Person"), FText::FromString(P->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(O.Price)));
			if (IssueOne(World, Stats, C))
			{
				Have.Add(O.Kind);
				--Need;
				XWItems::MoveTo(World, O.Item, FItemLocation::HeldBy(Who));   // 买到首都库，王赐到他身上
				Diag(TEXT("Bought"));
			}
		}
	}

	/** 替被挑中的天使买容纳叶子（用户 11-15 第 57 问甲）：每年年头一次、每国；本国被神挑中的天使容纳只卡在叶子时，王替他凑（`KingSuppliesLeaves`，晋升表天使那一行：神话 2 件）；没有王不买 */
	void BuyContainLeaves(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		if (!XWAging::IsNewYear(World) || World.IsPlayerControlled(CivHandle)) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Angel);
		if (!King.IsSet() || !Capital.IsSet() || !Cost) { return; }
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);   // 登记序：确定
		for (FGodHandle G : Gods)
		{
			const FPersonHandle Angel = XWSequence::GetChosenOf(World, G);
			const FPerson* A = World.GetEntities().FindPerson(Angel);
			if (!A || A->Civilization != CivHandle || XWSequence::CanContain(World, Angel) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			KingSuppliesLeaves(World, CivHandle, King, Capital, Angel, *Cost, nullptr, TEXT("Contain"), TEXT("Rule.Why.BuyContainLeaf"), Stats);
		}
	}

	/**
	 * 替只差叶子的主教买升天使的完美叶子（用户 11-16 第 61 问甲，同第 57 问的做法）：每年年头一次、每国。本国主教里晋升检查卡在叶子
	 * （前面几关都过了：本国结了天使果实、本国有空神迹），而且带上叶子就升得了（理性容量 + 2 件完美凝固的理性、手上神性都到天使门槛，途径名额没满）的，
	 * 按名单序挑，最多挑本国本途径空神迹那么多位；王替每位凑（`KingSuppliesLeaves`，晋升表主教那一行：完美 2 件；给被挑中的天使留着的不拿）；没有王不买
	 */
	void BuyAngelLeaves(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		if (!XWAging::IsNewYear(World) || World.IsPlayerControlled(CivHandle)) { return; }
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Bishop);
		if (!King.IsSet() || !Capital.IsSet() || !Civ || !Cost || Civ->Pathway.IsNone()) { return; }
		int32 Slots = 0;   // 本国本途径的空神迹：一座只升得了一位
		for (const FWonderDef& Def : XWWonder::GetAll())
		{
			const FCity* Owner = Def.Pathway == Civ->Pathway ? World.GetCities().Find(XWWonder::GetOwnerCity(World, Def.Id)) : nullptr;
			if (Owner && Owner->Civilization == CivHandle && !XWSequence::GetWonderAngel(World, Def.Id).IsSet()) { ++Slots; }
		}
		if (Slots <= 0) { return; }
		const float Threshold = GetDivinityThreshold(ESequenceRank::Angel);
		const float LeafReason = Cost->Count * XWAppeasement::GetTierStoredReason(Cost->Tier);
		const TSet<FItemHandle>& Kept = ReservedForContain(World, CivHandle);
		for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 名单序：确定
		{
			if (Slots <= 0) { break; }
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCityHandle Here = World.GetCities().GetCityOf(H);
			if (!P || P->Rank != ESequenceRank::Bishop || !Here.IsSet()) { continue; }
			if (XWSequence::CanPromote(World, H, Here, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
			if (P->ReasonCapacity + LeafReason < Threshold || P->GetHeldDivinity() < Threshold || !XWSequence::HasQuotaOnPathway(World, XWSequence::GetPathwayOf(World, H), ESequenceRank::Angel)) { continue; }
			KingSuppliesLeaves(World, CivHandle, King, Capital, H, *Cost, &Kept, TEXT("Angel"), TEXT("Rule.Why.BuyAngelLeaf"), Stats);
			--Slots;
		}
	}

	/** 派人树的叶子「交易」（L9c T4、T5）：集市买晋升用的；年头交拍品；开拍那回合出价 */
	void TradeTurn(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const XWMarket::FListedCacheScope ListedCache;   // 集市清单每城只算一次（L9c 地图 M4）
		const XWTastes::FNeedCacheScope NeedCache;   // 估价时「本国有没有人用得上」每件只算一次（性能，L9c 货物流通收拢）
		BuyForPromotion(World, CivHandle, Stats);
		BuyContainLeaves(World, CivHandle, Stats);   // 替被挑中的天使买容纳叶子（一年一次，用户 11-15 第 57 问甲）
		BuyAngelLeaves(World, CivHandle, Stats);   // 替只差叶子的主教买完美叶子（一年一次，用户 11-16 第 61 问甲）
		if (XWAging::IsNewYear(World)) { BuyLovedLuxury(World, CivHandle, Stats); }
		TArray<FPersonHandle> Joiners;
		GetAuctionJoiners(World, CivHandle, Joiners);
		if (Joiners.Num() == 0) { return; }
		if (XWAging::IsNewYear(World)) { SubmitLots(World, CivHandle, Joiners, Stats); }
		if (World.GetCurrentTurn() == XWCommerce::GetAuctionTurn(World)) { PlaceBids(World, CivHandle, Joiners, Stats); }
	}

	/** 派人树的叶子：原来的函数原样调用；「做成」= 这一步下了至少一条令（g6b 的「精英照大模型的答案派」2026-10-29 删了） */
	struct FDispatchLeaves
	{
		FDispatchLeaves()
		{
			auto Add = [](const TCHAR* Name, void (*Fn)(FXWWorld&, FCivilizationHandle, FRuleStats&), const TCHAR* Note)
			{
				XWAITree::RegisterLeaf(EAITreeKind::Dispatch, Name, EAITreeNodeType::Action, [Fn, Name](void* C)
				{
					FDispatchTreeContext& X = *static_cast<FDispatchTreeContext*>(C);
					const int32 Before = X.Stats.Issued;
					XWDiag::FScope Scope(Name);   // 每片叶子单独计时（L9c 地图 M4：查 RunPeople 为什么比人口涨得快）
					Fn(X.World, X.Civ, X.Stats);
					return X.Stats.Issued > Before;
				}, Note);
			};
			Add(TEXT("Rescue"), &FieldRescue, TEXT("AITree.Dispatch.Rescue"));
			Add(TEXT("FoundCity"), &FieldFoundCity, TEXT("AITree.Dispatch.FoundCity"));   // 两个入口梳理：这几片由职守的人经手（T9 修：回到原来的位置）
			Add(TEXT("Explore"), &FieldExplore, TEXT("AITree.Dispatch.Explore"));
			Add(TEXT("Preach"), &FieldPreach, TEXT("AITree.Dispatch.Preach"));
			Add(TEXT("Trial"), &FieldTrial, TEXT("AITree.Dispatch.Trial"));
			Add(TEXT("ExploreSites"), &FieldExploreSites, TEXT("AITree.Dispatch.ExploreSites"));
			Add(TEXT("Improve"), &DispatchJobs, TEXT("AITree.Dispatch.Improve"));
			Add(TEXT("Specialist"), &StaffSpecialists, TEXT("AITree.Dispatch.Specialist"));
			Add(TEXT("ReturnAppeasement"), &ReturnAppeasement, TEXT("AITree.Dispatch.ReturnAppeasement"));
			Add(TEXT("Promote"), &PromoteOne, TEXT("AITree.Dispatch.Promote"));
			Add(TEXT("SlotSkills"), &SlotMortalSkills, TEXT("AITree.Dispatch.SlotSkills"));
			Add(TEXT("Equip"), &EquipFromVault, TEXT("AITree.Dispatch.Equip"));
			Add(TEXT("Trade"), &TradeTurn, TEXT("AITree.Dispatch.Trade"));   // 交易与拍卖（L9c）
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
			for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)   // 已经在路上的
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
				if (const FPersonJob* Job = World.Errands.Walks.Find(H); Job && (Job->Kind == EPersonJobKind::Rescue || Job->Kind == EPersonJobKind::Garrison)) { continue; }
				Near.Add({ GetSequenceGarrisonWeight(P->Rank), H });
			}
			Near.Sort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key != B.Key ? A.Key > B.Key : A.Value.Index < B.Value.Index; });
			if (Near.IsEmpty()) { UE_LOG(LogXWCore, Log, TEXT("[XW.Rules] Garrison: %s needs %.1f more garrison strength (%d leaning), nobody next to it"), *City->Name, Need, G.Leaning); }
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
					World.Errands.Walks.Add(N.Value, Job);
					Need -= N.Key;
					UE_LOG(LogXWCore, Log, TEXT("[XW.Rules] Garrison: %s heads for %s (%d leaning)"), *P->Name, *City->Name, G.Leaning);
					continue;
				}
				FXWCommand C;
				C.Verb = ECommandVerb::EnterCity;
				C.Issuer = N.Value;
				C.Reason = XWText::Str(TEXT("Rule.Why.Garrison"));
				if (IssueOne(World, Stats, C))
				{
					World.Errands.Walks.Remove(N.Value);
					Need -= N.Key;
					UE_LOG(LogXWCore, Log, TEXT("[XW.Rules] Garrison: %s enters %s (%d leaning)"), *World.GetEntities().FindPerson(N.Value)->Name, *City->Name, G.Leaning);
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
		for (auto It = World.Errands.Walks.CreateIterator(); It; ++It)
		{
			const FPerson* P = World.GetEntities().FindPerson(It.Key());
			if (!P || !P->IsOnMap()) { It.RemoveCurrent(); }
		}

		// 先派工作（出城的人这回合接着按工作行动），再管城里的人：跑派人那棵树（g3b，Content/XW/Data/AI/Dispatch.json）
		// 玩家操控的犹格文明（A-2）：人等玩家下令（托管了的照工作做）；「精英照规则行动」2026-10-29 用户定删了
		const bool bPlayer = World.IsPlayerControlled(CivHandle) && !World.bRulesRunPlayerCiv;   // 托管长跑（L8c5b，用户定 4 甲）：犹格文明的人照别国派、照别国做
		if (!bPlayer)
		{
			FDispatchTreeContext Dispatch{ World, CivHandle, Stats };
			XWAITree::Run(EAITreeKind::Dispatch, &Dispatch);
			if (World.bRulesRunPlayerCiv) { World.Errands.Walks.Remove(World.GetProtagonist()); }   // 托管长跑：主角坐镇首都，不派他出去
			if (!XWInstitutions::IsDutyTakenOver(World, CivHandle, TEXT("Duty.Garrison"))) { XW_TICK(StaffGarrisons(World, CivHandle, Stats)); }   // 驻守（1e-2c-2）：城边的本国人进城补足驻军；立了圣战署由它办（内容审核第 4 批）
		}
		else
		{
			XW_TICK(StaffSpecialists(World, CivHandle, Stats));   // 城里的岗位自动排（L9c 神授，用户定首都也自动；锁了岗的不动）
			FieldFoundCity(World, CivHandle, Stats); FieldExplore(World, CivHandle, Stats); FieldPreach(World, CivHandle, Stats); FieldTrial(World, CivHandle, Stats); FieldExploreSites(World, CivHandle, Stats);   // 职守是机构的事，不等玩家（两个入口梳理 T9 修）
			RunFieldDuty(World, CivHandle, TEXT("Duty.Rescue"), TEXT("Rescue"), [&](int32) { DispatchRescuers(World, CivHandle, Stats); });
		}

		const TArray<FPersonHandle> People = Civ->People;   // 下令可能改名单：先拷一份（注册表序）
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			// 只管本文明站在地图上的、没在交战的普通人；商人走商路、失控者 / 怪物 / 倒下的人另有规则（交战归第 f 步）
			if (!P || !P->IsOnMap() || !P->IsStanding() || P->IsMonster() || P->Civilization != CivHandle) { continue; }
			if (IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE) { continue; }
			if (World.bRulesRunPlayerCiv && P->bProtagonist) { continue; }   // 托管长跑：主角的个人行动不替他做（他的令由 XWAutopilot 下）
			if (bPlayer && (P->bProtagonist || XWCommand::IsGranted(World, H)))   // 主角与神授的人（L9c 神授）：玩家给的事照做，其余等玩家
			{
				if (World.Errands.Walks.Contains(H))
				{
					TArray<FXWCommand> Orders;
					RunDelegated(World, H, *P, Stats, Orders);
					for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
				}
				continue;
			}
			// 玩家文明里没神授的人照他自己的 AI（L9c 神授，用户定）：手上有派遣的照工作做，没有的回城做城里的岗位
			XW_DIAG_SCOPE("RunPeople: each person");
			TArray<FXWCommand> Orders;
			DecidePerson(World, H, *P, Stats, Orders);
			for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
		}
	}
}

bool IsHeldByService(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster()) { return false; }
	const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(Person);
	if (Post.IsSet() && IsServePost(World, Post) && P->Rank < ESequenceRank::God)
	{
		const ESequenceRank Next = (ESequenceRank)((int32)P->Rank + 1);
		if (XWSequence::GetServedTurns(World, Person) < GetSequencePromoteServeTurns(Next)) { return true; }   // 在圣堂侍奉、年限还没满
	}
	return NeedsService(World, Person);   // 晋升只差侍奉
}

void GetPromotionPicks(const FXWWorld& World, FPersonHandle Person, TArray<FItemHandle>& Out)
{
	Out.Reset();
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FCityHandle City = World.GetCities().GetCityOf(Person);
	if (!P || P->IsMonster() || !City.IsSet() || XWSequence::GetPathwayOf(World, Person).IsNone()) { return; }
	if (XWSequence::CanPromote(World, Person, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { return; }   // 安抚物之前的几关还没过
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(P->Civilization), Stock);
	Stock.Sort();
	Out = PickPromotionItems(World, Person, *P, Stock);   // 首都库里的要赐到他身上才算数（L9c 交易第二轮），这里只问「赐了能不能凑齐」
}

FConfidenceDiag GetConfidenceDiag(const FXWWorld& World)
{
	FConfidenceDiag D = World.GetCurrentTurn() < GConfidenceTurn ? FConfidenceDiag() : GConfidenceDiag;
	if (World.GetCurrentTurn() >= GConfidenceTurn)
	{
		for (const TPair<FPersonHandle, FConfidenceWatch>& E : GConfidenceWatch)
		{
			if (E.Value.bOpen) { ++D.Open; D.OpenYears += YearsSince(World, E.Value.StartTurn); }
		}
	}
	return D;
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
		// 长跑诊断按这一国列，多的在前，最多 12 种：被拒的令按「指令.拒绝码」（RuleRejected，L9c 信徒过半 b50f）；有打造楼却没打成卡在哪一关（CraftSkipped，L9c 年龄链条）
		for (const TCHAR* Cat : { TEXT("RuleRejected"), TEXT("CraftSkipped"), TEXT("CraftBuy"), TEXT("AngelWonder") })   // AngelWonder：为天使造神迹（数值统一调 A5）
		{
			TArray<TPair<FName, int32>> Rows;
			if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(Cat))
			{
				for (const TPair<FName, XWDiag::FCount>& P : *Got) { if (const int32 N = P.Value.ByCiv.FindRef(Civ.Index)) { Rows.Add({ P.Key, N }); } }
			}
			Rows.Sort([](const TPair<FName, int32>& A, const TPair<FName, int32>& B) { return A.Value > B.Value || (A.Value == B.Value && A.Key.LexicalLess(B.Key)); });
			FString List;
			for (int32 I = 0; I < FMath::Min(12, Rows.Num()); ++I) { List += FString::Printf(TEXT("%s%s %d"), I > 0 ? TEXT(", ") : TEXT(" "), *Rows[I].Key.ToString(), Rows[I].Value); }
			if (!List.IsEmpty()) { OutLines.Add(FString::Printf(TEXT("Rule AI %s %s:%s"), C ? *C->Name : TEXT("?"), FCString::Strcmp(Cat, TEXT("RuleRejected")) == 0 ? TEXT("rejected") : FCString::Strcmp(Cat, TEXT("CraftSkipped")) == 0 ? TEXT("craft skipped") : FCString::Strcmp(Cat, TEXT("AngelWonder")) == 0 ? TEXT("angel wonder") : TEXT("craft buy"), *List)); }
		}
		OutLines.Add(FString::Printf(TEXT("Rule AI %s explore: %d resolved, %d items found | %d unexplored maps in hand (incl. hidden oracles in progress)"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Explored : 0, Stats ? Stats->ExploreGot : 0, HeldMapCount(World, Civ)));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s preach: %d checks, %d converted | trials: %d stages tried, %d passed, %d cleared"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Preached : 0, Stats ? Stats->Converted : 0,
			Stats ? Stats->TrialTries : 0, Stats ? Stats->TrialPassed : 0, Stats ? Stats->TrialCleared : 0));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s battle: acted %d, passed %d, retreated %d | outworkers held with enough allies %d"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->BattleAttacks : 0, Stats ? Stats->BattlePasses : 0, Stats ? Stats->BattleRetreats : 0, Stats ? Stats->StoodGround : 0));
		OutLines.Add(FString::Printf(TEXT("Rule AI %s expedition: %d teams sent, target gone %d, recalled %d | cities captured %d"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Expeditions : 0, Stats ? Stats->ExpeditionDone : 0, Stats ? Stats->ExpeditionAborts : 0, Stats ? Stats->Captures : 0));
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
		const FMovementCostParams Walk = CivWalkParams(World, P->Civilization);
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
	if (PickDelegateTarget(World, Person, Kind, Job, Why, Map)) { World.Errands.Walks.Add(Person, Job); }
}

void RunDelegatedNow(FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !World.Errands.Walks.Contains(Person)) { return; }
	FRuleStats Stats;
	TArray<FXWCommand> Orders;
	RunDelegated(World, Person, *P, Stats, Orders);
	for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
}

namespace
{
	/** 差事种类 → 带着它走的外派工作（L9c 派遣树：派出城的都记差事）；不是这几种返回 Num */
	EPersonJobKind JobOfErrandKind(FName Kind)
	{
		static const TPair<const TCHAR*, EPersonJobKind> Map[] = {
			{ TEXT("Preach"), EPersonJobKind::Preach }, { TEXT("Expedition"), EPersonJobKind::Expedition }, { TEXT("FoundCity"), EPersonJobKind::FoundCity },
			{ TEXT("Rescue"), EPersonJobKind::Rescue },
			{ TEXT("Garrison"), EPersonJobKind::Garrison }, { TEXT("Scout"), EPersonJobKind::Scout } };
		for (const TPair<const TCHAR*, EPersonJobKind>& M : Map) { if (Kind == M.Key) { return M.Value; } }
		return EPersonJobKind::Num;
	}

	/** 这回合以来（StartTurn 起）有没有办成它的那件世界事件：传教转过来人、建了城、把人救回来 */
	bool JobErrandDone(const FXWWorld& World, const FErrand& E, EPersonJobKind JobKind, int32 SinceTurn)
	{
		for (const FWorldEvent& Ev : World.RecentEvents)
		{
			if (Ev.Turn < SinceTurn) { continue; }
			switch (JobKind)
			{
			case EPersonJobKind::Preach:    if (Ev.Kind == EWorldEventKind::PreachDone && Ev.Person == E.Leader && Ev.Count > 0) { return true; } break;
			case EPersonJobKind::FoundCity: if (Ev.Kind == EWorldEventKind::CityFounded && Ev.Person == E.Leader) { return true; } break;
			case EPersonJobKind::Rescue:    if (Ev.Kind == EWorldEventKind::Rescued && Ev.Other == E.Leader) { return true; } break;
			default: break;
			}
		}
		return false;
	}
}

void TickJobErrands(FXWWorld& World)
{
	for (auto It = World.Errands.Walks.CreateIterator(); It; ++It)   // 召回的人进了城：这一趟收尾（L9c 第 11 行界面）
	{
		const FPerson* P = World.GetEntities().FindPerson(It.Key());
		if (It.Value().Kind == EPersonJobKind::Return && (!P || !P->IsOnMap())) { It.RemoveCurrent(); }
	}
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)   // 「在路上」补开（B5-5）：修完一格接着去下一格、到了探索点又出来的，手上没差事就补一桩
	{
		EnsureTravelErrand(World, J.Key, J.Value);
	}
	const int32 Turn = World.GetCurrentTurn();
	TArray<int32> Ids;
	for (const FErrand& E : World.Errands.List)
	{
		if (E.Status != EErrandStatus::Active) { continue; }
		if (JobOfErrandKind(E.Kind) != EPersonJobKind::Num || E.Kind == TEXT("Farm") || E.Kind == TravelKind) { Ids.Add(E.Id); }   // 神谕的小队（L5b）也算要走路的，但没有外派工作：人照常按自己的树走
	}
	for (int32 Id : Ids)
	{
		const FErrand* E = XWErrands::Find(World, Id);
		if (!E) { continue; }
		const FPerson* P = World.GetEntities().FindPerson(E->Leader);
		if (!P) { XWErrands::Finish(World, Id, false); continue; }
		if (E->Kind == TravelKind)   // 在路上（B5-5）：外派工作放下了、换了、人进了城就收尾（到了地方开正式那一桩时已经由差事账收掉）
		{
			const FPersonJob* Job = World.Errands.Walks.Find(E->Leader);
			if (!Job || FName(GetPersonJobKindId(Job->Kind)) != E->Goal || !P->IsOnMap()) { XWErrands::Finish(World, Id, true); }
			continue;
		}
		if (E->Kind == TEXT("Farm"))   // 城里的岗位（L9c 派遣树）：换了地、离了岗、出了城就收尾；楼的工作位也记这一种（内容审核第 8 批）
		{
			const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(E->Leader));
			const int32* Tile = City ? City->WorkAssignments.Find(E->Leader) : nullptr;
			const FDistrict* Post = World.GetDistricts().Find(World.GetDistricts().GetSpecialistDistrict(E->Leader));
			const bool bStill = (Tile && *Tile == E->TargetTile) || (Post && Post->TileIndex == E->TargetTile);
			if (!bStill) { XWErrands::Finish(World, Id, true); }
			continue;
		}
		const EPersonJobKind JobKind = JobOfErrandKind(E->Kind);
		const FPersonJob* Job = World.Errands.Walks.Find(E->Leader);
		if (!Job || Job->Kind != JobKind)
		{
			// 工作放下了：办成它的那件事发生过就算办成；出征收队、驻守与自动探索撤回时人还站着算办成
			const bool bStanding = P->IsStanding() && !P->IsIncapacitated();
			const bool bDone = JobKind == EPersonJobKind::Expedition || JobKind == EPersonJobKind::Garrison || JobKind == EPersonJobKind::Scout ? bStanding : JobErrandDone(World, *E, JobKind, E->StartTurn);
			XWErrands::Finish(World, Id, bDone);
			continue;
		}
		if (JobKind == EPersonJobKind::Preach && JobErrandDone(World, *E, JobKind, Turn)) { XWErrands::Finish(World, Id, true); continue; }   // 还在传：这回合判定转过来人了就算办成（之后照工作接着传）
		const FErrandKindDef* Kind = XWErrands::FindKind(E->Kind);
		const FCity* Home = World.GetCities().Find(Job->Home);
		if (Kind && !Kind->bOngoing && Home && P->IsOnMap() && Job->TargetTile != INDEX_NONE)   // 上路（L9c 派遣树）：走了多远就是这一段的进度，走到了是 50（后一半是办事，办成由上面的事件判；进度满 100 会当成办成，所以上路不过 50）
		{
			const int32 Total = FMath::Max(1, World.GetGrid().GetDistance(Home->CenterTile, Job->TargetTile));
			const float Walked = 50.0f * FMath::Clamp(1.0f - (float)World.GetGrid().GetDistance(P->TileIndex, Job->TargetTile) / Total, 0.0f, 1.0f);
			if (Walked > E->Progress) { XWErrands::AddProgress(World, Id, Walked - E->Progress); }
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
		if ((V == EMemorialVerdict::Approve || V == EMemorialVerdict::Reject) && XWMemorials::GetProposal(World, Id, V, P)) { XWCommand::Issue(World, P); }   // 以王的名义下（）
		TArray<FXWCommand> Bundle;   // 谋划的献策：准了一组逐道下
		if (V == EMemorialVerdict::Approve && XWMemorials::GetBundle(World, Id, Bundle)) { for (const FXWCommand& B : Bundle) { XWCommand::Issue(World, B); } }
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
		const EPersonJobKind JobKind = Kind && Kind->bWalks ? JobOfErrandKind(E->Kind) : EPersonJobKind::Num;   // L9c 派遣树：派出城的都带外派工作
		if (JobKind == EPersonJobKind::Num) { return; }
		const FPersonJob* Job = World.Errands.Walks.Find(E->Leader);
		if (Job && Job->Kind == JobKind) { World.Errands.Walks.Remove(E->Leader); }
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
	C.Issuer = XWGovernor::GetMonarch(World, Answerer);
	C.Source = ECommandSource::Rule;
	C.TargetCiv = Proposer;
	C.bFlag = OutValuation.bAccept;
	if (C.bFlag && !XWCommand::Check(World, C).bOk) { C.bFlag = false; }   // 同意过不了检查（东西不在了等）就拒绝
	return XWCommand::Issue(World, C);
}

void ListExpandCandidates(FXWWorld& World, FCivilizationHandle Civ, FName Edict, TArray<FExpandCandidate>& Out)
{
	FRuleStats Stats;
	TGuardValue<TArray<FExpandCandidate>*> Guard(SendContext().Collect, &Out);
	if (Edict == TEXT("SendExplore")) { DispatchExplorers(World, Civ, Stats); ExploreInitiative(World, Civ, Stats); }
	else if (Edict == TEXT("SendFoundCity")) { DispatchSettler(World, Civ, Stats); }
	else if (Edict == TEXT("SendExpedition")) { DispatchExpedition(World, Civ, Stats); }
	else if (Edict == TEXT("SendTrial")) { DispatchTrialTeam(World, Civ, Stats); }
	else if (Edict == TEXT("SendRescue")) { DispatchRescuers(World, Civ, Stats); }
}

int32 RunExpandSlot(FXWWorld& World, FCivilizationHandle Civ, FName Edict, int32 Budget)
{
	if (Budget <= 0) { return 0; }
	FRuleStats& Stats = World.RuleStats.FindOrAdd(Civ);
	if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
	FSendContext& Ctx = SendContext();
	TGuardValue<bool> Guard(SlotRunning(), true);
	TGuardValue<int32> Left(Ctx.Budget, Budget);
	TGuardValue<FPersonHandle> Who(Ctx.Delegate, FPersonHandle());
	const int32 Before = Ctx.Sent;
	if (Edict == TEXT("SendFoundCity")) { DispatchSettler(World, Civ, Stats); }
	else if (Edict == TEXT("SendExpedition")) { DispatchExpedition(World, Civ, Stats); }
	return Ctx.Sent - Before;
}

} // namespace XWRules

