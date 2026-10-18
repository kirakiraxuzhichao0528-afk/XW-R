// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWModelTurn.h"

#include "Algo/StableSort.h"
#include "Dom/JsonObject.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpManager.h"
#include "HttpModule.h"
#include "LLM/XWLLMClient.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Story/StoryEngine.h"
#include "World/Diplomacy.h"
#include "World/Chronicle.h"
#include "World/AIRules.h"
#include "World/AITactics.h"
#include "World/BehaviorTree.h"
#include "World/ModelPrompt.h"
#include "World/Observation.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

/** 这一回合的调度状态：回调拿弱引用，作废（`Cancel`）以后回来的回复直接丢掉 */
struct FXWModelTurn::FTurnState
{
	FXWModelTurn* Owner = nullptr;
	FXWWorld* World = nullptr;
	FRuleSkip Skip;
	int32 Outstanding = 0;
	/** 这回合发出去几个请求（等别的文明时的进度，A-5） */
	int32 Sent = 0;
	TFunction<void(const FRuleSkip&)> OnDone;
	/** 开始发请求的时刻、等待预算（g6a） */
	double StartedAt = 0.0;
	double Budget = 0.0;
	/** 这回合问了的战场：答案键 → 哪国、哪个战场（g6a；收尾时换成意图） */
	TMap<FString, TPair<FCivilizationHandle, FModelBattleAsk>> AskedBattles;
	/** 这回合以后的战场记忆：沿用的 + 问到答案的 */
	TMap<FCivilizationHandle, TArray<FBattleMemory>> NextMemory;
	/** 这回合问了的精英：答案键 → 精英（g6b） */
	TMap<FString, FPersonHandle> AskedElites;
	/** 每个请求的回调（回空重问时要再发一次，放在这里管生命期；2026-10-07） */
	TArray<TSharedPtr<TFunction<void(const FXWLLMReply&)>>> Handlers;
};

FXWModelTurn::~FXWModelTurn()
{
	if (DeadlineTicker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(DeadlineTicker); }
}

namespace
{
	FString JsonLine(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FString& S : In) { Out.Add(MakeShared<FJsonValueString>(S)); }
		return Out;
	}

	/** 事件种类的中文名（大事按编年史种类） */
	FString EventName(const FWorldEvent& E)
	{
		return E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindId((EChronicleKind)E.ChronicleKind)) : FString(GetWorldEventKindId(E.Kind));   // LLM.csv 里写英文 Id
	}
}

