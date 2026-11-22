// Copyright Epic Games, Inc. All Rights Reserved.

// 规则兜底的回合入口：每个文明先王、再各城主、再地图上的人；交战接着推；差事与外派工作对账；代批；交易当场答。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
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
// 第 116 问甲：大模型不再挑决策——原来挂给决策框架的大模型挑法（PickFromModel、ActiveSkip、PicksUsed、FModelPickerHook）删了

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

} // namespace XWRules
