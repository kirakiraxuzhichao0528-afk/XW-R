// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWModelDesk.h"

#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpManager.h"
#include "HttpModule.h"
#include "LLM/XWLLMClient.h"
#include "Misc/FileHelper.h"
#include "World/AIRules.h"
#include "World/ModelDesk.h"
#include "World/Dialogue.h"
#include "World/Dossier.h"
#include "World/Commands.h"
#include "World/Documents.h"
#include "World/Memorials.h"
#include "World/Errands.h"
#include "World/XWWorld.h"
#include "Story/StoryEngine.h"

FXWModelDesk::~FXWModelDesk()
{
	if (IdleTicker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(IdleTicker); }
}

void FXWModelDesk::Cancel()
{
	++Generation;
	Book.Reset();
	Pending = 0;
}

void FXWModelDesk::AskAhead(const FXWWorld& World)
{
	if (!XWLLM::IsEnabled() || !XWLLM::GetConfig().bValid) { return; }
	const int32 TurnFor = World.GetCurrentTurn() + 1;
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
	const int32 PerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
	const bool bGoalYear = TurnFor % PerYear == 0;   // 下一回合是年头：个人目标要想（L8b-2，用户定 2 丙）
	const int32 PerAsk = FMath::Max(1, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("ModelPeoplePerAsk"))));
	for (FCivilizationHandle Civ : Civs)
	{
		if (World.IsPlayerControlled(Civ)) { continue; }   // 犹格文明的王是玩家
		FDeskAsk Ask;
		if (XWModelDesk::BuildKing(World, World.GetRulerOf(Civ), TurnFor, Ask)) { Send(Ask); }
		// 别国剧情的抉择（2026-10-29，用户定 3 甲）：上回合发生、等大模型选的，主角色本人答（本地）
		TArray<const FStoryRecord*> Awaiting;
		XWStoryEngine::GetAwaitingModel(World, Civ, Awaiting);
		TArray<FString> Stories;
		for (const FStoryRecord* R : Awaiting)
		{
			Stories.Add(R->Id);
			if (Stories.Num() < PerAsk) { continue; }
			if (XWModelDesk::BuildStories(World, Stories, TurnFor, Ask)) { Send(Ask); }
			Stories.Reset();
		}
		if (Stories.Num() > 0 && XWModelDesk::BuildStories(World, Stories, TurnFor, Ask)) { Send(Ask); }
		if (!bGoalYear) { continue; }
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		TArray<FPersonHandle> Batch;
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }
			Batch.Add(H);
			if (Batch.Num() < PerAsk) { continue; }
			if (XWModelDesk::BuildGoals(World, Batch, TurnFor, Ask)) { Send(Ask); }
			Batch.Reset();
		}
		if (Batch.Num() > 0 && XWModelDesk::BuildGoals(World, Batch, TurnFor, Ask)) { Send(Ask); }
	}
	// 办敕令挑做法（L8b-3，本地）：等挑做法的差事的承办人，各国的都问（犹格文明的承办人也是自己挑）
	TArray<FPersonHandle> Leaders;
	for (const FErrand& E : World.Errands.List)
	{
		const FPerson* L = World.GetEntities().FindPerson(E.Leader);
		if (!L || L->bProtagonist || !XWErrands::NeedsMethod(World, E.Id)) { continue; }
		Leaders.AddUnique(E.Leader);
		if (Leaders.Num() < PerAsk) { continue; }
		FDeskAsk Ask;
		if (XWModelDesk::BuildMethods(World, Leaders, TurnFor, Ask)) { Send(Ask); }
		Leaders.Reset();
	}
	FDeskAsk Ask;
	if (Leaders.Num() > 0 && XWModelDesk::BuildMethods(World, Leaders, TurnFor, Ask)) { Send(Ask); }
}

void FXWModelDesk::Send(const FDeskAsk& Ask)
{
	++Pending;
	SendPick(MakeShared<FDeskAsk>(Ask), { XWLLM::MakeMessage(TEXT("system"), Ask.System), XWLLM::MakeMessage(TEXT("user"), Ask.User) }, 0, FDeskAnswer());
}

