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
	AskedProposals.Reset();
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

void FXWModelDesk::ProposeDialogues(FXWWorld& World)
{
	if (!XWLLM::IsEnabled() || !XWLLM::IsAvailable()) { return; }   // 没开、连不上：留规则那一句
	for (const FDialogue& D : World.Dialogues.List)
	{
		if (!D.bOpen) { continue; }
		for (int32 Index = 0; Index < D.Lines.Num(); ++Index)
		{
			if (D.Lines[Index].Act != TEXT("Propose")) { continue; }
			const uint64 Key = ((uint64)(uint32)D.Id << 32) | (uint32)Index;
			if (AskedProposals.Contains(Key)) { continue; }   // 这一代问过了（回答还在路上或没写出来）
			FDeskWrite Write;
			TArray<FName> Candidates;
			if (!XWModelDesk::BuildProposal(World, D.Id, Index, Write, Candidates)) { continue; }   // 改写过、不在场、被禁言、没有候选
			AskedProposals.Add(Key);
			TArray<TSharedPtr<FJsonValue>> Messages = { XWLLM::MakeMessage(TEXT("system"), Write.System), XWLLM::MakeMessage(TEXT("user"), Write.User) };
			const TSharedRef<FJsonObject> Schema = XWModelDesk::GetProposeToolParameters(Candidates.Num());
			TArray<TSharedPtr<FJsonValue>> Tools = { XWLLM::MakeTool(XWModelDesk::GetProposeToolName(), XWModelDesk::GetProposeToolDescription(), Schema) };
			const int32 Gen = Generation, Id = D.Id;
			const FPersonHandle Host = D.Host;
			FXWWorld* W = &World;
			XWLLM::SendChat(Messages, Tools, [this, Gen, Id, Index, Host, W, Write, Schema, Candidates, Turn = World.GetCurrentTurn()](const FXWLLMReply& Reply)
			{
				if (Gen != Generation) { return; }   // 换过世界：W 已经不在了
				int32 Pick = INDEX_NONE;
				FString Said, Inner;
				TArray<FString> Errors;
				const FString Args = Reply.bOk ? XWLLM::FindToolArguments(Reply, XWModelDesk::GetProposeToolName(), FString()) : FString();
				Trace(TEXT("propose"), Turn, Write.System, Write.User, Reply, Args);
				if (!Reply.bOk || !XWModelDesk::ParseProposal(Args, Schema, Pick, Said, Inner, Errors) || !Candidates.IsValidIndex(Pick - 1)) { return; }   // 写不出：留规则那一句
				FXWCommand C;
				C.Verb = ECommandVerb::Talk;
				C.Id = TEXT("Repropose");
				C.Issuer = Host;
				C.Source = ECommandSource::Model;
				C.Slot = Id;
				C.Quote = Index;
				C.Ids.Add(Candidates[Pick - 1]);
				C.Reason = Said + TEXT("\n---\n") + Inner;
				if (!XWCommand::Check(*W, C).bOk) { return; }   // 回来时已经定下来、下一场、他被逐出或禁言了：不记一条失败的令
				XWCommand::Issue(*W, C);   // 进指令日志：重放照它
			}, /*bUrgent*/ true);   // 玩家在等
		}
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
