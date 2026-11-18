// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Autopilot.h"

#include "Core/XWDiag.h"
#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "World/AIDecisions.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Bonds.h"
#include "World/CityGrowth.h"
#include "World/Commands.h"
#include "World/Cases.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Errands.h"
#include "World/Memorials.h"
#include "World/Observation.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/PlayerEvents.h"
#include "World/Rules.h"
#include "World/XWWorld.h"
#include "World/YogStart.h"
#include "Entity/SequenceTable.h"

namespace
{
	const FName AutoCategory(TEXT("Autopilot"));

	void Note(const FString& Key) { XWDiag::Count(AutoCategory, FName(*Key), INDEX_NONE); }

	/** 托管长跑的读数（不进存档；只在这一局里用） */
	struct FAutopilotStats
	{
		int32 Turns = 0;
		TSet<int32> PresenceErrands;
	};
	FAutopilotStats& Stats() { static FAutopilotStats S; return S; }

	/** 犹格的能力：先试一下，还没解锁（序列不够）的不下、只记一笔 */
	bool Unlocked(FXWWorld& World, FXWCommand C, const TCHAR* What)
	{
		C.Source = ECommandSource::Player;
		C.Issuer = World.GetProtagonist();
		const FCommandResult R = XWCommand::Check(World, C);
		if (R.Code == TEXT("YogLocked")) { Note(FString::Printf(TEXT("Ability.%s.Locked"), What)); return false; }
		return true;
	}

	FCommandResult Issue(FXWWorld& World, FXWCommand C, const TCHAR* What)
	{
		C.Source = ECommandSource::Player;
		if (!C.Issuer.IsSet()) { C.Issuer = World.GetProtagonist(); }
		const FCommandResult R = XWCommand::Issue(World, C);
		Note(FString::Printf(TEXT("Cmd.%s.%s"), What, R.bOk ? TEXT("Ok") : *R.Code));
		return R;
	}

	// --- 剧情：一律第一项（用户定 1 乙） --------------------------------------------

	void ChooseStories(FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<const FStoryRecord*> Awaiting;
		XWStoryEngine::GetAwaiting(World, Civ, Awaiting);
		TArray<FString> Ids;
		for (const FStoryRecord* R : Awaiting) { Ids.Add(R->Id); }
		for (const FString& Id : Ids)
		{
			const FStoryRecord* R = World.StoryState.Records.FindByPredicate([&Id](const FStoryRecord& X) { return X.Id == Id && X.bAwaitingPlayer; });
			const FStoryDef* Story = R ? XWStory::FindStory(Id) : nullptr;
			if (!Story) { continue; }
			TArray<FStoryRoute> Routes;
			XWStoryEngine::ListRoutes(World, *Story, XWStoryEngine::MakeBinding(World, *R), 32, Routes);
			if (Routes.Num() == 0) { continue; }
			const FStoryRoute* First = &Routes[0];
			auto Less = [](const TArray<int32>& A, const TArray<int32>& B)
			{
				for (int32 I = 0; I < FMath::Min(A.Num(), B.Num()); ++I) { if (A[I] != B[I]) { return A[I] < B[I]; } }
				return A.Num() < B.Num();
			};
			for (const FStoryRoute& Route : Routes) { if (Less(Route.Path, First->Path)) { First = &Route; } }   // 每次抉择都选第一个
			FXWCommand C;
			C.Verb = ECommandVerb::ChooseStory;
			C.Id = FName(*Id);
			for (int32 Step : First->Path) { C.Ids.Add(FName(*FString::FromInt(Step))); }
			Issue(World, C, TEXT("ChooseStory"));
		}
	}


	// --- 王树：以玩家的身份下 ---------------------------------------------------------

	void RunKing(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivObservation Obs = XWObserve::ObserveCivilization(World, Civ);
		TArray<FXWCommand> Orders;
		XWRules::DecideKing(World, Obs, Orders);
		for (FXWCommand& O : Orders)
		{
			O.Source = ECommandSource::Player;
			O.Issuer = World.GetProtagonist();
			const FCommandResult R = XWAIDecisions::IssueAsKing(World, O);
			Note(FString::Printf(TEXT("King.%s.%s"), GetCommandVerbId(O.Verb), R.bOk ? TEXT("Ok") : *R.Code));
		}
	}