void FXWModelTurn::Begin(FXWWorld& World, bool bAsk, TFunction<void(const FRuleSkip&)> OnDone)
{
	Current = MakeShared<FTurnState>();
	Current->Owner = this;
	Current->World = &World;
	Current->OnDone = MoveTemp(OnDone);
	const TSharedPtr<FTurnState> State = Current;

	const FXWLLMConfig& Config = XWLLM::GetConfig();
	if (!bAsk || !Config.bValid) { BattleMemory.Reset(); EliteMemory.Reset(); }   // 关着大模型：战场、精英的记忆清空，之后照规则
	if (bAsk && Config.bValid)
	{
		State->Skip.bModelStories = true;   // 这一轮新发生的剧情等大模型下回合选（A-3i）
		const int32 Turn = World.GetCurrentTurn();
		TArray<XWAITree::FDecisionInfo> KingDecisions, GovernorDecisions;
		XWAITree::GetDecisions(EAITreeKind::King, KingDecisions);
		XWAITree::GetDecisions(EAITreeKind::Governor, GovernorDecisions);
		const float WearinessLine = XWAIRules::GetThreshold(TEXT("PeaceWarWeariness"));
		auto Happened = [&World, Turn](const TArray<FString>& Kinds, TFunctionRef<bool(const FWorldEvent&)> About)
		{
			for (const FWorldEvent& E : World.RecentEvents) { if (E.Turn >= Turn - 1 && Kinds.Contains(EventName(E)) && About(E)) { return true; } }
			return false;
		};

		// 每个文明这回合有选择的决策点 → 一个请求（还没发）
		struct FPending
		{
			FCivilizationHandle Civ;
			FString Name;
			TSharedRef<FModelRequest> Request;
			TArray<FCityHandle> Governors;
			/** 这回合问不问方针（g5d 补：限量时优先排上，否则要再等一整轮） */
			bool bDirection = false;
			/** 这回合问不问战术（g6a：限量时最先排上） */
			bool bBattle = false;
			/** 同一文明拆出来的第几个请求（2026-10-07：限量时各文明的第一个先） */
			int32 Part = 0;
			/** 带了政令：发出去就记下这个文明政令的现状（2026-10-07） */
			bool bPolicy = false;
			uint32 PolicySignature = 0;
		};
		TArray<FPending> Pending;
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
		for (int32 I = 0; I < Civs.Num(); ++I)
		{
			const FCivilizationHandle Civ = Civs[I];
			const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
			if (!CivData) { continue; }

			// 王：有候选就问的照列（没候选出题时自然不问）；外交看大事或定期
			const bool bDiplomacy = (Turn + I) % FMath::Max(1, Config.DiplomacyPeriod) == 0
				|| (WearinessLine > 0.0f && XWDiplomacy::GetWarWeariness(World, Civ) >= WearinessLine)
				|| Happened(Config.DiplomacyEvents, [Civ](const FWorldEvent& E) { return E.Civ == Civ || E.OtherCiv == Civ; });
			// 方针（g5d）：自己的周期，和外交的定期错开
			const int32 DirectionPeriod = FMath::Max(1, Config.DirectionPeriod);
			const bool bDirection = (Turn + I) % DirectionPeriod == ((Config.DirectionOffset % DirectionPeriod) + DirectionPeriod) % DirectionPeriod;
			// 政令（2026-10-07）：政体、槽、解锁的卡和上次问的时候不一样才问（第一次见到这个文明也问）
			uint32 PolicySignature = HashCombine(GetTypeHash(CivData->Policies.Government), GetTypeHash(CivData->Policies.Slots.Num()));
			for (const FPolicyCardDef& Card : XWPolicy::GetPolicyCards())
			{
				if (!Card.bAwaitingSystem && XWProgress::IsUnlocked(EUnlockType::PolicyCard, Card.Id, CivData->Progress, World.GetTrees()))
				{
					PolicySignature = HashCombine(PolicySignature, GetTypeHash(Card.Id));
				}
			}
			const uint32* OldPolicy = LastPolicySignature.Find(Civ);
			const bool bPolicy = !OldPolicy || *OldPolicy != PolicySignature;
			const bool bPlayer = World.IsPlayerControlled(Civ);   // 玩家操控的犹格文明（A-2）：王、城主是玩家，不问；交战、精英照问
			TSet<FString> King;
			for (const XWAITree::FDecisionInfo& D : KingDecisions)
			{
				if (bPlayer) { break; }
				if (D.When == TEXT("HasCandidates") || (D.When == TEXT("DiplomacyEventOrPeriodic") && bDiplomacy) || (D.When == TEXT("Periodic") && bDirection)
					|| (D.When == TEXT("NewPolicies") && bPolicy)) { King.Add(D.Name); }
			}
			const bool bPolicyAsked = KingDecisions.ContainsByPredicate([&King](const XWAITree::FDecisionInfo& D) { return D.When == TEXT("NewPolicies") && King.Contains(D.Name); });

			// 城主：排产在队列空了或城出事时问；打造、项目、开商路（隔回合问）同一座城隔几回合问一次（2026-10-07）。
			// 最久没问过的城先；一个请求最多带几个城主，只算真有题目的（Build 里截）
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			Algo::StableSortBy(Cities, [this](FCityHandle C) { const int32* T = LastAsked.Find(C); return T ? *T : MIN_int32; });
			TArray<FModelGovernorAsk> Governors;
			for (FCityHandle CityHandle : Cities)
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				if (!City || bPlayer) { continue; }
				const bool bBusy = City->ProductionQueue.Num() == 0
					|| Happened(Config.CityEvents, [CityHandle](const FWorldEvent& E) { return E.City == CityHandle; });
				const int32* LastPeriodic = LastAskedPeriodic.Find(CityHandle);
				const bool bPeriodic = !LastPeriodic || Turn - *LastPeriodic >= FMath::Max(1, Config.GovernorInterval);
				FModelGovernorAsk Ask;
				Ask.City = CityHandle;
				for (const XWAITree::FDecisionInfo& D : GovernorDecisions)
				{
					if (D.When == TEXT("HasCandidates") || (D.When == TEXT("QueueEmptyOrCityEvent") && bBusy) || (D.When == TEXT("EveryFewTurns") && bPeriodic)) { Ask.Decisions.Add(D.Name); }
				}
				if (Ask.Decisions.Num() > 0) { Governors.Add(MoveTemp(Ask)); }
			}
			// 战场（g6a）：和上次问过的一模一样就沿用上次的意图，否则问
			TArray<FModelBattleAsk> AllBattles, Battles;
			XWModelPrompt::FindBattles(World, Civ, AllBattles);
			if (bPlayer)   // 玩家操控的犹格文明：只问精英的战术（普通人等玩家）；领头的不是精英就不问
			{
				TSet<FPersonHandle> PlayerElites;
				XWRules::GetElitesOfCivilization(World, Civ, PlayerElites);
				AllBattles.RemoveAll([&PlayerElites](FModelBattleAsk& Ask)
				{
					Ask.Members.RemoveAll([&PlayerElites](FPersonHandle M) { return !PlayerElites.Contains(M); });
					return !PlayerElites.Contains(Ask.Leader) || Ask.Members.Num() == 0;
				});
			}
			const TArray<FBattleMemory>* OldMemory = BattleMemory.Find(Civ);
			for (const FModelBattleAsk& Ask : AllBattles)
			{
				const FBattleMemory* Same = OldMemory ? OldMemory->FindByPredicate([&Ask](const FBattleMemory& M) { return M.Signature == Ask.Signature; }) : nullptr;
				if (Same)
				{
					FBattleIntent Intent = Same->Intent;
					Intent.Members = Ask.Members;
					State->Skip.BattleIntents.Add(Intent);
					State->NextMemory.FindOrAdd(Civ).Add(*Same);
					continue;
				}
				if (Battles.Num() < Config.BattlesPerRequest) { Battles.Add(Ask); }
			}

			// 精英（g6b）：闲着、且刚闲下来 / 从没问过 / 闲满几回合才问；选了留在城里的这回合照样保留
			TArray<FPersonHandle> Elites;
			{
				TArray<FPersonHandle> Due;
				TArray<FCityHandle> EliteCities;
				World.GetCities().GetCitiesOf(Civ, EliteCities);
				for (FCityHandle CityHandle : EliteCities)
				{
					TArray<FPersonHandle> CityElites;
					XWRules::GetElites(World, CityHandle, CityElites);
					for (FPersonHandle E : CityElites)
					{
						FEliteMemory& M = EliteMemory.FindOrAdd(E);
						const bool bIdle = XWRules::IsEliteIdle(World, E);
						const bool bDue = bIdle && (M.LastAsked == MIN_int32 || M.bWasBusy || Turn - M.LastAsked >= FMath::Max(1, Config.EliteIdlePeriod));
						M.bWasBusy = !bIdle;
						if (M.bStay && bIdle) { State->Skip.Reserved.Add(E); }
						if (bDue) { Due.Add(E); }
					}
				}
				Algo::StableSortBy(Due, [this](FPersonHandle E) { return EliteMemory.FindRef(E).LastAsked; });
				for (FPersonHandle E : Due) { if (Elites.Num() < Config.ElitesPerRequest) { Elites.Add(E); } }
			}

			// 剧情（A-3i）：上回合发生、等大模型选的，先发生的先；犹格文明的剧情等玩家，不会在这里
			TArray<FString> Stories;
			{
				TArray<const FStoryRecord*> Awaiting;
				XWStoryEngine::GetAwaitingModel(World, Civ, Awaiting);
				for (const FStoryRecord* R : Awaiting) { if (Stories.Num() < Config.StoriesPerRequest) { Stories.Add(R->Id); } }
			}

			if (King.Num() == 0 && Governors.Num() == 0 && Battles.Num() == 0 && Elites.Num() == 0 && Stories.Num() == 0) { continue; }
			// 一个请求最多几个决策点，剩下的拆进同一文明的下一个请求（2026-10-07）；城主一回合总共最多带几个
			const bool bDirectionDue = KingDecisions.ContainsByPredicate([&King](const XWAITree::FDecisionInfo& D) { return D.When == TEXT("Periodic") && King.Contains(D.Name); });
			TSet<FString> KingPart = King;
			int32 GovernorsLeft = Config.GovernorsPerRequest;
			for (int32 Part = 0; Part < FMath::Max(1, Config.RequestsPerCiv); ++Part)
			{
				const TSharedRef<FModelRequest> Request = MakeShared<FModelRequest>(XWModelPrompt::Build(World, Civ, KingPart, Governors, Battles, Elites,
					FMath::Max(0, GovernorsLeft), FMath::Max(1, Config.QuestionsPerRequest), Stories));
				if (Request->Questions.Num() == 0) { break; }   // 都没候选：这回合没得选
				const TArray<FCityHandle> Asked = Request->GovernorsAsked;
				Pending.Add({ Civ, CivData->Name, Request, Asked, Part == 0 && bDirectionDue, Request->Battles.Num() > 0, Part, Part == 0 && bPolicyAsked, PolicySignature });
				// 这个请求带上了的，下一个请求不再带
				GovernorsLeft -= Asked.Num();
				Governors.RemoveAll([&Asked](const FModelGovernorAsk& G) { return Asked.Contains(G.City); });
				Battles.RemoveAll([&Request](const FModelBattleAsk& B) { for (const TPair<FString, FModelBattleAsk>& X : Request->Battles) { if (X.Value.Zone == B.Zone) { return true; } } return false; });
				Elites.RemoveAll([&Request](FPersonHandle E) { for (const TPair<FString, FPersonHandle>& X : Request->Elites) { if (X.Value == E) { return true; } } return false; });
				Stories.RemoveAll([&Request](const FString& Id) { for (const TPair<FString, FString>& X : Request->Stories) { if (X.Value == Id) { return true; } } return false; });
				KingPart.Reset();   // 王只在第一个请求里
				if ((Governors.Num() == 0 || GovernorsLeft <= 0) && Battles.Num() == 0 && Elites.Num() == 0 && Stories.Num() == 0) { break; }
			}
		}

		// 每回合限量：有交战要问的先（g6a），再带方针的（g5d 补；同一回合最多一个文明轮到方针），再按最久没问过的文明先，其余这回合走规则
		Algo::StableSort(Pending, [this](const FPending& A, const FPending& Bb)
		{
			if (A.bBattle != Bb.bBattle) { return A.bBattle; }
			if (A.bDirection != Bb.bDirection) { return A.bDirection; }
			if (A.Part != Bb.Part) { return A.Part < Bb.Part; }   // 各文明的第一个请求先（2026-10-07）
			const int32* TA = LastAskedCiv.Find(A.Civ);
			const int32* TB = LastAskedCiv.Find(Bb.Civ);
			return (TA ? *TA : MIN_int32) < (TB ? *TB : MIN_int32);
		});
		// 发几个：等待预算 × 并发 ÷ 平均每次秒数（g6a，用户定「控制在 30 秒内」），不超过硬上限
		const double PerRequest = FMath::Max(0.5, AvgSeconds > 0.0 ? AvgSeconds : (double)Config.EstimatedSeconds);
		const int32 Cap = FMath::Clamp(FMath::FloorToInt(Config.WaitBudgetSeconds * FMath::Max(1, Config.MaxConcurrent) / PerRequest), 1, Config.RequestsPerTurn);
		const int32 Wanted = Pending.Num();
		if (Pending.Num() > Cap) { Pending.RemoveAt(Cap, Pending.Num() - Cap); }
		int32 BattlesAsked = 0, ElitesAsked = 0, StoriesAsked = 0;
		for (const FPending& P : Pending) { BattlesAsked += P.Request->Battles.Num(); ElitesAsked += P.Request->Elites.Num(); StoriesAsked += P.Request->Stories.Num(); }
		UE_LOG(LogTemp, Display, TEXT("[XW.LLM] Turn %d schedule: sent %d / wanted %d (at %.1f s average, %d fit); battles reused %d, asked %d; elites asked %d, staying in city %d; stories asked %d"),
			Turn, Pending.Num(), Wanted, PerRequest, Cap, State->Skip.BattleIntents.Num(), BattlesAsked, ElitesAsked, State->Skip.Reserved.Num(), StoriesAsked);
		State->StartedAt = FPlatformTime::Seconds();
		State->Sent = Pending.Num();
		State->Budget = Config.WaitBudgetSeconds;

		for (const FPending& P : Pending)
		{
			const FCivilizationHandle Civ = P.Civ;
			const TSharedRef<FModelRequest> Request = P.Request;
			LastAskedCiv.Add(Civ, Turn);
			for (FCityHandle C : P.Governors)
			{
				LastAsked.Add(C, Turn);
				LastAskedPeriodic.Add(C, Turn);   // 隔回合问的那几项：从这回合起再隔几回合（带上了就算问过，没候选的那项也一样）
			}
			for (const TPair<FString, FModelBattleAsk>& B : Request->Battles) { State->AskedBattles.Add(B.Key, TPair<FCivilizationHandle, FModelBattleAsk>(Civ, B.Value)); }
			for (const TPair<FString, FPersonHandle>& E : Request->Elites) { State->AskedElites.Add(E.Key, E.Value); EliteMemory.FindOrAdd(E.Value).LastAsked = Turn; }
			++State->Outstanding;

			TArray<TSharedPtr<FJsonValue>> Messages;
			Messages.Add(XWLLM::MakeMessage(TEXT("system"), Request->System));
			Messages.Add(XWLLM::MakeMessage(TEXT("user"), Request->User));
			TArray<TSharedPtr<FJsonValue>> Tools;
			Tools.Add(XWLLM::MakeTool(XWModelPrompt::GetToolName(), XWModelPrompt::GetToolDescription(), XWModelPrompt::GetToolParameters()));
			const TWeakPtr<FTurnState> Weak = State;
			const FString CivName = P.Name;
			const TSharedPtr<TFunction<void(const FXWLLMReply&)>> Handler = MakeShared<TFunction<void(const FXWLLMReply&)>>();
			State->Handlers.Add(Handler);
			const TWeakPtr<TFunction<void(const FXWLLMReply&)>> WeakHandler = Handler;
			const bool bRetryEmpty = Config.bRetryEmpty;
			const bool bPolicy = P.bPolicy;
			const uint32 PolicySignature = P.PolicySignature;
			TSharedRef<int32> Attempt = MakeShared<int32>(0);
			*Handler = [Weak, Request, Civ, CivName, Messages, Tools, WeakHandler, bRetryEmpty, Attempt, bPolicy, PolicySignature](const FXWLLMReply& Reply)
			{
				const TSharedPtr<FTurnState> S = Weak.Pin();
				if (!S.IsValid()) { return; }   // 作废了（读档、重开、等超时）
				// 服务器回空：预算里还够等一次就重问一次（2026-10-07 用户定乙）
				if (bRetryEmpty && *Attempt == 0 && Reply.bOk && XWLLM::FindToolArguments(Reply, XWModelPrompt::GetToolName(), TEXT("answers")).IsEmpty())
				{
					const double Left = S->Budget - (FPlatformTime::Seconds() - S->StartedAt);
					const TSharedPtr<TFunction<void(const FXWLLMReply&)>> Self = WeakHandler.Pin();
					if (Self.IsValid() && Left > FMath::Max(3.0, S->Owner->AvgSeconds))
					{
						++*Attempt;
						UE_LOG(LogTemp, Display, TEXT("[XW.LLM] Turn %d %s: empty reply (%.1f s), asking again"), Request->Turn, *CivName, Reply.Seconds);
						XWLLM::SendChat(Messages, Tools, *Self);
						return;
					}
				}
				FXWWorld& W = *S->World;
				FRuleStats& Stats = W.RuleStats.FindOrAdd(Civ);
				if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
				++Stats.ModelAsked;
				Stats.ModelSeconds += Reply.Seconds;
				if (Reply.Seconds > 0.0) { double& Avg = S->Owner->AvgSeconds; Avg = Avg > 0.0 ? Avg * 0.7 + Reply.Seconds * 0.3 : Reply.Seconds; }   // 定下回合发几个（g6a）
				Stats.ModelQuestions += Request->Questions.Num();

				const FString Args = XWLLM::FindToolArguments(Reply, XWModelPrompt::GetToolName(), TEXT("answers"));
				const bool bFromText = !Args.IsEmpty() && !Reply.ToolCalls.ContainsByPredicate([](const FXWLLMToolCall& C) { return C.Name == XWModelPrompt::GetToolName(); });
				FString Error;
				TArray<FModelParsedAnswer> Parsed;
				TArray<FString> Issues;
				if (!Reply.bOk) { Error = Reply.Error; }
				else if (Args.IsEmpty()) { Error = TEXT("the tool was not called"); }
				else
				{
					XWModelPrompt::Parse(W, *Request, Args, S->Skip, Parsed, Issues);
					XWModelPrompt::Remember(W, *Request, Parsed, &S->Skip.MemoryWrites);   // 记忆（g6c）：答了就记，进存档；g7 跟着答案进回放日志
				}
				if (!Error.IsEmpty()) { ++Stats.ModelFailed; }
				else if (bPolicy) { S->Owner->LastPolicySignature.Add(Civ, PolicySignature); }   // 政令：答回来了才算问过，到下次政体、槽、卡变了再问；失败、超时的下回合再问
				Stats.ModelAnswered += Parsed.Num();

				// 漏答的决策点（走规则）
				TArray<FString> Missed;
				for (const TPair<FString, FString>& Q : Request->Questions)
				{
					if (!Parsed.ContainsByPredicate([&Q](const FModelParsedAnswer& A) { return A.Who + TEXT("|") + A.Decision == Q.Key; })) { Missed.Add(Q.Key); }
				}

				// 心理活动、调用日志
				TArray<TSharedPtr<FJsonValue>> AnswersJson;
				for (const FModelParsedAnswer& A : Parsed)
				{
					FMindEntry M;
					M.Turn = Request->Turn;
					M.Civ = CivName;
					M.Who = A.Who;
					M.Decision = A.Decision;
					M.Choices = A.Choices;
					M.Reason = A.Reason;
					M.Monologue = A.Monologue;
					if (!A.Action.IsEmpty()) { M.Commands.Add((A.Who.StartsWith(TEXT("剧情·")) ? TEXT("剧情：") : TEXT("精英：")) + A.Action); }   // 精英要做的事（g6b）、剧情的路线（A-3i）
					if (!A.Tactic.IsNone())   // 战术（g6a）不是令，写成一句给人看
					{
						const XWAITactics::FTacticDef* Tactic = XWAITactics::FindTactic(A.Tactic);
						const FPerson* Focus = A.Focus.IsSet() ? W.GetEntities().FindPerson(A.Focus) : nullptr;
						M.Commands.Add(FString::Printf(TEXT("战术「%s」%s"), Tactic ? *Tactic->Name : *A.Tactic.ToString(), Focus ? *(TEXT("，集火") + Focus->Name) : TEXT("")));
					}
					for (const FXWCommand& C : A.Commands)
					{
						const FCommandResult Check = XWCommand::Check(W, C);
						M.Commands.Add(XWObserve::DescribeCommand(W, C) + (Check.bOk ? FString() : FString::Printf(TEXT("（检查：下不了 %s）"), *Check.Code)));
					}
					TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
					O->SetStringField(TEXT("who"), A.Who);
					O->SetStringField(TEXT("decision"), A.Decision);
					O->SetArrayField(TEXT("choices"), Strings(A.Choices));
					O->SetStringField(TEXT("reason"), A.Reason);
					O->SetStringField(TEXT("monologue"), A.Monologue);
					O->SetArrayField(TEXT("commands"), Strings(M.Commands));
					AnswersJson.Add(MakeShared<FJsonValueObject>(O));
					S->Owner->Mind.Add(MoveTemp(M));
				}
				if (S->Owner->Mind.Num() > 200) { S->Owner->Mind.RemoveAt(0, S->Owner->Mind.Num() - 200); }

				TArray<FString> Asked;
				for (const TPair<FString, FString>& Q : Request->Questions) { Asked.AddUnique(Q.Key.Left(Q.Key.Find(TEXT("|")))); }
				TSharedRef<FJsonObject> Line = MakeShared<FJsonObject>();
				Line->SetNumberField(TEXT("turn"), Request->Turn);
				Line->SetStringField(TEXT("civ"), CivName);
				Line->SetArrayField(TEXT("asked"), Strings(Asked));
				Line->SetNumberField(TEXT("questions"), Request->Questions.Num());
				Line->SetBoolField(TEXT("ok"), Error.IsEmpty());
				if (!Error.IsEmpty()) { Line->SetStringField(TEXT("error"), Error); }
				if (bFromText) { Line->SetBoolField(TEXT("fromText"), true); }   // 没调用工具，答案是从正文里取的
				if (Reply.bOk && Args.IsEmpty())   // 取不到答案：留下模型说了什么
				{
					TArray<FString> CallNames;
					for (const FXWLLMToolCall& C : Reply.ToolCalls) { CallNames.Add(C.Name); }
					Line->SetStringField(TEXT("finishReason"), Reply.FinishReason);
					Line->SetArrayField(TEXT("toolCalls"), Strings(CallNames));
					Line->SetStringField(TEXT("reply"), Reply.Content.Left(600));
					if (!Reply.Reasoning.IsEmpty()) { Line->SetStringField(TEXT("reasoning"), Reply.Reasoning.Left(600)); }
					if (Reply.Content.IsEmpty() && Reply.Reasoning.IsEmpty()) { Line->SetStringField(TEXT("rawBody"), Reply.RawBody.Left(1500)); }
				}
				Line->SetNumberField(TEXT("seconds"), FMath::RoundToDouble(Reply.Seconds * 100.0) / 100.0);
				Line->SetNumberField(TEXT("queuedSeconds"), FMath::RoundToDouble(Reply.QueuedSeconds * 100.0) / 100.0);
				Line->SetNumberField(TEXT("promptTokens"), Reply.PromptTokens);
				Line->SetNumberField(TEXT("completionTokens"), Reply.CompletionTokens);
				Line->SetArrayField(TEXT("answers"), AnswersJson);
				Line->SetArrayField(TEXT("missed"), Strings(Missed));
				Line->SetArrayField(TEXT("issues"), Strings(Issues));
				S->Owner->WriteLog(JsonLine(Line));
				UE_LOG(LogTemp, Display, TEXT("[XW.LLM] Turn %d %s: %s, %.1f s, answered %d / %d decision points%s"), Request->Turn, *CivName,
					Error.IsEmpty() ? TEXT("ok") : *(TEXT("failed: ") + Error), Reply.Seconds, Parsed.Num(), Request->Questions.Num(),
					*(FString(bFromText ? TEXT(" (no tool call, parsed from text)") : TEXT("")) + (Issues.Num() > 0 ? FString::Printf(TEXT(", %d mismatches"), Issues.Num()) : FString())));

				if (--S->Outstanding <= 0) { Finish(S); }
			};
			XWLLM::SendChat(Messages, Tools, *Handler);
		}
	}
	if (State->Outstanding == 0) { Finish(State); return; }

	// 等待预算到点就收尾（g6a）：还没回来的这回合交给规则。只拿弱引用：调度对象没了、这回合收尾了就自己停
	if (DeadlineTicker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(DeadlineTicker); }
	const TWeakPtr<FTurnState> WeakState = State;
	DeadlineTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakState](float)
	{
		const TSharedPtr<FTurnState> S = WeakState.Pin();
		if (!S.IsValid() || !S->Owner || S->Owner->Current != S) { return false; }
		if (FPlatformTime::Seconds() - S->StartedAt < S->Budget) { return true; }
		UE_LOG(LogTemp, Warning, TEXT("[XW.LLM] Waited %.0f s (budget), %d requests still pending: rules take this turn"), S->Budget, S->Outstanding);
		Finish(S);
		return false;
	}), 0.25f);
}