void FXWModelDesk::SendPick(const TSharedRef<FDeskAsk>& Ask, const TArray<TSharedPtr<FJsonValue>>& Messages, int32 Attempt, const FDeskAnswer& Earlier)
{
	TArray<TSharedPtr<FJsonValue>> Tools = { XWLLM::MakeTool(XWModelDesk::GetToolName(), XWModelDesk::GetToolDescription(), XWModelDesk::GetToolParameters(*Ask)) };
	const int32 Gen = Generation;
	XWLLM::SendChatVia(Ask->bLocal ? EXWModelBackend::Local : EXWModelBackend::Online, /*bUrgent*/ !Ask->bLocal || Attempt > 0, Messages, Tools,
		[this, Gen, Ask, Messages, Attempt, Earlier](const FXWLLMReply& Reply)
		{
			if (Gen != Generation) { return; }   // 换过世界
			FDeskAnswer Answer;
			TArray<FString> Errors;
			const FString Args = Reply.bOk ? XWLLM::FindToolArguments(Reply, XWModelDesk::GetToolName(), FString()) : FString();
			const bool bOk = Reply.bOk && XWModelDesk::Parse(*Ask, Args, Answer, Errors);
			Trace(TEXT("pick"), Ask->TurnFor, Ask->System, Ask->User, Reply, Args);
			if (!LogPath.IsEmpty())   // 一次调用一行（不含密钥）
			{
				const FString Line = FString::Printf(TEXT("{\"kind\":\"desk\",\"decision\":\"%s\",\"questions\":%d,\"turnFor\":%d,\"backend\":\"%s\",\"ok\":%s,\"seconds\":%.1f,\"error\":\"%s\",\"thought\":\"%s\",\"picks\":%d,\"queued\":%.1f,\"finish\":\"%s\",\"attempt\":%d,\"fix\":\"%s\",\"raw\":\"%s\"}\n"),
					Ask->Questions.Num() > 0 ? *Ask->Questions[0].Decision.ToString() : TEXT(""), Ask->Questions.Num(),
					Ask->TurnFor, Reply.Backend == EXWModelBackend::Local ? TEXT("local") : TEXT("online"), bOk ? TEXT("true") : TEXT("false"), Reply.Seconds,
					*Reply.Error.ReplaceCharWithEscapedChar(), *Answer.Thought.ReplaceCharWithEscapedChar(), Answer.Picks.Num(),
					Reply.QueuedSeconds, *Reply.FinishReason, Attempt, *FString::Join(Errors, TEXT(" | ")).ReplaceCharWithEscapedChar(),
					Errors.Num() == 0 ? TEXT("") : *(Args.IsEmpty() ? Reply.Content : Args).Left(600).ReplaceCharWithEscapedChar());   // 不合格式时记回来的原文
				FFileHelper::SaveStringToFile(Line, *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
			}
			if (Reply.bOk && Errors.Num() > 0 && Attempt == 0 && Reply.Backend == EXWModelBackend::Online)   // 联网：发回去改一次
			{
				TArray<TSharedPtr<FJsonValue>> Next = Messages;
				const FString Said = Args.IsEmpty() ? Reply.Content : Args;
				Next.Add(XWLLM::MakeMessage(TEXT("assistant"), Said.IsEmpty() ? FString(TEXT("-")) : Said));
				Next.Add(XWLLM::MakeMessage(TEXT("user"), XWModelDesk::GetFixMessage(Errors)));
				SendPick(Ask, Next, 1, bOk ? Answer : FDeskAnswer());
				return;
			}
			--Pending;
			const FDeskAnswer& Final = bOk ? Answer : Earlier;
			for (const TPair<FString, TArray<FString>>& P : Final.Picks) { Book.Add(P.Key, { Ask->TurnFor, P.Value, Final.Thought }); }
			if (Final.Picks.Num() == 0) { UE_LOG(LogTemp, Display, TEXT("[XW.LLM] desk ask failed (%s): rules decide"), Reply.Error.IsEmpty() ? *FString::Join(Errors, TEXT(" | ")) : *Reply.Error); }
		});
}

void FXWModelDesk::WriteMemorials(FXWWorld& World)
{
	if (!XWLLM::IsEnabled() || !XWLLM::GetConfig().bValid) { return; }
	const int32 Turn = World.GetCurrentTurn();
	for (const FMemorial& M : World.Memorials.List)
	{
		if (M.Turn != Turn || M.Status != EMemorialStatus::Pending || !World.IsPlayerControlled(M.Civ)) { continue; }   // 只写玩家这回合要读的
		FDeskWrite Write;
		if (!XWModelDesk::BuildMemorial(World, M.Id, Write)) { continue; }
		TArray<TSharedPtr<FJsonValue>> Messages = { XWLLM::MakeMessage(TEXT("system"), Write.System), XWLLM::MakeMessage(TEXT("user"), Write.User) };
		const TSharedRef<FJsonObject> Schema = XWModelDesk::GetWriteToolParameters();
		TArray<TSharedPtr<FJsonValue>> Tools = { XWLLM::MakeTool(XWModelDesk::GetWriteToolName(), XWModelDesk::GetToolDescription(), Schema) };
		const int32 Gen = Generation;
		const int32 Doc = Write.Document;
		FXWWorld* W = &World;
		XWLLM::SendChatVia(EXWModelBackend::Local, /*bUrgent*/ false, Messages, Tools, [this, Gen, Doc, W, Write, Turn, Schema](const FXWLLMReply& Reply)
		{
			if (Gen != Generation) { return; }   // 换过世界：W 已经不在了
			FString Said, Inner;
			int32 Tier = -1;
			TArray<FString> Errors;
			const FString Args = Reply.bOk ? XWLLM::FindToolArguments(Reply, XWModelDesk::GetWriteToolName(), FString()) : FString();
			Trace(TEXT("memorial"), Turn, Write.System, Write.User, Reply, Args);
			if (!Reply.bOk || !XWModelDesk::ParseWrite(Args, Schema, Said, Inner, Tier, Errors)) { return; }   // 写不出就照模板句
			XWDocs::SetModelText(*W, Doc, false, Said);
			XWDocs::SetModelText(*W, Doc, true, Inner);
		});
	}
}

void FXWModelDesk::ReplyDialogues(FXWWorld& World)
{
	for (const FDialogue& D : World.Dialogues.List)
	{
		if (!D.bOpen || !D.Waiting.IsSet()) { continue; }
		FDeskWrite Write;
		int32 Low = 0, High = 2;
		if (!XWModelDesk::BuildDialogueReply(World, D.Id, Write, Low, High)) { continue; }
		const int32 Gen = Generation, Id = D.Id, RuleTier = D.RuleTier;
		const FPersonHandle Host = D.Host, Guest = D.Waiting;
		FXWWorld* W = &World;
		auto Answer = [this, Gen, Id, Host, Guest, W](int32 Tier, const FString& Text)
		{
			if (Gen != Generation) { return; }
			FXWCommand C;
			C.Verb = ECommandVerb::DialogueReply;
			C.Issuer = Host;
			C.Source = ECommandSource::Model;
			C.Slot = Id;
			C.Target = Guest;
			C.Amount = (float)Tier;
			C.Reason = Text;
			XWCommand::Issue(*W, C);   // 进指令日志：重放照它
		};
		if (!XWLLM::IsEnabled() || !XWLLM::IsBackendAvailable(EXWModelBackend::Local) && !XWLLM::IsBackendAvailable(EXWModelBackend::Online)) { Answer(RuleTier, FString()); continue; }
		TArray<TSharedPtr<FJsonValue>> Messages = { XWLLM::MakeMessage(TEXT("system"), Write.System), XWLLM::MakeMessage(TEXT("user"), Write.User) };
		const TSharedRef<FJsonObject> Schema = XWModelDesk::GetWriteToolParameters(Low, High);
		TArray<TSharedPtr<FJsonValue>> Tools = { XWLLM::MakeTool(XWModelDesk::GetWriteToolName(), XWModelDesk::GetToolDescription(), Schema) };
		XWLLM::SendChatVia(EXWModelBackend::Local, /*bUrgent*/ true, Messages, Tools, [this, Gen, Answer, RuleTier, Write, Schema, Turn = World.GetCurrentTurn()](const FXWLLMReply& Reply)
		{
			FString Said, Inner;
			int32 Tier = -1;
			TArray<FString> Errors;
			const FString Args = Reply.bOk ? XWLLM::FindToolArguments(Reply, XWModelDesk::GetWriteToolName(), FString()) : FString();
			if (Gen == Generation) { Trace(TEXT("dialogue"), Turn, Write.System, Write.User, Reply, Args); }
			if (!Reply.bOk || !XWModelDesk::ParseWrite(Args, Schema, Said, Inner, Tier, Errors)) { Answer(RuleTier, FString()); return; }   // 演不出：照规则那一档、模板句
			Answer(Tier >= 0 ? Tier : RuleTier, Said + TEXT("\n---\n") + Inner);   // 档越界的已被规整层去掉
		});
	}
}

void FXWModelDesk::EmbedDossiers(FXWWorld& World)
{
	if (!XWLLM::IsEnabled() || !XWLLM::IsBackendAvailable(EXWModelBackend::Local) || XWLLM::GetConfig().EmbedModel.IsEmpty()) { return; }
	const int32 Gen = Generation;
	TArray<FName> Keys;
	TArray<FString> QueryTexts;
	XWModelDesk::GetMissingQueries(Keys, QueryTexts);
	if (Keys.Num() > 0)
	{
		XWLLM::Embed(QueryTexts, [Keys](bool bOk, const TArray<TArray<float>>& Vectors)
		{
			for (int32 I = 0; bOk && I < Keys.Num() && I < Vectors.Num(); ++I) { XWModelDesk::SetQueryVector(Keys[I], Vectors[I]); }
		});
	}
	TArray<FPersonHandle> People;
	TArray<int32> Indices;
	TArray<FString> Texts;
	XWDossier::GetUnembedded(World, /*Max*/ 64, People, Indices, Texts);
	if (Texts.Num() == 0) { return; }
	FXWWorld* W = &World;
	XWLLM::Embed(Texts, [this, Gen, W, People, Indices, Texts](bool bOk, const TArray<TArray<float>>& Vectors)
	{
		if (!bOk || Gen != Generation) { return; }   // 换了局：不填
		for (int32 I = 0; I < People.Num() && I < Vectors.Num(); ++I) { XWDossier::SetVector(*W, People[I], Indices[I], Texts[I], Vectors[I]); }
	});
}

void FXWModelDesk::Trace(const TCHAR* Kind, int32 Turn, const FString& System, const FString& User, const FXWLLMReply& Reply, const FString& Answer)
{
	FTrace& T = Traces.AddDefaulted_GetRef();
	T.Kind = Kind;
	T.Turn = Turn;
	T.System = System;
	T.User = User;
	T.Answer = Answer.IsEmpty() ? Reply.Content : Answer;   // 没调用工具：留正文
	T.Error = Reply.Error;
	T.Backend = Reply.Backend == EXWModelBackend::Local ? TEXT("local") : TEXT("online");
	T.Seconds = Reply.Seconds;
	if (Traces.Num() > 20) { Traces.RemoveAt(0); }
	if (!LogPath.IsEmpty() && FCString::Strcmp(Kind, TEXT("pick")) != 0)   // 奏章、对话也记一行（决策点那一行在上面，L8b 手工测）
	{
		const FString Line = FString::Printf(TEXT("{\"kind\":\"%s\",\"turn\":%d,\"backend\":\"%s\",\"ok\":%s,\"seconds\":%.1f,\"error\":\"%s\",\"answer\":\"%s\"}\n"),
			Kind, Turn, *T.Backend, Reply.bOk && !Answer.IsEmpty() ? TEXT("true") : TEXT("false"), Reply.Seconds, *Reply.Error.ReplaceCharWithEscapedChar(), *T.Answer.Left(400).ReplaceCharWithEscapedChar());
		FFileHelper::SaveStringToFile(Line, *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
}

FString FXWModelDesk::DescribeTrace(int32 Back) const
{
	if (!Traces.IsValidIndex(Traces.Num() - 1 - Back)) { return FString(); }
	const FTrace& T = Traces[Traces.Num() - 1 - Back];
	return FString::Printf(TEXT("[%s] turn %d | %s | %.1f s%s\n--- system ---\n%s\n--- user ---\n%s\n--- answer ---\n%s"), *T.Kind, T.Turn, *T.Backend, T.Seconds,
		T.Error.IsEmpty() ? TEXT("") : *(TEXT(" | error: ") + T.Error), *T.System, *T.User, *T.Answer);
}

void FXWModelDesk::Fill(FRuleSkip& Skip, int32 Turn) const
{
	TArray<FString> Keys;
	Book.GetKeys(Keys);
	Keys.Sort();   // 确定的顺序
	for (const FString& K : Keys)
	{
		const FEntry& E = Book[K];
		if (E.TurnFor != Turn) { continue; }
		FString StoryId;
		TArray<int32> Path;
		if (XWModelDesk::ParseStoryPick(K, E.Keys, StoryId, Path)) { Skip.StoryPicks.Add(StoryId, { Path, E.Thought }); }   // 别国剧情的抉择
		else { Skip.Picks.Add(K, E.Keys); }
	}
	// 开着大模型、个人的事有地方问：这一轮新发生的别国剧情等它下回合选（A-3i）；问不了就当场照规则走第一条
	const FXWLLMUserOptions& O = XWLLM::GetUserOptions();
	Skip.bModelStories = XWLLM::IsEnabled() && (XWLLM::IsBackendAvailable(EXWModelBackend::Local) || (O.bLocalToOnline && XWLLM::IsBackendAvailable(EXWModelBackend::Online)));
}

void FXWModelDesk::WhenIdle(double MaxSeconds, TFunction<void()> Then)
{
	if (Pending <= 0) { Then(); return; }
	if (IdleTicker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(IdleTicker); }
	const double Deadline = FPlatformTime::Seconds() + MaxSeconds;
	IdleTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Deadline, Then = MoveTemp(Then)](float)
	{
		if (Pending > 0 && FPlatformTime::Seconds() < Deadline) { return true; }
		IdleTicker.Reset();
		Then();
		return false;
	}), 0.1f);
}

void FXWModelDesk::WaitBlocking(double MaxSeconds)
{
	const double Deadline = FPlatformTime::Seconds() + MaxSeconds;
	while (Pending > 0 && FPlatformTime::Seconds() < Deadline)
	{
		FHttpModule::Get().GetHttpManager().Tick(0.05f);
		FPlatformProcess::Sleep(0.05f);
	}
}