	/** 正式游戏里临世之外的王树（用户 11-18 第 104 ~ 107 问甲）：只留答别国的议和与交易（`AcceptPeace / RejectPeace / AnswerDeal`，以后改成突发祈愿）；
	 *  选星回临世，某条树干空了 `AI.ResearchIdleYears` 年还没人选才按王的志向补一颗；议和、派使节、赠礼是敕令，临世外不再去试 */
	const FXWWorld*& IdleWorld() { static const FXWWorld* W = nullptr; return W; }
	TMap<int32, int32>& IdleSince() { static TMap<int32, int32> M; return M; }   // 树干 → 空出来的回合（只在内存：读档后从读档那一回合重新数）

	void RunKingOutsideCourt(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		if (IdleWorld() != &World) { IdleWorld() = &World; IdleSince().Reset(); }
		const int32 Now = World.GetCurrentTurn();
		const int32 Wait = FMath::Max(1, FMath::RoundToInt(XWParams::Get<FAIParams>().ResearchIdleYears * FMath::Max(1, World.AgingParams.TurnsPerYear)));
		TSet<int32> Overdue;
		for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
		{
			if (!CivData->Progress.GetCurrentResearch((EProgressTree)T).IsNone()) { IdleSince().Remove(T); continue; }
			if (Now - IdleSince().FindOrAdd(T, Now) >= Wait) { Overdue.Add(T); }
		}
		const FCivObservation Obs = XWObserve::ObserveCivilization(World, Civ);
		TArray<FXWCommand> Orders;
		XWRules::DecideKing(World, Obs, Orders);
		for (FXWCommand& O : Orders)
		{
			if (O.Verb == ECommandVerb::SetResearch)
			{
				const FProgressNode* N = World.GetTrees().FindNode(O.Id);
				if (!N || !Overdue.Contains((int32)N->Tree)) { continue; }   // 第 104 问甲：平时在临世里选
			}
			else if (O.Verb != ECommandVerb::AcceptPeace && O.Verb != ECommandVerb::RejectPeace && O.Verb != ECommandVerb::AnswerDeal) { continue; }   // 第 106 问甲：敕令类临世外不试
			O.Source = ECommandSource::Player;
			O.Issuer = World.GetProtagonist();
			const FCommandResult R = XWAIDecisions::IssueAsKing(World, O);
			if (R.bOk && O.Verb == ECommandVerb::SetResearch) { if (const FProgressNode* N = World.GetTrees().FindNode(O.Id)) { IdleSince().Remove((int32)N->Tree); } }
			Note(FString::Printf(TEXT("Chores.%s.%s"), GetCommandVerbId(O.Verb), R.bOk ? TEXT("Ok") : *R.Code));
		}
	}

	// --- 玩家替身：代批、犹格的能力 ---------------------------------------------------

	/** 每年：例行、表、差事三组交最信任的近臣代批（没交过、或交的人不在了） */
	void DelegateRescripts(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPersonHandle Hero = World.GetProtagonist();
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		FPersonHandle Best;
		float BestTrust = -BIG_NUMBER;
		for (FPersonHandle H : CivData->People)
		{
			if (H != XWOffices::GetHead(World, Civ, TEXT("Inst.Chamberlain"))) { continue; }   // 2.0 落地 B7：近臣换成宫务大臣府办事的人
			const float Trust = XWBonds::GetEffective(World, Hero, TEXT("Trust"), H);
			if (Trust > BestTrust) { BestTrust = Trust; Best = H; }
		}
		if (!Best.IsSet()) { return; }
		for (const TCHAR* Group : { TEXT("Routine"), TEXT("Memo"), TEXT("Errand") })
		{
			const FPersonHandle* Now = World.Memorials.Delegates.Find(Group);
			if (Now && *Now == Best) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::DelegateRescript;
			C.Id = Group;
			C.Target = Best;
			Issue(World, C, TEXT("DelegateRescript"));
		}
	}

