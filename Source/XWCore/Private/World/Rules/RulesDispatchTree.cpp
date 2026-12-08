// Copyright Epic Games, Inc. All Rights Reserved.

// 派人树：探索点、寻访邻国、机构职守、驻守、派人树本身、开拓候选（谕令单、单独一格）。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/** 挑中的探索点：王下「差遣·探索」敕令（只列候选时记一条候选；没有名额就不下） */
	void IssueExploreSiteEdict(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats, FPersonHandle King, const FExploreSite* Best, const TArray<FPersonHandle>& BestTeam, float BestChance)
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
		if (Ctx.Collect)   // 只列候选
		{
			XWRules::FExpandCandidate& X = Ctx.Collect->AddDefaulted_GetRef();
			X.Edict = E.Id;
			X.Team = BestTeam;
			X.Tiles.Add(E.Tile);
			X.Why = E.Reason;
			return;
		}
		if (Ctx.Budget == 0) { return; }
		E.Delegate = Ctx.Delegate;   // 经手人
		FCommandResult Result = XWAIDecisions::IssueAsKing(World, E);
		if (Result.bOk) { ++Ctx.Sent; if (Ctx.Budget > 0) { --Ctx.Budget; } }
		++Stats.Issued;
		if (Result.bOk) { ++Stats.Succeeded; }
		XWDiag::Count(TEXT("ExploreInitiative"), FName(*(FString(TEXT("Site.")) + Kind.ToString() + TEXT(".") + (Result.bOk ? FString(TEXT("Ok")) : Result.Code))), CivHandle.Index);
	}

	/**
	 * 探索主动找：本国发现了、没探完、没人在探的探索点（神迹归闯神迹那片叶子，海渊走不到）里，
	 * 按 估计打赢的几率 ÷（1 + 距离 ÷ 10）挑一处，王下「差遣·探索」敕令，队从离它最近的城出（在城里就能派，探索带着出城）；
	 * 这一年没挑中探索点、本国也没人在探路时，从首都派一个人去最近的、走得到的没见过的地方（自动探索，不限多远）。挂「秘藏神启」是城主的项目（已有）
	 */
	void ExploreInitiative(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FPersonHandle King = World.GetRulerOf(CivHandle);
		if (!Civ || !King.IsSet() || !World.GetEntities().FindPerson(King) || LeftToDuty(World, CivHandle)) { return; }   // 职守「探索」才派
		int32 Running = 0;
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			const FErrand* E = S.Errand != INDEX_NONE ? XWErrands::Find(World, S.Errand) : nullptr;
			const FPerson* L = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
			if (L && L->Civilization == CivHandle && S.Kind != EExploreSiteKind::Wonder) { ++Running; }
		}
		const FEdictDef* Edict = XWEdicts::Find(TEXT("Explore"));
		const bool bEdict = Edict && XWEdicts::IsUnlocked(World, CivHandle, *Edict);
		const int32 Range = static_cast<int32>(XWAIRules::GetThreshold(TEXT("ExploreSiteMaxDistance"), Civ));
		const float MinChance = XWAIRules::GetThreshold(TEXT("ExploreSiteMinChance"));
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);

		const FExploreSite* Best = nullptr;
		TArray<FPersonHandle> BestTeam;
		float BestScore = -1.0f, BestChance = 0.0f;
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			if (S.Kind == EExploreSiteKind::Wonder || S.bDone || S.Errand != INDEX_NONE || !XWExploration::IsKnownBy(S, CivHandle)) { continue; }
			if (!bEdict || (!SendContext().bPlayer && Running >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("MaxExploreTeams"), Civ)))) { continue; }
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
			if (SendContext().bPlayer) { IssueExploreSiteEdict(World, CivHandle, Stats, King, &S, Team, Chance); continue; }   // 玩家列候选：每处都列，胜率写在候选里
			if (Chance < MinChance) { continue; }
			const float Score = Chance / (1.0f + static_cast<float>(Dist) / 10.0f);
			if (Score > BestScore) { BestScore = Score; Best = &S; BestTeam = MoveTemp(Team); BestChance = Chance; }
		}
		if (Best)
		{
			IssueExploreSiteEdict(World, CivHandle, Stats, King, Best, BestTeam, BestChance);
			return;
		}
		for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks)   // 已经有人在探路（探路不看手里有没有图、有没有探索点：一直留一个人往外走，才碰得到别国）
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
		// 从近到远，挑第一个走得到的边缘：不限离首都多远（近处探完了就往更远处去），走不走得到最多查 ScoutPathChecks 处
		const int32 MaxRing = World.GetGrid().GetWidth() + World.GetGrid().GetHeight();
		const int32 MaxChecks = FMath::Max(1, static_cast<int32>(XWAIRules::GetThreshold(TEXT("ScoutPathChecks"))));
		TArray<int32> Starts;
		World.GetGrid().GetNeighbors(Capital->CenterTile, Starts);
		int32 Checks = 0;
		for (int32 Ring = 1; Ring <= MaxRing && Checks < MaxChecks; ++Ring)
		{
			TArray<int32> Tiles;
			World.GetGrid().GetRing(Capital->CenterTile, Ring, Tiles);
			Tiles.Sort();
			for (int32 Tile : Tiles)
			{
				if (Checks >= MaxChecks) { break; }
				if (!IsScoutFrontier(World, *Known, Tile)) { continue; }
				++Checks;
				if (!ReachableFrom(World, CivHandle, Starts, Tile, Who)) { continue; }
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
	 * 寻访邻国（世界构造第十二节 1；机构每年办事 `Duty.SeekNeighbors`，外交与宗教部）：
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

	// --- 传教、探索、驻守由办这件事的人每年办（Count、偏近、偏本党先不接，见方案第九节）---
	void StaffGarrisons(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);   // 定义在后面（派人树的驻守）
	/** 职守办一年：经手人记主事或被指派的人，派了几队记 [XW.AI] Duty <职守>.<几队> */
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
	/** 开拓类职守在回合里办（放到年头 TickYear 以后，城里的人已排进岗位，外派的量会掉一半）：
	 *  在派人树那几片的位置，找这件职守现在办事的人（指派专人或接手机构的主事），由他经手照派人树的挑法派；没人就不办 */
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
}

// ---- 交易与拍卖（需求表的数在 AIRules.csv 的 Trade* 行）----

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

namespace
{
	/** 派人树的叶子：直接调用各函数；「做成」= 这一步下了至少一条令 */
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
					XWDiag::FScope Scope(Name);   // 每片叶子单独计时（查 RunPeople 为什么比人口涨得快）
					Fn(X.World, X.Civ, X.Stats);
					return X.Stats.Issued > Before;
				}, Note);
			};
			Add(TEXT("Rescue"), &FieldRescue, TEXT("AITree.Dispatch.Rescue"));
			Add(TEXT("FoundCity"), &FieldFoundCity, TEXT("AITree.Dispatch.FoundCity"));   // 这几片由职守的人经手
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
			Add(TEXT("Trade"), &TradeTurn, TEXT("AITree.Dispatch.Trade"));   // 交易与拍卖
		}
	};
	FDispatchLeaves GDispatchLeaves;

	/**
	 * 驻守：本国的城里有心向别国的人、驻军强度不到 `GarrisonStrengthPerLeaning` × 人数时，
	 * 走 3 步回得到城的本国人（空间骨架范围 `Walk3`）按驻军系数从高到低补：城边一格的当场进城，远一点的派「驻守」工作往城走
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
			float Need = Ratio * static_cast<float>(G.Leaning) - G.Strength;
			if (G.Leaning == 0 || Need <= 0.0f) { continue; }
			TArray<FPersonHandle> Walkers;   // 已经在路上的：浮点累加，按句柄序
			World.Errands.Walks.GetKeys(Walkers);
			Walkers.Sort();
			for (FPersonHandle W : Walkers)
			{
				const FPersonJob& Job = World.Errands.Walks[W];
				const FPerson* P = Job.Kind == EPersonJobKind::Garrison && Job.TargetCity == CityHandle ? World.GetEntities().FindPerson(W) : nullptr;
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
}

void RunPeople(FXWWorld& World, FCivilizationHandle CivHandle, const FRuleSkip& Skip)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	FRuleStats& Stats = World.RuleStats.FindOrAdd(CivHandle);
	if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, static_cast<int32>(ECommandVerb::Num)); }

	// 工作失效：人不在、换了文明、回了城
	for (auto It = World.Errands.Walks.CreateIterator(); It; ++It)
	{
		const FPerson* P = World.GetEntities().FindPerson(It.Key());
		if (!P || !P->IsOnMap()) { It.RemoveCurrent(); }
	}

	// 先派工作（出城的人这回合接着按工作行动），再管城里的人：跑派人那棵树（Content/XW/Data/AI/Dispatch.json）
	// 玩家操控的犹格文明：人等玩家下令（托管了的照工作做）
	const bool bPlayer = World.IsPlayerControlled(CivHandle) && !World.bRulesRunPlayerCiv;   // 托管长跑：犹格文明的人照别国派、照别国做
	if (!bPlayer)
	{
		FDispatchTreeContext Dispatch{ World, CivHandle, Stats };
		XWAITree::Run(EAITreeKind::Dispatch, &Dispatch);
		if (World.bRulesRunPlayerCiv) { World.Errands.Walks.Remove(World.GetProtagonist()); }   // 托管长跑：主角坐镇首都，不派他出去
		if (!XWInstitutions::IsDutyTakenOver(World, CivHandle, TEXT("Duty.Garrison"))) { XW_TICK(StaffGarrisons(World, CivHandle, Stats)); }   // 驻守：城边的本国人进城补足驻军；立了圣战署由它办
	}
	else
	{
		XW_TICK(StaffSpecialists(World, CivHandle, Stats));   // 城里的岗位自动排（首都也自动；锁了岗的不动）
		FieldFoundCity(World, CivHandle, Stats); FieldExplore(World, CivHandle, Stats); FieldPreach(World, CivHandle, Stats); FieldTrial(World, CivHandle, Stats); FieldExploreSites(World, CivHandle, Stats);   // 职守是机构的事，不等玩家
		RunFieldDuty(World, CivHandle, TEXT("Duty.Rescue"), TEXT("Rescue"), [&](int32) { DispatchRescuers(World, CivHandle, Stats); });
	}

	const TArray<FPersonHandle> People = Civ->People;   // 下令可能改名单：先拷一份（注册表序）
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		// 只管本文明站在地图上的、没在交战的普通人；商人走商路、失控者 / 怪物 / 倒下的人另有规则（交战归 `RunBattles`）
		if (!P || !P->IsOnMap() || !P->IsStanding() || P->IsMonster() || P->Civilization != CivHandle) { continue; }
		if (IsTradeMerchant(World, H) || XWBattleState::FindZoneOf(World, H) != INDEX_NONE) { continue; }
		if (World.bRulesRunPlayerCiv && P->bProtagonist) { continue; }   // 托管长跑：主角的个人行动不替他做（他的令由 XWAutopilot 下）
		if (bPlayer && (P->bProtagonist || XWCommand::IsGranted(World, H)))   // 主角与神授的人：玩家给的事照做，其余等玩家
		{
			if (World.Errands.Walks.Contains(H))
			{
				TArray<FXWCommand> Orders;
				RunDelegated(World, H, *P, Stats, Orders);
				for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
			}
			continue;
		}
		// 玩家文明里没神授的人照他自己的 AI：手上有派遣的照工作做，没有的回城做城里的岗位
		XW_DIAG_SCOPE("RunPeople: each person");
		TArray<FXWCommand> Orders;
		DecidePerson(World, H, *P, Stats, Orders);
		for (const FXWCommand& Order : Orders) { IssueOne(World, Stats, Order); }
	}
}

void ListExpandCandidates(FXWWorld& World, FCivilizationHandle Civ, FName Edict, TArray<FExpandCandidate>& Out, bool bPlayer, FName* OutBlock)
{
	FRuleStats Stats;
	TGuardValue<TArray<FExpandCandidate>*> Guard(SendContext().Collect, &Out);
	TGuardValue<bool> PlayerGuard(SendContext().bPlayer, bPlayer);
	TGuardValue<FName> BlockGuard(SendContext().Block, NAME_None);
	if (Edict == TEXT("SendExplore")) { DispatchExplorers(World, Civ, Stats); ExploreInitiative(World, Civ, Stats); }
	else if (Edict == TEXT("SendFoundCity")) { DispatchSettler(World, Civ, Stats); }
	else if (Edict == TEXT("SendExpedition")) { DispatchExpedition(World, Civ, Stats); }
	else if (Edict == TEXT("SendTrial")) { DispatchTrialTeam(World, Civ, Stats); }
	else if (Edict == TEXT("SendRescue")) { DispatchRescuers(World, Civ, Stats); }
	if (OutBlock) { *OutBlock = SendContext().Block; }
}

FString GetExpandBlockReason(FXWWorld& World, FCivilizationHandle Civ, FName Edict)
{
	TArray<FExpandCandidate> Out;
	FName Block;
	ListExpandCandidates(World, Civ, Edict == FName(TEXT("Explore")) ? FName(TEXT("SendExplore")) : Edict, Out, true, &Block);
	const FString Key = TEXT("Rule.Block.") + Block.ToString();
	if (!Block.IsNone() && XWText::Has(*Key)) { return XWText::Str(*Key); }
	const FString PerEdict = TEXT("Rule.Block.None.") + Edict.ToString();   // 没记原因：这一道附近没有目标或没有能去的人
	return XWText::Has(*PerEdict) ? XWText::Str(*PerEdict) : XWText::Str(TEXT("Rule.Block.None"));
}

int32 RunExpandSlot(FXWWorld& World, FCivilizationHandle Civ, FName Edict, int32 Budget)
{
	if (Budget <= 0) { return 0; }
	FRuleStats& Stats = World.RuleStats.FindOrAdd(Civ);
	if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, static_cast<int32>(ECommandVerb::Num)); }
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
