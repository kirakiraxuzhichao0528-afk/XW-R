// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWLLMClient.h"

#include "Engine/World.h"
#include "Game/XWDemoGameMode.h"
#include "LLM/XWLLMAsk.h"

#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"

/**
 * 大模型的开发命令（AI 第 g1 步）。不需要正在跑的一局。
 *
 * | 命令 | 用途 |
 * | --- | --- |
 * | `XW.LLM.Ping [一句话]` | 发一个小请求（带一个假工具 report），打印回复、工具调用、耗时、token 用量；测连通和延迟 |
 * | `XW.LLM.Status` | 打印设置（不含密钥）、密钥从哪来、路上和排队的请求数 |
 * | `XW.LLM.On [1/0]` | 开 / 关大模型（g2 起；默认关，不进存档）；不带参数只打印现在开没开 |
 * | `XW.LLM.Mind [文明名] [条数=20]` | 最近的心理活动（g5c）：哪回合、谁、哪个决策点、选了什么、理由、心理活动、下了哪些令 |
 * | `XW.LLM.Ask <文明序号> [城主数=2]` | 干跑（g5b）：用当前局面给这个文明组请求、真问一次、打印读回来的答案，不下令；提示词和回复写进 `Saved/XW/LLMLogs/` |
 */
namespace
{
	#define XW_LLM_LOG(Format, ...) UE_LOG(LogTemp, Display, TEXT("[XW.LLM] ") Format, ##__VA_ARGS__)

	void PrintKeyHelp()
	{
		XW_LLM_LOG(TEXT("No API key: set the environment variable XW_LLM_API_KEY (restart the editor afterwards), or write a line ApiKey=<your key> in %s (no restart needed)"), *XWLLM::GetKeyFilePath());
	}

	void Status(const TArray<FString>&)
	{
		const FXWLLMConfig& Config = XWLLM::GetConfig();
		XW_LLM_LOG(TEXT("Settings%s: endpoint %s | model %s | timeout %.0f s | max concurrent %d"), Config.bValid ? TEXT("") : TEXT(" (LLM.csv has errors)"),
			*Config.Endpoint, *Config.Model, Config.TimeoutSeconds, Config.MaxConcurrent);
		FString Where;
		if (XWLLM::FindApiKey(Where).IsEmpty()) { PrintKeyHelp(); }
		else { XW_LLM_LOG(TEXT("API key from: %s"), *Where); }
		XW_LLM_LOG(TEXT("Model %s | in flight %d, queued %d"), XWLLM::IsEnabled() ? TEXT("on") : TEXT("off"), XWLLM::NumInFlight(), XWLLM::NumQueued());
	}

	void On(const TArray<FString>& Args)
	{
		if (Args.Num() > 0) { XWLLM::SetEnabled(Args[0] != TEXT("0")); }
		XW_LLM_LOG(TEXT("Model %s (from next turn; long runs and scenarios use rules only)"), XWLLM::IsEnabled() ? TEXT("on") : TEXT("off"));
	}

