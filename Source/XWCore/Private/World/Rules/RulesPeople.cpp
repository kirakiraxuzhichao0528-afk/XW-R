// Copyright Epic Games, Inc. All Rights Reserved.

// 地图上的人：走路、回城、普通人树（遇敌应对、按工作做、驻守、自动探索）、托管。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
// ---------------- 普通人（第 d 步） ----------------

bool IsTradeMerchant(const FXWWorld& World, FPersonHandle Person)
{
	return World.TradeRoutes.ContainsByPredicate([Person](const FTradeRoute& R) { return R.Merchant == Person; });
}

/**
 * 朝目标走一步：只在见过的格里寻路（用户 2026-10-04 定甲：见过的格地形已知，不读没去过的地方），
 * 按本人移动规则、不穿城、不进不让进的领土、控制区同 `PlanPath`；
 * 然后在这回合的「移动」候选里挑路上最远的那一格。走不了返回 false
 */

bool MoveToward(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, int32 Goal, const FString& Why, TArray<FXWCommand>& Out, FJobEnd* OutFail)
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

namespace
{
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

namespace
{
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
}

/** 寻访邻国（2.0 落地 B8-4）：探路的工作 Id 是这个时，TargetCity 是要找的那一国离首都最近的城（只当方向用，路照样只走见过的格） */
const FName SeekNeighborJobId(TEXT("SeekNeighbor"));

namespace
{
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

namespace
{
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
}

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

} // namespace XWRules
