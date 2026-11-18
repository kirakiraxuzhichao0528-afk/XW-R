// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWModelDesk.h"

#include "Entity/EntityRegistry.h"
#include "HAL/FileManager.h"
#include "LLM/XWLLMClient.h"
#include "Misc/FileHelper.h"
#include "World/ModelDesk.h"
#include "World/Dialogue.h"
#include "World/Commands.h"
#include "World/Documents.h"
#include "World/Memorials.h"
#include "World/XWWorld.h"

// 第 116 问甲：大模型不再挑决策——提前问（AskAhead、Send、SendPick）、答案簿（Book）、放进规则那一份（Fill）、等回答（WhenIdle、WaitBlocking）删了

void FXWModelDesk::Cancel()
{
	++Generation;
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
		XWLLM::SendChat(Messages, Tools, [this, Gen, Doc, W, Write, Turn, Schema](const FXWLLMReply& Reply)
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
		if (!XWLLM::IsEnabled() || !XWLLM::IsAvailable()) { Answer(RuleTier, FString()); continue; }
		TArray<TSharedPtr<FJsonValue>> Messages = { XWLLM::MakeMessage(TEXT("system"), Write.System), XWLLM::MakeMessage(TEXT("user"), Write.User) };
		const TSharedRef<FJsonObject> Schema = XWModelDesk::GetWriteToolParameters(Low, High);
		TArray<TSharedPtr<FJsonValue>> Tools = { XWLLM::MakeTool(XWModelDesk::GetWriteToolName(), XWModelDesk::GetToolDescription(), Schema) };
		XWLLM::SendChat(Messages, Tools, [this, Gen, Answer, RuleTier, Write, Schema, Turn = World.GetCurrentTurn()](const FXWLLMReply& Reply)
		{
			FString Said, Inner;
			int32 Tier = -1;
			TArray<FString> Errors;
			const FString Args = Reply.bOk ? XWLLM::FindToolArguments(Reply, XWModelDesk::GetWriteToolName(), FString()) : FString();
			if (Gen == Generation) { Trace(TEXT("dialogue"), Turn, Write.System, Write.User, Reply, Args); }
			if (!Reply.bOk || !XWModelDesk::ParseWrite(Args, Schema, Said, Inner, Tier, Errors)) { Answer(RuleTier, FString()); return; }   // 演不出：照规则那一档、模板句
			Answer(Tier >= 0 ? Tier : RuleTier, Said + TEXT("\n---\n") + Inner);   // 档越界的已被规整层去掉
		}, /*bUrgent*/ true);   // 玩家在等
	}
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
	T.Seconds = Reply.Seconds;
	if (Traces.Num() > 20) { Traces.RemoveAt(0); }
	if (!LogPath.IsEmpty())   // 奏章、对话一次一行
	{
		const FString Line = FString::Printf(TEXT("{\"kind\":\"%s\",\"turn\":%d,\"ok\":%s,\"seconds\":%.1f,\"error\":\"%s\",\"answer\":\"%s\"}\n"),
			Kind, Turn, Reply.bOk && !Answer.IsEmpty() ? TEXT("true") : TEXT("false"), Reply.Seconds, *Reply.Error.ReplaceCharWithEscapedChar(), *T.Answer.Left(400).ReplaceCharWithEscapedChar());
		FFileHelper::SaveStringToFile(Line, *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
}

FString FXWModelDesk::DescribeTrace(int32 Back) const
{
	if (!Traces.IsValidIndex(Traces.Num() - 1 - Back)) { return FString(); }
	const FTrace& T = Traces[Traces.Num() - 1 - Back];
	return FString::Printf(TEXT("[%s] turn %d | %.1f s%s\n--- system ---\n%s\n--- user ---\n%s\n--- answer ---\n%s"), *T.Kind, T.Turn, T.Seconds,
		T.Error.IsEmpty() ? TEXT("") : *(TEXT(" | error: ") + T.Error), *T.System, *T.User, *T.Answer);
}