	void UseAbilities(FXWWorld& World, FCivilizationHandle Civ, bool bYear)
	{
		const FPersonHandle Hero = World.GetProtagonist();
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		if (bYear)   // 万子同感（亚当借的）：王最不信的二级官
		{
			FPersonHandle Pick;
			float Lowest = BIG_NUMBER;
			for (FPersonHandle H : CivData->People)
			{
				const FOfficeDef* O = H != Hero ? XWOffices::GetOffice(World, H) : nullptr;
				if (!O || !XWOffices::IsKingLevel(*O)) { continue; }
				const float Trust = XWBonds::GetEffective(World, Hero, TEXT("Trust"), H);
				if (Trust < Lowest) { Lowest = Trust; Pick = H; }
			}
			FXWCommand C;
			C.Verb = ECommandVerb::YogPanel;
			C.Target = Pick;
			if (Pick.IsSet() && Unlocked(World, C, TEXT("YogPanel"))) { Issue(World, C, TEXT("YogPanel")); }
		}
		// 无所不知：本国在探索的队伍（一个差事一次）；血脉牵引（亚当借的）：本国最险的差事（败露几率最高）
		const FErrand* Riskiest = nullptr;
		float Risk = -1.0f;
		for (const FErrand& E : World.Errands.List)
		{
			const FPerson* Leader = World.GetEntities().FindPerson(E.Leader);
			if (E.Status != EErrandStatus::Active || !Leader || Leader->Civilization != Civ) { continue; }
			if (E.Kind == TEXT("Explore") && Leader->IsOnMap() && !Stats().PresenceErrands.Contains(E.Id))
			{
				FXWCommand C;
				C.Verb = ECommandVerb::YogPresence;
				C.Tile = Leader->TileIndex;
				if (Unlocked(World, C, TEXT("YogPresence")) && Issue(World, C, TEXT("YogPresence")).bOk) { Stats().PresenceErrands.Add(E.Id); }
			}
			const float R = XWErrands::GetExposureChance(World, E);
			if (R > Risk) { Risk = R; Riskiest = &E; }
		}
		FXWCommand Fate;
		Fate.Verb = ECommandVerb::YogFate;
		Fate.Slot = Riskiest ? Riskiest->Id : INDEX_NONE;
		if (Riskiest && Unlocked(World, Fate, TEXT("YogFate"))) { Issue(World, Fate, TEXT("YogFate")); }
	}

	// --- 挡回合的玩家事件 -------------------------------------------------------------