void FXWModelTurn::Finish(const TSharedPtr<FTurnState>& State)
{
	if (!State.IsValid() || !State->Owner || State->Owner->Current != State) { return; }
	// 问到的战术换成意图（g6a），连同沿用的一起记下来给下回合比
	for (const TPair<FString, TPair<FCivilizationHandle, FModelBattleAsk>>& B : State->AskedBattles)
	{
		const FModelAnswer* Answer = State->Skip.Answers.Find(B.Key);
		if (!Answer || Answer->Tactic.IsNone()) { continue; }
		FBattleIntent Intent;
		Intent.Civ = B.Value.Key;
		Intent.Members = B.Value.Value.Members;
		Intent.Tactic = Answer->Tactic;
		Intent.Focus = Answer->Focus;
		Intent.Reason = Answer->Reason;
		State->Skip.BattleIntents.Add(Intent);
		State->NextMemory.FindOrAdd(Intent.Civ).Add({ B.Value.Value.Signature, Intent });
	}
	State->Owner->BattleMemory = MoveTemp(State->NextMemory);
	// 问到的精英（g6b）：选了留在城里就记下、这回合起保留；选了别的就不再保留；没答上的照旧
	for (const TPair<FString, FPersonHandle>& E : State->AskedElites)
	{
		const FModelAnswer* Answer = State->Skip.Answers.Find(E.Key);
		if (!Answer || !Answer->bElite) { continue; }
		const bool bStay = Answer->EliteChoice.Kind == FEliteOption::EKind::Stay;
		State->Owner->EliteMemory.FindOrAdd(E.Value).bStay = bStay;
		if (bStay) { State->Skip.Reserved.Add(E.Value); } else { State->Skip.Reserved.Remove(E.Value); }
	}
	TFunction<void(const FRuleSkip&)> Done = MoveTemp(State->OnDone);
	const FRuleSkip Skip = MoveTemp(State->Skip);
	State->Owner->Current.Reset();
	if (Done) { Done(Skip); }
}

