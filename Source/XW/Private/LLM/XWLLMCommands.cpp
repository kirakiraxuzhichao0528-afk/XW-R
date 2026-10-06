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
		XW_LLM_LOG(TEXT("没找到密钥：设环境变量 XW_LLM_API_KEY（设完要重开编辑器），或在 %s 写一行 ApiKey=你的密钥（改完不用重开）"), *XWLLM::GetKeyFilePath());
	}

	void Status(const TArray<FString>&)
	{
		const FXWLLMConfig& Config = XWLLM::GetConfig();
		XW_LLM_LOG(TEXT("设置%s：地址 %s｜模型 %s｜超时 %.0f 秒｜最多并发 %d"), Config.bValid ? TEXT("") : TEXT("（LLM.csv 有错）"),
			*Config.Endpoint, *Config.Model, Config.TimeoutSeconds, Config.MaxConcurrent);
		FString Where;
		if (XWLLM::FindApiKey(Where).IsEmpty()) { PrintKeyHelp(); }
		else { XW_LLM_LOG(TEXT("密钥来自：%s"), *Where); }
		XW_LLM_LOG(TEXT("大模型%s｜路上 %d 个，排队 %d 个"), XWLLM::IsEnabled() ? TEXT("开着") : TEXT("关着"), XWLLM::NumInFlight(), XWLLM::NumQueued());
	}

	void On(const TArray<FString>& Args)
	{
		if (Args.Num() > 0) { XWLLM::SetEnabled(Args[0] != TEXT("0")); }
		XW_LLM_LOG(TEXT("大模型%s（下一回合起生效；长跑和场景只走规则）"), XWLLM::IsEnabled() ? TEXT("开着") : TEXT("关着"));
	}

	void Ping(const TArray<FString>& Args)
	{
		const FXWLLMConfig& Config = XWLLM::GetConfig();
		if (!Config.bValid) { XW_LLM_LOG(TEXT("LLM.csv 有错，看上面的 Error")); return; }
		FString Where;
		if (XWLLM::FindApiKey(Where).IsEmpty()) { PrintKeyHelp(); return; }

		const FString Text = Args.Num() > 0 ? FString::Join(Args, TEXT(" ")) : FString(TEXT("请调用 report 工具，text 里用一句话说你是谁。"));
		TArray<TSharedPtr<FJsonValue>> Messages;
		Messages.Add(XWLLM::MakeMessage(TEXT("system"), TEXT("这是一次连通测试。按用户的要求调用工具。")));
		Messages.Add(XWLLM::MakeMessage(TEXT("user"), Text));

		const TSharedRef<FJsonObject> TextProp = MakeShared<FJsonObject>();
		TextProp->SetStringField(TEXT("type"), TEXT("string"));
		TextProp->SetStringField(TEXT("description"), TEXT("要报告的一句话"));
		const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
		Props->SetObjectField(TEXT("text"), TextProp);
		const TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
		Params->SetStringField(TEXT("type"), TEXT("object"));
		Params->SetObjectField(TEXT("properties"), Props);
		Params->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("text")) });
		TArray<TSharedPtr<FJsonValue>> Tools;
		Tools.Add(XWLLM::MakeTool(TEXT("report"), TEXT("报告一句话"), Params));

		XW_LLM_LOG(TEXT("发出：%s｜模型 %s｜密钥来自 %s"), *Config.Endpoint, *Config.Model, *Where);
		XWLLM::SendChat(Messages, Tools, [](const FXWLLMReply& Reply)
		{
			if (!Reply.bOk)
			{
				XW_LLM_LOG(TEXT("失败：%s（耗时 %.2f 秒，排队 %.2f 秒）"), *Reply.Error, Reply.Seconds, Reply.QueuedSeconds);
				return;
			}
			XW_LLM_LOG(TEXT("成功：HTTP %d｜耗时 %.2f 秒（排队 %.2f 秒）｜输入 %d token、输出 %d token｜结束原因 %s"),
				Reply.HttpCode, Reply.Seconds, Reply.QueuedSeconds, Reply.PromptTokens, Reply.CompletionTokens, *Reply.FinishReason);
			if (!Reply.Reasoning.IsEmpty()) { XW_LLM_LOG(TEXT("思考 %d 字"), Reply.Reasoning.Len()); }
			if (!Reply.Content.IsEmpty()) { XW_LLM_LOG(TEXT("文字：%s"), *Reply.Content.Left(500)); }
			for (const FXWLLMToolCall& Call : Reply.ToolCalls) { XW_LLM_LOG(TEXT("工具调用：%s %s"), *Call.Name, *Call.Arguments); }
			if (Reply.ToolCalls.Num() == 0) { XW_LLM_LOG(TEXT("没有调用工具")); }
		});
	}

	void Ask(const TArray<FString>& Args)
	{
		UWorld* LevelWorld = GWorld;
		AXWDemoGameMode* Mode = LevelWorld ? LevelWorld->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		if (!World) { XW_LLM_LOG(TEXT("没开游戏。无头时先 XW.Sim.AskCiv <文明序号>，再 XW.Sim.Run <回合数>：长跑跑完问一次")); return; }
		const int32 Civ = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		const int32 Governors = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 2;
		TWeakObjectPtr<AXWDemoGameMode> WeakMode(Mode);
		XWLLMAsk::Run(*World, Civ, Governors, /*bBlocking*/ false, [WeakMode]() -> const FXWWorld* { return WeakMode.IsValid() ? WeakMode->GetSimWorld() : nullptr; });
	}

	void MindCmd(const TArray<FString>& Args)
	{
		UWorld* LevelWorld = GWorld;
		AXWDemoGameMode* Mode = LevelWorld ? LevelWorld->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		if (!Mode) { XW_LLM_LOG(TEXT("没开游戏")); return; }
		const FString CivFilter = Args.Num() > 0 && !Args[0].IsNumeric() ? Args[0] : FString();
		const int32 Count = Args.Num() > 0 && Args.Last().IsNumeric() ? FCString::Atoi(*Args.Last()) : 20;
		const TArray<FXWModelTurn::FMindEntry>& Mind = Mode->GetModelTurn().GetMind();
		TArray<const FXWModelTurn::FMindEntry*> Picked;
		for (int32 I = Mind.Num() - 1; I >= 0 && Picked.Num() < Count; --I)
		{
			if (CivFilter.IsEmpty() || Mind[I].Civ == CivFilter) { Picked.Insert(&Mind[I], 0); }
		}
		if (Picked.Num() == 0) { XW_LLM_LOG(TEXT("还没有心理活动（大模型开着、问过才有：XW.LLM.On 1 再走回合）")); return; }
		const FXWModelTurn::FMindEntry* Prev = nullptr;
		for (const FXWModelTurn::FMindEntry* M : Picked)
		{
			// 心理活动按人写一段（g5c 补）：同一回合同一个人只打一次
			if (!Prev || Prev->Turn != M->Turn || Prev->Civ != M->Civ || Prev->Who != M->Who)
			{
				XW_LLM_LOG(TEXT("第 %d 回合 ·「%s」· %s"), M->Turn, *M->Civ, *M->Who);
				XW_LLM_LOG(TEXT("  心理活动：%s"), *M->Monologue);
			}
			Prev = M;
			XW_LLM_LOG(TEXT("  「%s」选 %s：%s"), *M->Decision, M->Choices.Num() > 0 ? *FString::Join(M->Choices, TEXT("、")) : TEXT("（不做）"), *M->Reason);
			for (const FString& C : M->Commands) { XW_LLM_LOG(TEXT("    令：%s"), *C); }
		}
	}

	#undef XW_LLM_LOG

	FAutoConsoleCommand GXWLLMPing(TEXT("XW.LLM.Ping"), TEXT("测大模型连通和延迟：发一个小请求（带假工具 report）。用法：XW.LLM.Ping [一句话]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Ping));
	FAutoConsoleCommand GXWLLMMind(TEXT("XW.LLM.Mind"), TEXT("看最近的心理活动与理由。用法：XW.LLM.Mind [文明名] [条数=20]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&MindCmd));
	FAutoConsoleCommand GXWLLMAsk(TEXT("XW.LLM.Ask"), TEXT("大模型干跑：给一个文明组请求、真问一次、打印答案，不下令。用法：XW.LLM.Ask <文明序号> [城主数=2]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Ask));
	FAutoConsoleCommand GXWLLMOn(TEXT("XW.LLM.On"), TEXT("开 / 关大模型（默认关，不进存档）。用法：XW.LLM.On [1/0]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&On));
	FAutoConsoleCommand GXWLLMStatus(TEXT("XW.LLM.Status"), TEXT("看大模型设置、密钥从哪来、路上和排队的请求数（不打印密钥）"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Status));
}