	/** 饿肚子选谁：城里最老的（王、主角除外） */
	FPersonHandle PickStarve(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		FPersonHandle Pick;
		float Oldest = -1.0f;
		for (FPersonHandle H : City ? City->Citizens : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Age > Oldest && XWCityGrowth::CanStarve(World, CityHandle, H)) { Oldest = P->Age; Pick = H; }
		}
		return Pick;
	}

	/** 一卷案照建议处理（2.0 落地 C1-5）：交办没立内政部就改准；不理就不动 */
	void HandleCaseBySuggestion(FXWWorld& World, FCivilizationHandle Civ, const FDocCase& Case, bool bMustHandle)
	{
		FName Act = XWCases::SuggestFor(World, Case);
		if (Act == FName(TEXT("Act.Ignore"))) { if (!bMustHandle) { return; } Act = TEXT("Act.Approve"); }
		if (Act == FName(TEXT("Act.Delegate")) && !XWCases::CanHandle(World, Civ, Case.Thread, Act)) { Act = TEXT("Act.Approve"); }
		FXWCommand C;
		C.Verb = ECommandVerb::HandleCase;
		C.Slot = Case.Thread;
		C.Id = Act;
		Issue(World, C, TEXT("HandleCase"));
	}

	/** 突发的案：处理完才能结束这一年（用户 11-08） */
	void HandleSuddenCases(FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<const FDocCase*> Open;
		XWCases::GetOpen(World, Civ, Open);
		TArray<int32> Threads;
		for (const FDocCase* C : Open) { if (C->bSudden && !C->bWithheld) { Threads.Add(C->Thread); } }
		for (int32 T : Threads) { if (const FDocCase* C = XWDocs::FindCase(World, T)) { HandleCaseBySuggestion(World, Civ, *C, true); } }
	}

	void RunKing(FXWWorld& World, FCivilizationHandle Civ);

	/** 托管临世的一段（C1-5 起：呈册那一段照建议处理案卷册；C1-6 起：批阅文书那一段替王下敕令） */
	void RunCourtSegment(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(World);
		if (Seg && Seg->Id == FName(TEXT("Seg.Docs")))   // 敕令只在临世里下（C1-6）：规则兜底的王那一套，再跑一遍朝廷（敕令按神谕牌加权，C1-10）
		{
			RunKing(World, Civ);
			XWAIDecisions::RunCourt(World, Civ, true);
			return;
		}
		if (!Seg || Seg->Id != FName(TEXT("Seg.Memorials"))) { return; }
		TArray<const FDocCase*> Book;
		XWCases::GetBook(World, Civ, Book);
		TArray<int32> Threads;
		for (const FDocCase* C : Book) { Threads.Add(C->Thread); }
		for (int32 T : Threads) { if (const FDocCase* C = XWDocs::FindCase(World, T)) { HandleCaseBySuggestion(World, Civ, *C, false); } }
	}

	/** 处理一件；处理了返回 true（处理没处理掉，下一圈再 Collect 看） */
	bool Handle(FXWWorld& World, FCivilizationHandle Civ, const FPlayerEvent& E)
	{
		const FName K = E.Kind;
		FXWCommand C;
		if (K == TEXT("Story")) { ChooseStories(World, Civ); return true; }
		if (K == TEXT("Idle")) { C.Verb = ECommandVerb::Standby; C.Issuer = E.Person; return Issue(World, C, TEXT("Standby")).bOk; }
		if (K == TEXT("Memorials"))   // 急奏：再批一遍（可透支）；还在就明确留中；突发的案照建议处理（C1-5）；正式游戏（没有替身）突发留给玩家（C3 10b）
		{
			if (World.bPlayerStandIn) { HandleSuddenCases(World, Civ); }
			XWAIDecisions::RunCourt(World, Civ, true);
			TArray<int32> Ids;
			for (const FMemorial& M : World.Memorials.List) { if (M.Civ == Civ && M.bUrgent && M.Status == EMemorialStatus::Pending && !XWMemorials::GetDelegateFor(World, M).IsSet()) { Ids.Add(M.Id); } }
			for (int32 Id : Ids)
			{
				FXWCommand H;
				H.Verb = ECommandVerb::Rescript;
				H.Id = TEXT("Hold");
				H.Slot = Id;
				Issue(World, H, TEXT("RescriptHold"));
			}
			return true;
		}
		if (K == TEXT("Starving"))
		{
			C.Verb = ECommandVerb::Starve;
			C.City = E.City;
			C.Target = PickStarve(World, E.City);
			return C.Target.IsSet() && Issue(World, C, TEXT("Starve")).bOk;
		}
		if (!E.PutOffKey.IsEmpty())   // 信仰动荡、倒下、被传教：先不管
		{
			C.Verb = ECommandVerb::PutOff;
			C.Id = FName(*E.PutOffKey);
			return Issue(World, C, TEXT("PutOff")).bOk;
		}
		if (K == TEXT("Production") && E.City.IsSet())   // 首都的队列空了：照城主树排一项（城主树在回合开始才跑）
		{
			FRandomStream Rand(World.GetWorldSeed() + World.GetCurrentTurn());
			TArray<FXWCommand> Orders;
			XWRules::DecideGovernor(World, XWObserve::ObserveCity(World, E.City), Rand, Orders);
			bool bOk = false;
			for (FXWCommand& O : Orders)
			{
				if (O.Verb != ECommandVerb::EnqueueBuilding && O.Verb != ECommandVerb::EnqueueWonder) { continue; }
				O.Issuer = World.GetProtagonist();
				bOk |= Issue(World, O, TEXT("Enqueue")).bOk;
			}
			return bOk;
		}
		return false;   // 别的没有替身的做法
	}

	void ResolveEvents(FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FPlayerEvent> Events;
		for (int32 Round = 0; Round < 3; ++Round)
		{
			XWPlayerEvents::Collect(World, Civ, Events);
			bool bAny = false;
			for (const FPlayerEvent& E : Events)
			{
				if (!E.bBlocking || E.bPutOff) { continue; }
				if (!World.bPlayerStandIn && E.Kind == TEXT("Memorials")) { continue; }   // 第 120 问甲（Q-164）：正式游戏急奏这一支整段跳过，突发留在祈愿栏、挡「结束这一年」
				bAny = true;
				if (Round == 0) { Note(FString::Printf(TEXT("Event.%s.Seen"), *E.Kind.ToString())); }
				Handle(World, Civ, E);
			}
			if (!bAny) { return; }
		}
		XWPlayerEvents::Collect(World, Civ, Events);   // 转了三圈还挡着的：卡住（真游戏里结束回合按钮会挡住）
		for (const FPlayerEvent& E : Events)
		{
			if (!E.bBlocking || E.bPutOff) { continue; }
			if (!World.bPlayerStandIn && E.Kind == TEXT("Memorials")) { continue; }   // 同上：留给玩家，不算卡住
			Note(FString::Printf(TEXT("Event.%s.Stuck"), *E.Kind.ToString()));
			UE_LOG(LogTemp, Display, TEXT("[XW.Auto] turn %d stuck: %s %s"), World.GetCurrentTurn(), *E.Kind.ToString(), *E.Text);
		}
	}
}

