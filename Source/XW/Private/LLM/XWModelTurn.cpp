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
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "World/Chronicle.h"
#include "World/AIRules.h"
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
	TFunction<void(const FRuleSkip&)> OnDone;
};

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
		return E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindName((EChronicleKind)E.ChronicleKind)) : FString(GetWorldEventKindName(E.Kind));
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
	if (bAsk && Config.bValid)
	{
		const int32 Turn = World.GetCurrentTurn();
		TArray<XWAITree::FDecisionInfo> KingDecisions, GovernorDecisions;
		XWAITree::GetDecisions(EAITreeKind::King, KingDecisions);
		XWAITree::GetDecisions(EAITreeKind::Governor, GovernorDecisions);
		const float WearinessLine = XWAIRules::GetThreshold(TEXT("议和厌战线"));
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
				|| (WearinessLine > 0.0f && CivData->WarWeariness >= WearinessLine)
				|| Happened(Config.DiplomacyEvents, [Civ](const FWorldEvent& E) { return E.Civ == Civ || E.OtherCiv == Civ; });
			// 方针（g5d）：自己的周期，和外交的定期错开
			const int32 DirectionPeriod = FMath::Max(1, Config.DirectionPeriod);
			const bool bDirection = (Turn + I) % DirectionPeriod == ((Config.DirectionOffset % DirectionPeriod) + DirectionPeriod) % DirectionPeriod;
			TSet<FString> King;
			for (const XWAITree::FDecisionInfo& D : KingDecisions)
			{
				if (D.When == TEXT("有候选就问") || (D.When == TEXT("外交大事或定期") && bDiplomacy) || (D.When == TEXT("定期") && bDirection)) { King.Add(D.Name); }
			}

			// 城主：队列空了或城出事；最久没问过的城先，每个请求最多几个
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			Algo::StableSortBy(Cities, [this](FCityHandle C) { const int32* T = LastAsked.Find(C); return T ? *T : MIN_int32; });
			TArray<FModelGovernorAsk> Governors;
			for (FCityHandle CityHandle : Cities)
			{
				if (Governors.Num() >= Config.GovernorsPerRequest) { break; }
				const FCity* City = World.GetCities().Find(CityHandle);
				if (!City) { continue; }
				const bool bBusy = City->ProductionQueue.Num() == 0
					|| Happened(Config.CityEvents, [CityHandle](const FWorldEvent& E) { return E.City == CityHandle; });
				FModelGovernorAsk Ask;
				Ask.City = CityHandle;
				for (const XWAITree::FDecisionInfo& D : GovernorDecisions)
				{
					if (D.When == TEXT("有候选就问") || (D.When == TEXT("队列空或城出事") && bBusy)) { Ask.Decisions.Add(D.Name); }
				}
				if (Ask.Decisions.Num() > 0) { Governors.Add(MoveTemp(Ask)); }
			}
			if (King.Num() == 0 && Governors.Num() == 0) { continue; }
			const TSharedRef<FModelRequest> Request = MakeShared<FModelRequest>(XWModelPrompt::Build(World, Civ, King, Governors));
			if (Request->Questions.Num() == 0) { continue; }   // 都没候选：这回合没得选
			TArray<FCityHandle> Asked;
			for (const FModelGovernorAsk& G : Governors) { Asked.Add(G.City); }
			Pending.Add({ Civ, CivData->Name, Request, Asked, KingDecisions.ContainsByPredicate([&King](const XWAITree::FDecisionInfo& D)
				{
					return D.When == TEXT("定期") && King.Contains(D.Name);
				}) });
		}

		// 每回合限量：最久没问过的文明先，其余这回合走规则
		// 带方针的先（g5d 补，用户 2026-10-06 定甲；同一回合最多一个文明轮到方针），再按最久没问过的文明先
		Algo::StableSort(Pending, [this](const FPending& A, const FPending& Bb)
		{
			if (A.bDirection != Bb.bDirection) { return A.bDirection; }
			const int32* TA = LastAskedCiv.Find(A.Civ);
			const int32* TB = LastAskedCiv.Find(Bb.Civ);
			return (TA ? *TA : MIN_int32) < (TB ? *TB : MIN_int32);
		});
		const int32 Cap = FMath::Max(0, Config.RequestsPerTurn);
		if (Pending.Num() > Cap) { Pending.RemoveAt(Cap, Pending.Num() - Cap); }

		for (const FPending& P : Pending)
		{
			const FCivilizationHandle Civ = P.Civ;
			const TSharedRef<FModelRequest> Request = P.Request;
			LastAskedCiv.Add(Civ, Turn);
			for (FCityHandle C : P.Governors) { LastAsked.Add(C, Turn); }
			++State->Outstanding;

			TArray<TSharedPtr<FJsonValue>> Messages;
			Messages.Add(XWLLM::MakeMessage(TEXT("system"), Request->System));
			Messages.Add(XWLLM::MakeMessage(TEXT("user"), Request->User));
			TArray<TSharedPtr<FJsonValue>> Tools;
			Tools.Add(XWLLM::MakeTool(XWModelPrompt::GetToolName(), XWModelPrompt::GetToolDescription(), XWModelPrompt::GetToolParameters()));
			const TWeakPtr<FTurnState> Weak = State;
			const FString CivName = P.Name;
			XWLLM::SendChat(Messages, Tools, [Weak, Request, Civ, CivName](const FXWLLMReply& Reply)
			{
				const TSharedPtr<FTurnState> S = Weak.Pin();
				if (!S.IsValid()) { return; }   // 作废了（读档、重开、等超时）
				FXWWorld& W = *S->World;
				FRuleStats& Stats = W.RuleStats.FindOrAdd(Civ);
				if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
				++Stats.ModelAsked;
				Stats.ModelSeconds += Reply.Seconds;
				Stats.ModelQuestions += Request->Questions.Num();

				const FString Args = XWLLM::FindToolArguments(Reply, XWModelPrompt::GetToolName(), TEXT("answers"));
				const bool bFromText = !Args.IsEmpty() && !Reply.ToolCalls.ContainsByPredicate([](const FXWLLMToolCall& C) { return C.Name == XWModelPrompt::GetToolName(); });
				FString Error;
				TArray<FModelParsedAnswer> Parsed;
				TArray<FString> Issues;
				if (!Reply.bOk) { Error = Reply.Error; }
				else if (Args.IsEmpty()) { Error = TEXT("没有调用工具"); }
				else { XWModelPrompt::Parse(W, *Request, Args, S->Skip, Parsed, Issues); }
				if (!Error.IsEmpty()) { ++Stats.ModelFailed; }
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
				UE_LOG(LogTemp, Display, TEXT("[XW.LLM] 第 %d 回合「%s」：%s，%.1f 秒，答 %d / %d 个决策点%s"), Request->Turn, *CivName,
					Error.IsEmpty() ? TEXT("成功") : *(TEXT("失败：") + Error), Reply.Seconds, Parsed.Num(), Request->Questions.Num(),
					*(FString(bFromText ? TEXT("（没调工具，从正文取）") : TEXT("")) + (Issues.Num() > 0 ? FString::Printf(TEXT("，%d 处对不上"), Issues.Num()) : FString())));

				if (--S->Outstanding <= 0) { Finish(S); }
			});
		}
	}
	if (State->Outstanding == 0) { Finish(State); }
}

