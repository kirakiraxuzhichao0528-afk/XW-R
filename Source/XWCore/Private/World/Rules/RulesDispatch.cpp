// Copyright Epic Games, Inc. All Rights Reserved.

// 派人出城：派遣敕令（派遣、岗位、召回）、派队、改良选址、挑人与外派名额。

#include "World/Rules.h"
#include "World/Aging.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/** 派一个人出城做这份工作：出城那一格挑离目标最近的；成了就记上工作 */
	/** 外派工作对应的差事种类（传教、出征）：别的工作不开差事 */
	FName JobErrandKind(EPersonJobKind Kind)
	{
		switch (Kind)   // 派出城的外派工作都记一桩差事；建改良到了那一格开 TileWork，探宝、闯神迹到了探索点由探索开它自己的「探索」差事（这里再开会占住队长、进不去）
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
}

/**
 * 「在路上」差事：外派工作里自己没有差事的几种——建改良、探查藏宝点、闯神迹在路上那一段，召回——
 * 派出时开一桩 `Travel`（Goal = 去做什么，目标 = 去哪），到了地方开正式那一桩时自动收尾（差事账里城里的岗位那一套），召回进了城收尾。
 * 让差事账看得到每个实际占着做事的人；走路的打算是差事账里的一段 `Errands.Walks`
 */
const FName TravelKind(TEXT("Travel"));