namespace XWAutopilot
{

bool Begin(FXWWorld& World)
{
	Stats() = FAutopilotStats();
	TArray<int32> Sites;
	XWYogStart::RecommendSites(World, 1, Sites);
	if (Sites.Num() == 0) { UE_LOG(LogTemp, Error, TEXT("[XW.Auto] no recommended site for the Yog capital")); return false; }
	const EYogStartResult Found = XWYogStart::Found(World, Sites[0], XWYogStart::SuggestCityName(World));
	if (Found != EYogStartResult::Ok) { UE_LOG(LogTemp, Error, TEXT("[XW.Auto] cannot found the Yog capital: %s"), GetYogStartResultId(Found)); return false; }
	World.bRulesRunPlayerCiv = true;
	World.bPlayerStandIn = true;
	UE_LOG(LogTemp, Display, TEXT("[XW.Auto] Yog capital founded at tile %d; autopilot on"), Sites[0]);
	return true;
}

void RunTurn(FXWWorld& World, bool bInGame)
{
	if (!World.bPlayerStandIn || World.bGameOver) { return; }
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
	if (!Civ.IsSet() || !World.GetEntities().FindPerson(World.GetProtagonist())) { return; }
	const bool bYear = XWAging::IsNewYear(World);
	if (XWCourtDay::Begin(World)) { do { RunCourtSegment(World, Civ); } while (XWCourtDay::Next(World)); }   // 托管临世：该开临世的回合开一次、按段走完（C1-1）；各段替主角做的事 C1-10 往里加
	ChooseStories(World, Civ);
	if (bYear) { DelegateRescripts(World, Civ); }
	RunKing(World, Civ);
	XWAIDecisions::RunCourt(World, Civ, true);
	XWAIDecisions::AnswerBargainsAsPlayer(World);
	if (!bInGame) { UseAbilities(World, Civ, bYear); }
	XWAIDecisions::AnswerBargainsAsPlayer(World);
	ResolveEvents(World, Civ);
	// 读数（精力、劳累 2026-11-07 删，D1-4）
	FAutopilotStats& S = Stats();
	++S.Turns;
}

void RunChores(FXWWorld& World)
{
	if (World.bGameOver) { return; }
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
	if (!Civ.IsSet() || !World.GetEntities().FindPerson(World.GetProtagonist())) { return; }
	const bool bYear = XWAging::IsNewYear(World);
	ChooseStories(World, Civ);
	if (bYear) { DelegateRescripts(World, Civ); }
	RunKingOutsideCourt(World, Civ);   // 第 104 ~ 106 问甲：只答议和与交易；选星回临世（空了一年才补）；敕令类不试
	// 第 107 问甲：不再 RunCourt —— 临世外不替玩家批奏章、不读心声；年里的突发祈愿留在祈愿栏，开着的挡「结束这一年」（XWMemorials::CountBlocking）
	// 第 110 问甲：不再替玩家答讨价还价——谕令单第四步当场答；批阅文书「调查核实」开了条件弹谕令单简版答；没答的下一回合清掉（这道令没下成，不挡结束这一年）
	ResolveEvents(World, Civ);   // 突发（Memorials 那一支）没有替身时不办，留给玩家
}

void Report(const FXWWorld& World)
{
	if (!World.bPlayerStandIn) { return; }
	const FAutopilotStats& S = Stats();
	const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
	UE_LOG(LogTemp, Display, TEXT("[XW.Auto] turns %d | protagonist %s | game over %s"),
		S.Turns, Hero ? *FString::Printf(TEXT("alive, rank %s"), GetSequenceRankId(Hero->Rank)) : TEXT("dead"), World.bGameOver ? TEXT("yes") : TEXT("no"));
	if (const TMap<FName, XWDiag::FCount>* Got = XWDiag::GetCounts().Find(AutoCategory))
	{
		TArray<FName> Keys;
		Got->GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& K : Keys) { UE_LOG(LogTemp, Display, TEXT("[XW.Auto] %s %d"), *K.ToString(), Got->FindChecked(K).Total); }
	}
}

} // namespace XWAutopilot