void FXWModelTurn::Finish(const TSharedPtr<FTurnState>& State)
{
	if (!State.IsValid() || !State->Owner || State->Owner->Current != State) { return; }
	TFunction<void(const FRuleSkip&)> Done = MoveTemp(State->OnDone);
	const FRuleSkip Skip = MoveTemp(State->Skip);
	State->Owner->Current.Reset();
	if (Done) { Done(Skip); }
}

void FXWModelTurn::WaitBlocking()
{
	if (!Current.IsValid()) { return; }
	// 并发是 1 时请求一个一个发：最长等「超时 × 请求数」再留点余量
	const double Deadline = FPlatformTime::Seconds() + XWLLM::GetConfig().TimeoutSeconds * (Current->Outstanding + 1) + 10.0;
	while (Current.IsValid() && FPlatformTime::Seconds() < Deadline)
	{
		FHttpModule::Get().GetHttpManager().Tick(0.05f);
		FPlatformProcess::Sleep(0.05f);
	}
	if (Current.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW.LLM] 等回复超时：还没回来的当作没答，走规则"));
		Finish(Current);
	}
}

void FXWModelTurn::Cancel()
{
	Current.Reset();
}

void FXWModelTurn::WriteLog(const FString& Line) const
{
	if (LogPath.IsEmpty()) { return; }
	FFileHelper::SaveStringToFile(Line + TEXT("\n"), *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}