namespace
{
	bool NeedsTravelErrand(EPersonJobKind Kind)
	{
		return Kind == EPersonJobKind::Improve || Kind == EPersonJobKind::Explore || Kind == EPersonJobKind::Trial || Kind == EPersonJobKind::Return;
	}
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

namespace
{
	/** 派出去传教、出征时开一桩差事：差事记期限、进展、结果，走路还是这里的外派工作带着 */
	void StartJobErrand(FXWWorld& World, FPersonHandle Who, const FPersonJob& Job)
	{
		EnsureTravelErrand(World, Who, Job);   // 建改良、探查、闯神迹、召回：先记「在路上」
		const FName Kind = JobErrandKind(Job.Kind);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (const FErrand* Old = XWErrands::FindOngoingOf(World, Who); Old && Old->Kind != Kind && (Old->Kind == TEXT("Garrison") || Old->Kind == TEXT("Scout")))
		{
			XWErrands::Finish(World, Old->Id, true);   // 换了外派工作（驻守、侦察换成别的）：旧的那桩收尾（一人一事）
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
		// 拿 INDEX_NONE 去量距离会炸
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

	/** 一直做下去的外派工作（驻守、自动探索）：派遣一来先撂下 */
	bool IsOngoingJob(EPersonJobKind Kind) { return Kind == EPersonJobKind::Garrison || Kind == EPersonJobKind::Scout || Kind == EPersonJobKind::Return; }   // 召回路上再派遣：照新的走

	/** 撂下一直做的活：驻守、自动探索的工作放下；当着专家的先离岗 */
	void DropOngoingWork(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who)
	{
		if (const FErrand* E = XWErrands::FindOngoingOf(World, Who)) { XWErrands::Finish(World, E->Id, true); }   // 一直做的那一桩差事收尾
		if (const FPersonJob* Job = World.Errands.Walks.Find(Who); Job && IsOngoingJob(Job->Kind)) { World.Errands.Walks.Remove(Who); }
		if (const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(Who); Post.IsSet())   // 在楼里工作的先出来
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
		StartJobErrand(World, Who, Job);   // 传教、出征是一桩差事
		++Stats.Dispatched;
		return true;
	}

	// ---- 派遣（首都的人也下派遣）：王下派遣（过听令） ----

	struct FSendEdictDef { EPersonJobKind Kind; const TCHAR* Edict; };
	const FSendEdictDef SendEdictDefs[] = {
		{ EPersonJobKind::FoundCity, TEXT("SendFoundCity") }, { EPersonJobKind::Explore, TEXT("SendExplore") }, { EPersonJobKind::Preach, TEXT("Preach") },
		{ EPersonJobKind::Trial, TEXT("SendTrial") }, { EPersonJobKind::Rescue, TEXT("SendRescue") }, { EPersonJobKind::Expedition, TEXT("SendExpedition") },
		{ EPersonJobKind::Improve, TEXT("SendImprove") }, { EPersonJobKind::Garrison, TEXT("SendGarrison") }, { EPersonJobKind::Scout, TEXT("SendScout") },   // 让人做事的都进派遣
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

	/** 这个人派出去要不要王下派遣：有王、不是王本人（首都的人也下派遣、过听令）；
	 *  律令之前只有开国者、没有王（下不了敕令），直接派 */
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
			if (Job.TargetTile == INDEX_NONE && Job.Kind == EPersonJobKind::Preach)   // 只给了城（玩家下的传教）：站到城边能站的一格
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

	/** 改良这类在城里管的派遣由谁经手（改良归城主是 D7-2 第七节；照城主空缺的规则走是推断）：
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
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, static_cast<int32>(ECommandVerb::Num)); }
		bool bLead = false;
		for (FPersonJob& J : Jobs) { J.Delegate = C.Delegate; }   // 经手人跟着这一趟走
		for (int32 I = 0; I < Team.Num(); ++I)
		{
			DropOngoingWork(World, Stats, Team[I]);   // 先撂下手头一直做的活
			const bool bOk = IsOutside(World, Team[I]) ? (World.Errands.Walks.Add(Team[I], Jobs[I]), StartJobErrand(World, Team[I], Jobs[I]), ++Stats.Dispatched, true) : SendOutNow(World, Stats, Team[I], Jobs[I], C.Reason);
			if (I == 0) { bLead = bOk; }
		}
		return bLead;
	}

	/** 城里的岗位：派遣「耕地」「专家岗」就是替他下个人指令（耕这一格 / 当专家），来源记规则 */
	FXWCommand PostOrderOf(const FXWCommand& C)
	{
		FXWCommand O;
		O.Verb = ECommandVerb::WorkTile;   // 进楼、耕地都是「在这一格工作」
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
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, static_cast<int32>(ECommandVerb::Num)); }
		DropOngoingWork(World, Stats, C.Actor);
		const FXWCommand O = PostOrderOf(C);
		if (!XWCommand::Issue(World, O).bOk) { return false; }
		FErrandOrder Order;   // 记一桩一直做的差事（每种派遣都记账）
		Order.Kind = FName(TEXT("Farm"));   // 去格上工作：地或楼都记这一种
		Order.Issuer = FNetNode::Of(C.Issuer);
		Order.Beneficiary = FHolder::Treasury(P->Civilization);
		Order.Leader = C.Actor;
		Order.Target = O.City.IsSet() ? FNetNode::Of(O.City) : FNetNode::Of(World.GetCities().GetCityOf(C.Actor));
		Order.TargetTile = O.Tile;
		XWErrands::Start(World, Order);
		return true;
	}

	/** 召回（给玩家打断派遣，AI 不用）：对象是本国在外面、或手上有外派工作 / 差事的人 */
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
		EnsureTravelErrand(World, C.Target, Job);   // 召回也记「在路上」，进了城收尾
		return true;
	}

	/**
	 * 「派一队去闯」没带格（神迹可闯祈愿的提议只记了那一处的格 Slot）：照派人树当场挑一队——
	 * 候选里去这一处的（各人的格里有它；指定了领头的就要是他领头）第一队，填上领头、同去的、各人的格、出发城
	 */
	bool FillTrialTeam(const FXWWorld& World, FXWCommand& C)
	{
		const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
		if (!Issuer || !Issuer->Civilization.IsSet() || C.Slot == INDEX_NONE) { return false; }
		TArray<FExpandCandidate> All;
		ListExpandCandidates(const_cast<FXWWorld&>(World), Issuer->Civilization, TEXT("SendTrial"), All, true);   // 只列不派、不改世界（列候选那一路只记下这一队）
		for (const FExpandCandidate& X : All)
		{
			if (X.Edict != FName(TEXT("SendTrial")) || X.Team.Num() == 0 || !X.Tiles.Contains(C.Slot)) { continue; }
			if (C.Actor.IsSet() && X.Team[0] != C.Actor) { continue; }
			C.Actor = X.Team[0];
			C.People.Reset();
			for (int32 K = 1; K < X.Team.Num(); ++K) { C.People.Add(X.Team[K]); }
			C.Tiles = X.Tiles;
			C.City = X.Home;
			C.TargetCity = X.TargetCity;
			C.Ids.Reset();
			if (!X.Id.IsNone()) { C.Ids.Add(X.Id); }
			C.Reason = X.Why;
			return true;
		}
		return false;
	}