bool FXWModelTurn::GetProgress(int32& OutDone, int32& OutTotal) const
{
	if (!Current.IsValid()) { return false; }
	OutTotal = Current->Sent;
	OutDone = FMath::Max(0, Current->Sent - Current->Outstanding);
	return true;
}

void FXWModelTurn::WaitBlocking()
{
	if (!Current.IsValid()) { return; }
	// 等到等待预算为止（g6a），和游戏里一样
	const double Deadline = Current->StartedAt + Current->Budget;
	while (Current.IsValid() && FPlatformTime::Seconds() < Deadline)
	{
		FHttpModule::Get().GetHttpManager().Tick(0.05f);
		FPlatformProcess::Sleep(0.05f);
	}
	if (Current.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW.LLM] Waited %.0f s (budget), %d requests still pending: rules take this turn"), Current->Budget, Current->Outstanding);
		Finish(Current);
	}
}

void FXWModelTurn::Cancel()
{
	Current.Reset();
	BattleMemory.Reset();   // 世界换了：战场、精英的记忆作废
	EliteMemory.Reset();
}

void FXWModelTurn::WriteLog(const FString& Line) const
{
	if (LogPath.IsEmpty()) { return; }
	FFileHelper::SaveStringToFile(Line + TEXT("\n"), *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}
