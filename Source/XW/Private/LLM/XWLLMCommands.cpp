// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWLLMClient.h"

#include "Engine/World.h"
#include "Game/XWDemoGameMode.h"
#include "Game/XWGameUserSettings.h"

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
 * | `XW.LLM.Use`、`XW.LLM.Last [n]`、`XW.LLM.Reask` | 玩家设置（地址）；最近一次请求的提示与回答；作废提前问的重问（L8b-8） |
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
		XW_LLM_LOG(TEXT("Model %s | %s | in flight %d, queued %d"), XWLLM::IsEnabled() ? TEXT("on") : TEXT("off"), XWLLM::IsAvailable() ? TEXT("available") : TEXT("unavailable"),
			XWLLM::NumInFlight(), XWLLM::NumQueued());
	}

	/** 玩家设置（L8b-8；存进设置文件、当场生效）：地址（- = 照 LLM.csv） */
	void Use(const TArray<FString>& Args)
	{
		UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
		if (!Settings) { return; }
		FXWLLMUserOptions O = Settings->GetLLMOptions();
		if (Args.Num() >= 2 && Args[0] == TEXT("endpoint")) { O.Endpoint = Args[1] == TEXT("-") ? FString() : Args[1]; }
		else if (Args.Num() > 0) { XW_LLM_LOG(TEXT("Usage: XW.LLM.Use [endpoint <url | ->]")); return; }
		Settings->SetLLMOptions(O);
		Settings->SaveSettings();
		Settings->ApplyLLM();
		Status(TArray<FString>());
	}

	AXWDemoGameMode* FindMode()
	{
		UWorld* LevelWorld = GWorld;
		return LevelWorld ? LevelWorld->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
	}

	/** 最近第 n 次请求（0 = 最近一次）的提示与回答（L8b-8；只在内存里留最近 20 次） */
	void Last(const TArray<FString>& Args)
	{
		const AXWDemoGameMode* Mode = FindMode();
		if (!Mode) { XW_LLM_LOG(TEXT("Not in a game")); return; }
		const int32 Back = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		const FString Text = Mode->DescribeModelTrace(Back);
		if (Text.IsEmpty()) { XW_LLM_LOG(TEXT("No request #%d (%d kept)"), Back, Mode->NumModelTraces()); return; }
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, /*bCullEmpty*/ false);
		for (const FString& Line : Lines) { XW_LLM_LOG(TEXT("%s"), *Line); }
	}

	/** 作废这回合提前问的，按现在的局面重问（L8b-8） */
	void Reask(const TArray<FString>&)
	{
		AXWDemoGameMode* Mode = FindMode();
		if (!Mode) { XW_LLM_LOG(TEXT("Not in a game")); return; }
		Mode->ReaskModel();
		XW_LLM_LOG(TEXT("Asked again | in flight %d, queued %d"), XWLLM::NumInFlight(), XWLLM::NumQueued());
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

	#undef XW_LLM_LOG

	FAutoConsoleCommand GXWLLMPing(TEXT("XW.LLM.Ping"), TEXT("Tests model connectivity and latency with a small request (with a dummy report tool). Usage: XW.LLM.Ping [sentence]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Ping));
	FAutoConsoleCommand GXWLLMOn(TEXT("XW.LLM.On"), TEXT("Turns the model on / off (default off, not saved). Usage: XW.LLM.On [1/0]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&On));
	FAutoConsoleCommand GXWLLMStatus(TEXT("XW.LLM.Status"), TEXT("Shows model settings, where the key comes from, and in-flight / queued requests (the key is not printed)"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Status));
	FAutoConsoleCommand GXWLLMUse(TEXT("XW.LLM.Use"), TEXT("Player settings for the model (saved): the endpoint. Usage: XW.LLM.Use [endpoint <url | ->]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Use));
	FAutoConsoleCommand GXWLLMLast(TEXT("XW.LLM.Last"), TEXT("Prints the prompt and answer of a recent request (0 = latest; the last 20 are kept). Usage: XW.LLM.Last [n]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Last));
	FAutoConsoleCommand GXWLLMReask(TEXT("XW.LLM.Reask"), TEXT("Drops this turn's early answers and asks again from the current state"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Reask));
}
