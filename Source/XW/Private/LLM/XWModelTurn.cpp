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
		const int32 Period = FMath::Max(1, Config.KingPeriod);
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
		for (int32 I = 0; I < Civs.Num(); ++I)
		{
			const FCivilizationHandle Civ = Civs[I];
			const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
			if (!CivData) { continue; }
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);

			// 错峰：余 0 问王，余 1 问城主（最久没问过的先），余 2 留给精英（g6）
			const int32 Slot = (Turn + I) % Period;
			bool bKing = Slot == 0;
			TArray<FCityHandle> Governors;
			if (Period > 1 && Slot == 1)
			{
				TArray<FCityHandle> Order = Cities;
				Algo::StableSortBy(Order, [this](FCityHandle C) { const int32* T = LastAsked.Find(C); return T ? *T : MIN_int32; });
				for (int32 C = 0; C < Order.Num() && C < Config.GovernorsPerTurn; ++C) { Governors.Add(Order[C]); }
			}
			// 急事插队：上回合以来牵涉本国 / 这座城的事
			int32 Urgent = 0;
			for (const FWorldEvent& E : World.RecentEvents)
			{
				if (E.Turn < Turn - 1 || Urgent >= Config.UrgentCap) { continue; }
				const FString Name = EventName(E);
				if (!bKing && Config.UrgentKing.Contains(Name) && (E.Civ == Civ || E.OtherCiv == Civ)) { bKing = true; ++Urgent; continue; }
				if (Config.UrgentGovernor.Contains(Name) && E.City.IsSet() && Cities.Contains(E.City) && !Governors.Contains(E.City)) { Governors.Add(E.City); ++Urgent; }
			}
			if (!bKing && Governors.Num() == 0) { continue; }
			for (FCityHandle C : Governors) { LastAsked.Add(C, Turn); }

			const TSharedRef<FModelRequest> Request = MakeShared<FModelRequest>(XWModelPrompt::Build(World, Civ, bKing, Governors));
			if (Request->Questions.Num() == 0) { continue; }
			++State->Outstanding;

			TArray<TSharedPtr<FJsonValue>> Messages;
			Messages.Add(XWLLM::MakeMessage(TEXT("system"), Request->System));
			Messages.Add(XWLLM::MakeMessage(TEXT("user"), Request->User));
			TArray<TSharedPtr<FJsonValue>> Tools;
			Tools.Add(XWLLM::MakeTool(XWModelPrompt::GetToolName(), XWModelPrompt::GetToolDescription(), XWModelPrompt::GetToolParameters()));
			const TWeakPtr<FTurnState> Weak = State;
			const FString CivName = CivData->Name;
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

				FString Args;
				for (const FXWLLMToolCall& Call : Reply.ToolCalls) { if (Call.Name == XWModelPrompt::GetToolName()) { Args = Call.Arguments; break; } }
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
					Issues.Num() > 0 ? *FString::Printf(TEXT("，%d 处对不上"), Issues.Num()) : TEXT(""));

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