	struct FRegisterSendEdicts
	{
		FRegisterSendEdicts()
		{
			XWEdicts::FEdictDispatch D;
			D.Check = &CheckSendEdict;
			D.Run = &RunSendEdict;
			for (const FSendEdictDef& Def : SendEdictDefs) { XWEdicts::SetDispatch(Def.Edict, D); }
			XWEdicts::FEdictDispatch Trial = D;   // 闯神迹多一样：没带格时当场挑一队（批准神迹可闯祈愿）
			Trial.Fill = &FillTrialTeam;
			XWEdicts::SetDispatch(TEXT("SendTrial"), Trial);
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
}
FSendContext& SendContext() { static FSendContext C; return C; }
/** 开拓类那几片（探查、探索点、探路、建城、出征、闯神迹、从城里派人救人）只在机构职守、别国的单独一格、列候选时跑；派人树本身不以王的名义下 */
bool& DutyRunning() { static bool b = false; return b; }
bool& SlotRunning() { static bool b = false; return b; }
bool LeftToDuty(const FXWWorld& World, FCivilizationHandle Civ) { (void)World; (void)Civ; return !DutyRunning() && !SlotRunning() && !SendContext().Collect; }

namespace
{
	/**
	 * 派一队人出城做这份工作（Team[0] 领头）：王本人直接走；别的人王下一道派遣（首都的人也是）（领头的人听令）。
	 * 机构职守派的记经手人（不替王答讨价还价）；列候选时只记下不派。返回领头的派没派成
	 */
	bool SendTeamNow(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why);
	FPersonHandle CityHandlerFor(const FXWWorld& World, const FPersonJob& Job);
}
bool SendTeam(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why)
{
	if (Team.Num() == 0 || Jobs.Num() != Team.Num()) { return false; }
	FSendContext& Ctx = SendContext();
	if (Ctx.Collect)   // 只列候选：记下这一队，不派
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

namespace
{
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
		E.Delegate = SendContext().Delegate.IsSet() ? SendContext().Delegate : CityHandlerFor(World, Jobs[0]);   // 经手人；改良由城主经手
		if (!E.Delegate.IsSet() && World.IsPlayerControlled(P->Civilization) && Jobs[0].Kind == EPersonJobKind::Improve) { E.Source = ECommandSource::Rule; }   // 犹格之国的城没人经手：以王本人的授权由规则照办（讨价还价照规则答）
		FCommandResult R = XWAIDecisions::IssueAsKing(World, E);   // 讨价还价不替玩家答：机构代下的按拖延算，王亲自下的进谕令单
		XWDiag::Count(TEXT("SendEdict"), FName(*(E.Id.ToString() + TEXT(".") + (R.bOk ? FString(TEXT("Ok")) : R.Code))), P->Civilization.Index);
		return R.bOk;
	}
}

bool SendOut(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who, const FPersonJob& Job, const FString& Why)
{
	return SendTeam(World, Stats, { Who }, { Job }, Why);
}

// ---- 建改良 ----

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
	FMovementCostParams Walk = XWMovement::GetBaseMovementParams(World);   // 路按世界时代
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return Walk; }
	Walk.bAbyssEnterable = true;   // 寻路不避开吞舟渊
	Walk.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"), Civ->Progress, World.GetTrees());
	Walk.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ->Progress, World.GetTrees());   // 攀岩
	XWHomeTerrain::FillMovement(World, CivHandle, Walk);   // 各神的地形特色：克苏鲁的海、哈斯塔的山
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
 * 离看得见的敌人「遇敌回撤距离」+ 1 格以内的不去；人站不上去的（没解开近海涉水的水格）不去；从城中心走不到的（隔着断崖的高台）不去。
 * 建城规划里排着改良的，先照规划里第一个改良项去（那一格还建得成、走得到才算）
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
	const int32 SafeDistance = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
	const TArray<int32> Threats = VisibleThreatTiles(World, CivHandle);
	TArray<FImproveTarget> Candidates;
	// 人得站得上去才建得了（渔船在海岸、湖泊：没点亮航海就到不了）
	const FMovementCostParams Walk = CivWalkParams(World, CivHandle);
	// 出城是直接站到城周围一格，再从那里走：所以「走得到」= 从城周围某一格走得到（城中心不能穿过，周围的格可能在别的台子上）
	TArray<int32> Ring;
	World.GetGrid().GetNeighbors(City.CenterTile, Ring);
	Ring.RemoveAll([&World, &Walk](int32 T) { return !XWMovement::IsStandable(World.GetMap(), T, Walk); });
	const FCityHandle CityHandle = World.GetCities().GetTileOwner(City.CenterTile);
	const bool bFloodRisk = XWDisasters::IsEligible(World, CityHandle, EDisasterKind::Flood);   // 减灾的改良估分
	const bool bDroughtRisk = XWDisasters::IsEligible(World, CityHandle, EDisasterKind::Drought);
	const bool bFireRisk = XWDisasters::IsEligible(World, CityHandle, EDisasterKind::Fire);   // 会烧的城：林场的防火
	// 建城规划里排着改良（营建敕令插在最前）：取规划里第一个改良项，那一格在本城、没被占、见过、站得上去、建得成、走得到就直接去，不进打分
	if (const FCityPlan* Plan = XWCityPlans::Find(World, CityHandle))
	{
		if (const FCityPlanItem* Item = Plan->Items.FindByPredicate([](const FCityPlanItem& I) { return I.Kind == ECityPlanKind::Improvement; }))
		{
			const int32 Tile = Item->Tile;
			if (City.OwnedTiles.Contains(Tile) && !Taken.Contains(Tile) && Knowledge->IsExplored(Tile) && XWMovement::IsStandable(World.GetMap(), Tile, Walk)
				&& XWImprove::CanBuildAt(World, CivHandle, Tile, Item->Id) == EImproveResult::Ok
				&& (Ring.Contains(Tile) || Ring.ContainsByPredicate([&](int32 From) { return PathExists(World, *Knowledge, Walk, From, Tile); })))
			{
				const FTile& Seen = Knowledge->GetBelievedMap().GetTile(Tile);
				FTile After = Seen;
				After.Improvement = XWImprovements::FindId(Item->Id);
				After.bImprovementPillaged = false;
				const float Gain = XWAIRules::WeightedYield(FYieldTable::GetPlaceholder().ComputeTileYields(After, &Civ->Progress), Civ)
					- XWAIRules::WeightedYield(FYieldTable::GetPlaceholder().ComputeTileYields(Seen, &Civ->Progress), Civ);
				return { Tile, Item->Id, TNumericLimits<float>::Max(), Gain, Worked.Contains(Tile) };
			}
		}
	}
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
			if (const FResourceDefinition* Res = Seen.Resource.IsValid() ? XWResources::Find(Seen.Resource) : nullptr;   // 开战略资源、奇珍：进的是存量不是产出，另加分（各国领土里的战略资源格常没开，打造会卡在战略资源）
				Res && (Res->Class == EResourceClass::Strategic || Res->Class == EResourceClass::Luxury) && Def.Improves(Res->Name) && XWResources::IsVisibleTo(*Res, &Civ->Progress))
			{
				Score += XWAIRules::GetThreshold(Res->Class == EResourceClass::Strategic ? TEXT("ImproveStrategicBonus") : TEXT("ImproveLuxuryBonus"));
			}
			for (const FModifierEntry& M : Def.Mitigation)   // 减灾的改良（堤坝、水渠）：这城会闹这种灾、这一格还没被护着才加分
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

FString ImproveWhy(const FXWWorld& World, const FImproveTarget& T, bool bShowGain)
{
	const FImprovementDef* Def = XWImprovements::Find(T.Id);
	const FHexOffset O = World.GetGrid().ToOffset(T.Tile);
	return XWText::Fmt(bShowGain ? TEXT("Rule.Why.ImproveGo") : TEXT("Rule.Why.ImproveGoNoGain"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Improvement"), FText::FromString(Def ? Def->DisplayName : T.Id.ToString()), TEXT("Gain"), XWText::Num(T.Gain, 1), TEXT("Worked"), FText::FromString(T.bWorked ? XWText::Str(TEXT("Rule.Why.Worked")) : FString()));
}

/** 他的主神爱不爱这种关系变化（神 → 兴趣「所爱」；求注视的人照这个去做事） */
bool GazeGodLoves(const FXWWorld& World, FPersonHandle H, const TCHAR* Change)
{
	const FPerson* P = World.GetEntities().FindPerson(H);
	const int32 I = XWInterests::Find(Change);
	return P && P->MainGod.IsSet() && I != INDEX_NONE && XWNetwork::Get(World, FNetNode::Of(P->MainGod), TEXT("Desire"), FNetNode::OfInterest(I)) > 0.0f;
}

/**
 * 主教候选：司祭、理性容量 + 身上凝固的理性够主教门槛、体内神性还没到——在修行岗、圣地当专家凝聚最快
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

/** 这个人做这类工作的倾向倍数（个人目标） */
float JobLean(const FXWWorld& World, FPersonHandle H, EPersonJobKind Kind)
{
	float Lean = 1.0f;
	const FName Goal = XWAIDecisions::GetGoal(World, H);   // 个人目标：求知的先去探索、闯神迹，敬神的先去传教
	if ((Goal == TEXT("AimKnowledge") && (Kind == EPersonJobKind::Explore || Kind == EPersonJobKind::Trial)) || (Goal == TEXT("AimFaith") && Kind == EPersonJobKind::Preach))
	{
		Lean *= XWAIRules::GetThreshold(TEXT("GoalJobLean"));
	}
	else if (Goal == TEXT("AimGaze") && Kind == EPersonJobKind::Preach && GazeGodLoves(World, H, TEXT("Change.Faith")))   // 求注视：主神爱「信仰传开」的先去传教
	{
		Lean *= XWAIRules::GetThreshold(TEXT("GoalJobLean"));
	}
	return Lean;
}

/** 派谁出城：「耕作的那格产出最低」的市民，没分到格的优先；城主和王不派；驻军不够时不派驻守要留的人；教义倾向这类工作的人更先派 */
/** 派得出去的人（派遣的承办人要的）：不是主角、成年、手上没有差事在办（人不能分身） */
bool IsSendable(const FXWWorld& World, FPersonHandle H, const FPerson& P)
{
	return !P.bProtagonist && !XWCommand::IsGranted(World, H) && XWLifeStage::IsAdult(P) && !XWErrands::IsBusy(World, H)   // 神授的人归玩家
		&& !XWAging::IsAtLifespan(World, H, P);   // 到了寿命、年头可能老死的不派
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
	const float GarrisonNeed = XWAIRules::GetThreshold(TEXT("GarrisonStrengthPerLeaning")) * static_cast<float>(Garrison.Leaning);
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
	if (SendContext().bPlayer)   // 玩家列候选：城里留够最少的人就行（外派比例与附近有敌是 AI 的谨慎）
	{
		return City.Citizens.Num() - static_cast<int32>(XWAIRules::GetThreshold(TEXT("MinStayInCity")));
	}
	const int32 Danger = static_cast<int32>(XWAIRules::GetThreshold(TEXT("RetreatEnemyDistance"))) + 1;
	if (VisibleThreatTiles(World, City.Civilization).ContainsByPredicate([&World, &City, Danger](int32 T) { return World.GetGrid().GetDistance(T, City.CenterTile) <= Danger; }))
	{
		return 0;
	}
	int32 Out = 0;
	for (const TPair<FPersonHandle, FPersonJob>& J : World.Errands.Walks) { if (J.Value.Home == CityHandle) { ++Out; } }
	const int32 Ratio = FMath::Max(1, static_cast<int32>(XWAIRules::GetThreshold(TEXT("OutworkPopulationRatio"))));
	const int32 Pop = City.Citizens.Num();
	return FMath::Min((Pop + Out) / Ratio - Out, Pop - static_cast<int32>(XWAIRules::GetThreshold(TEXT("MinStayInCity"))));
}

} // namespace XWRules