	void Ping(const TArray<FString>& Args)
	{
		const FXWLLMConfig& Config = XWLLM::GetConfig();
		if (!Config.bValid) { XW_LLM_LOG(TEXT("LLM.csv has errors; see the Error lines above")); return; }
		FString Where;
		if (XWLLM::FindApiKey(Where).IsEmpty()) { PrintKeyHelp(); return; }

		const FString Text = Args.Num() > 0 ? FString::Join(Args, TEXT(" ")) : FString(TEXT("Call the report tool and say who you are in one sentence in text."));
		TArray<TSharedPtr<FJsonValue>> Messages;
		Messages.Add(XWLLM::MakeMessage(TEXT("system"), TEXT("This is a connectivity test. Call the tool as the user asks.")));
		Messages.Add(XWLLM::MakeMessage(TEXT("user"), Text));

		const TSharedRef<FJsonObject> TextProp = MakeShared<FJsonObject>();
		TextProp->SetStringField(TEXT("type"), TEXT("string"));
		TextProp->SetStringField(TEXT("description"), TEXT("the sentence to report"));
		const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
		Props->SetObjectField(TEXT("text"), TextProp);
		const TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
		Params->SetStringField(TEXT("type"), TEXT("object"));
		Params->SetObjectField(TEXT("properties"), Props);
		Params->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("text")) });
		TArray<TSharedPtr<FJsonValue>> Tools;
		Tools.Add(XWLLM::MakeTool(TEXT("report"), TEXT("report one sentence"), Params));

		XW_LLM_LOG(TEXT("Sent: %s | model %s | key from %s"), *Config.Endpoint, *Config.Model, *Where);
		XWLLM::SendChat(Messages, Tools, [](const FXWLLMReply& Reply)
		{
			if (!Reply.bOk)
			{
				XW_LLM_LOG(TEXT("Failed: %s (%.2f s, queued %.2f s)"), *Reply.Error, Reply.Seconds, Reply.QueuedSeconds);
				return;
			}
			XW_LLM_LOG(TEXT("OK: HTTP %d | %.2f s (queued %.2f s) | input %d tokens, output %d tokens | finish reason %s"),
				Reply.HttpCode, Reply.Seconds, Reply.QueuedSeconds, Reply.PromptTokens, Reply.CompletionTokens, *Reply.FinishReason);
			if (!Reply.Reasoning.IsEmpty()) { XW_LLM_LOG(TEXT("reasoning %d chars"), Reply.Reasoning.Len()); }
			if (!Reply.Content.IsEmpty()) { XW_LLM_LOG(TEXT("text: %s"), *Reply.Content.Left(500)); }
			for (const FXWLLMToolCall& Call : Reply.ToolCalls) { XW_LLM_LOG(TEXT("tool call: %s %s"), *Call.Name, *Call.Arguments); }
			if (Reply.ToolCalls.Num() == 0) { XW_LLM_LOG(TEXT("no tool call")); }
		});
	}

	void Ask(const TArray<FString>& Args)
	{
		UWorld* LevelWorld = GWorld;
		AXWDemoGameMode* Mode = LevelWorld ? LevelWorld->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		if (!World) { XW_LLM_LOG(TEXT("No game running. Headless: XW.Sim.AskCiv <civ index>, then XW.Sim.Run <turns>; asks once after the run")); return; }
		const int32 Civ = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		const int32 Governors = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 2;
		TWeakObjectPtr<AXWDemoGameMode> WeakMode(Mode);
		XWLLMAsk::Run(*World, Civ, Governors, /*bBlocking*/ false, [WeakMode]() -> const FXWWorld* { return WeakMode.IsValid() ? WeakMode->GetSimWorld() : nullptr; });
	}

	void MindCmd(const TArray<FString>& Args)
	{
		UWorld* LevelWorld = GWorld;
		AXWDemoGameMode* Mode = LevelWorld ? LevelWorld->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		if (!Mode) { XW_LLM_LOG(TEXT("No game running")); return; }
		const FString CivFilter = Args.Num() > 0 && !Args[0].IsNumeric() ? Args[0] : FString();
		const int32 Count = Args.Num() > 0 && Args.Last().IsNumeric() ? FCString::Atoi(*Args.Last()) : 20;
		const TArray<FXWModelTurn::FMindEntry>& Mind = Mode->GetModelTurn().GetMind();
		TArray<const FXWModelTurn::FMindEntry*> Picked;
		for (int32 I = Mind.Num() - 1; I >= 0 && Picked.Num() < Count; --I)
		{
			if (CivFilter.IsEmpty() || Mind[I].Civ == CivFilter) { Picked.Insert(&Mind[I], 0); }
		}
		if (Picked.Num() == 0) { XW_LLM_LOG(TEXT("No thoughts yet (only after the model is on and was asked: XW.LLM.On 1, then advance turns)")); return; }
		const FXWModelTurn::FMindEntry* Prev = nullptr;
		for (const FXWModelTurn::FMindEntry* M : Picked)
		{
			// 心理活动按人写一段（g5c 补）：同一回合同一个人只打一次
			if (!Prev || Prev->Turn != M->Turn || Prev->Civ != M->Civ || Prev->Who != M->Who)
			{
				XW_LLM_LOG(TEXT("turn %d, %s, %s"), M->Turn, *M->Civ, *M->Who);
				XW_LLM_LOG(TEXT("  thought: %s"), *M->Monologue);
			}
			Prev = M;
			XW_LLM_LOG(TEXT("  %s chose %s: %s"), *M->Decision, M->Choices.Num() > 0 ? *FString::Join(M->Choices, TEXT(", ")) : TEXT("(nothing)"), *M->Reason);
			for (const FString& C : M->Commands) { XW_LLM_LOG(TEXT("    order: %s"), *C); }
		}
	}

	#undef XW_LLM_LOG

	FAutoConsoleCommand GXWLLMPing(TEXT("XW.LLM.Ping"), TEXT("Tests model connectivity and latency with a small request (with a dummy report tool). Usage: XW.LLM.Ping [sentence]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Ping));
	FAutoConsoleCommand GXWLLMMind(TEXT("XW.LLM.Mind"), TEXT("Shows recent thoughts and reasons. Usage: XW.LLM.Mind [civ name] [count=20]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&MindCmd));
	FAutoConsoleCommand GXWLLMAsk(TEXT("XW.LLM.Ask"), TEXT("Model dry run: builds a request for one civilization, asks once and prints the answer without orders. Usage: XW.LLM.Ask <civ index> [governors=2]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Ask));
	FAutoConsoleCommand GXWLLMOn(TEXT("XW.LLM.On"), TEXT("Turns the model on / off (default off, not saved). Usage: XW.LLM.On [1/0]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&On));
	FAutoConsoleCommand GXWLLMStatus(TEXT("XW.LLM.Status"), TEXT("Shows model settings, where the key comes from, and in-flight / queued requests (the key is not printed)"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Status));
}
