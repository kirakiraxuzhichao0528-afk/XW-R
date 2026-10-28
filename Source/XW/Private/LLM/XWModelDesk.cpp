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
#include "World/XWWorld.h"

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
}

void FXWModelDesk::Send(const FDeskAsk& Ask)
{
	TArray<TSharedPtr<FJsonValue>> Messages = { XWLLM::MakeMessage(TEXT("system"), Ask.System), XWLLM::MakeMessage(TEXT("user"), Ask.User) };
	TArray<TSharedPtr<FJsonValue>> Tools = { XWLLM::MakeTool(XWModelDesk::GetToolName(), XWModelDesk::GetToolDescription(), XWModelDesk::GetToolParameters()) };
	++Pending;
	const int32 Gen = Generation;
	const TSharedRef<FDeskAsk> Copy = MakeShared<FDeskAsk>(Ask);
	XWLLM::SendChatVia(Ask.bLocal ? EXWModelBackend::Local : EXWModelBackend::Online, /*bUrgent*/ !Ask.bLocal, Messages, Tools,
		[this, Gen, Copy](const FXWLLMReply& Reply)
		{
			if (Gen != Generation) { return; }   // 换过世界
			--Pending;
			FDeskAnswer Answer;
			const FString Args = Reply.bOk ? XWLLM::FindToolArguments(Reply, XWModelDesk::GetToolName(), TEXT("picks")) : FString();
			const bool bOk = !Args.IsEmpty() && XWModelDesk::Parse(*Copy, Args, Answer);
			for (const TPair<FString, TArray<FString>>& P : Answer.Picks) { Book.Add(P.Key, { Copy->TurnFor, P.Value }); }
			if (!LogPath.IsEmpty())   // 一次调用一行（不含密钥）
			{
				const FString Line = FString::Printf(TEXT("{\"kind\":\"desk\",\"turnFor\":%d,\"backend\":\"%s\",\"ok\":%s,\"seconds\":%.1f,\"error\":\"%s\",\"thought\":\"%s\",\"picks\":%d}\n"),
					Copy->TurnFor, Reply.Backend == EXWModelBackend::Local ? TEXT("local") : TEXT("online"), bOk ? TEXT("true") : TEXT("false"), Reply.Seconds,
					*Reply.Error.ReplaceCharWithEscapedChar(), *Answer.Thought.ReplaceCharWithEscapedChar(), Answer.Picks.Num());
				FFileHelper::SaveStringToFile(Line, *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
			}
			if (!bOk) { UE_LOG(LogTemp, Display, TEXT("[XW.LLM] desk ask failed (%s): rules decide"), *Reply.Error); }
		});
}

void FXWModelDesk::Fill(FRuleSkip& Skip, int32 Turn) const
{
	TArray<FString> Keys;
	Book.GetKeys(Keys);
	Keys.Sort();   // 确定的顺序
	for (const FString& K : Keys)
	{
		const FEntry& E = Book[K];
		if (E.TurnFor == Turn) { Skip.Picks.Add(K, E.Keys); }
	}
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
