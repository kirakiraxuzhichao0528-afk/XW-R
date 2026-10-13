// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWLLMAsk.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpManager.h"
#include "HttpModule.h"
#include "LLM/XWLLMClient.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Story/StoryEngine.h"
#include "World/BehaviorTree.h"
#include "World/Commands.h"
#include "World/ModelPrompt.h"
#include "World/Observation.h"
#include "World/XWWorld.h"

namespace XWLLMAsk
{

namespace
{
	#define XW_ASK_LOG(Format, ...) UE_LOG(LogTemp, Display, TEXT("[XW.LLM.Ask] ") Format, ##__VA_ARGS__)

	FString LogPath(const FString& CivName, int32 Turn)
	{
		const FString File = FString::Printf(TEXT("ask_%s_t%d_%s.md"), *CivName, Turn, *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("LLMLogs"), File);
	}
}

void Run(const FXWWorld& World, int32 CivIndex, int32 GovernorCount, bool bBlocking, TFunction<const FXWWorld*()> CurrentWorld)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!Civs.IsValidIndex(CivIndex))
	{
		XW_ASK_LOG(TEXT("没有第 %d 个文明。现有："), CivIndex);
		for (int32 I = 0; I < Civs.Num(); ++I)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civs[I]);
			XW_ASK_LOG(TEXT("  %d：%s"), I, C ? *C->Name : TEXT("?"));
		}
		return;
	}
	const FCivilizationHandle Civ = Civs[CivIndex];
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	const FString CivName = CivData ? CivData->Name : TEXT("?");
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	if (Cities.Num() > GovernorCount) { Cities.SetNum(FMath::Max(0, GovernorCount)); }

	// 干跑：不看「有没有选择」，把决策表里所有要问的（不是「不问」的）都列出来
	TSet<FString> King;
	TSet<FString> GovernorSet;
	TArray<XWAITree::FDecisionInfo> Decisions;
	XWAITree::GetDecisions(EAITreeKind::King, Decisions);
	for (const XWAITree::FDecisionInfo& D : Decisions) { if (D.When != TEXT("Never")) { King.Add(D.Name); } }
	Decisions.Reset();
	XWAITree::GetDecisions(EAITreeKind::Governor, Decisions);
	for (const XWAITree::FDecisionInfo& D : Decisions) { if (D.When != TEXT("Never")) { GovernorSet.Add(D.Name); } }
	TArray<FModelGovernorAsk> Governors;
	for (FCityHandle C : Cities) { Governors.Add({ C, GovernorSet }); }
	TArray<FModelBattleAsk> Battles;   // 战场（g6a）：本国有人在里面的全列，不看上次问没问过
	XWModelPrompt::FindBattles(World, Civ, Battles);
	if (Battles.Num() > XWLLM::GetConfig().BattlesPerRequest) { Battles.SetNum(XWLLM::GetConfig().BattlesPerRequest); }
	TArray<FPersonHandle> Elites;   // 精英（g6b）：这几座城里闲着的精英，不看上次问没问过
	for (FCityHandle C : Cities)
	{
		TArray<FPersonHandle> CityElites;
		XWRules::GetElites(World, C, CityElites);
		for (FPersonHandle E : CityElites) { if (Elites.Num() < XWLLM::GetConfig().ElitesPerRequest && XWRules::IsEliteIdle(World, E)) { Elites.Add(E); } }
	}
	TArray<FString> Stories;   // 剧情（A-3i）：这个文明在等大模型选的
	{
		TArray<const FStoryRecord*> Awaiting;
		XWStoryEngine::GetAwaitingModel(World, Civ, Awaiting);
		for (const FStoryRecord* R : Awaiting) { if (Stories.Num() < XWLLM::GetConfig().StoriesPerRequest) { Stories.Add(R->Id); } }
	}
	const TSharedRef<FModelRequest> Request = MakeShared<FModelRequest>(XWModelPrompt::Build(World, Civ, King, Governors, Battles, Elites, MAX_int32, MAX_int32, Stories));
	if (Request->Questions.Num() == 0) { XW_ASK_LOG(TEXT("「%s」这回合没有可问的决策点"), *CivName); return; }
	XW_ASK_LOG(TEXT("问「%s」第 %d 回合：王 + %d 个城主，%d 个决策点、%d 个候选；系统提示 %d 字，用户消息 %d 字"),
		*CivName, Request->Turn, Cities.Num(), Request->Questions.Num(), Request->Candidates.Num(), Request->System.Len(), Request->User.Len());

	TArray<TSharedPtr<FJsonValue>> Messages;
	Messages.Add(XWLLM::MakeMessage(TEXT("system"), Request->System));
	Messages.Add(XWLLM::MakeMessage(TEXT("user"), Request->User));
	TArray<TSharedPtr<FJsonValue>> Tools;
	Tools.Add(XWLLM::MakeTool(XWModelPrompt::GetToolName(), XWModelPrompt::GetToolDescription(), XWModelPrompt::GetToolParameters()));

	const TSharedRef<bool> bDone = MakeShared<bool>(false);
	const FXWWorld* StartWorld = &World;
	const FString Path = LogPath(CivName, Request->Turn);
	XWLLM::SendChat(Messages, Tools, [Request, CurrentWorld, StartWorld, bDone, Path, CivName](const FXWLLMReply& Reply)
	{
		ON_SCOPE_EXIT { *bDone = true; };
		const FXWWorld* W = CurrentWorld ? CurrentWorld() : nullptr;
		if (W != StartWorld) { W = nullptr; }   // 世界换了：只打印，不做指令检查

		FString Md = FString::Printf(TEXT("# 大模型干跑：%s 第 %d 回合\n\n"), *CivName, Request->Turn);
		Md += FString::Printf(TEXT("- 结果：%s\n- 耗时 %.2f 秒（排队 %.2f 秒）；输入 %d token、输出 %d token；结束原因 %s\n- 决策点 %d 个、候选 %d 个\n\n"),
			Reply.bOk ? TEXT("成功") : *(TEXT("失败：") + Reply.Error), Reply.Seconds, Reply.QueuedSeconds, Reply.PromptTokens, Reply.CompletionTokens,
			*Reply.FinishReason, Request->Questions.Num(), Request->Candidates.Num());

		const FString Args = XWLLM::FindToolArguments(Reply, XWModelPrompt::GetToolName(), TEXT("answers"));

		FString Answers;
		if (!Reply.bOk) { XW_ASK_LOG(TEXT("失败：%s（%.2f 秒）"), *Reply.Error, Reply.Seconds); }
		else if (Args.IsEmpty()) { XW_ASK_LOG(TEXT("没有调用 %s 工具；文字回复：%s"), XWModelPrompt::GetToolName(), *Reply.Content.Left(300)); }
		else if (!W) { XW_ASK_LOG(TEXT("回复回来时世界已经换了，只记原文")); }
		else
		{
			FRuleSkip Out;
			TArray<FModelParsedAnswer> Parsed;
			TArray<FString> Issues;
			XWModelPrompt::Parse(*W, *Request, Args, Out, Parsed, Issues);
			XW_ASK_LOG(TEXT("成功：%.2f 秒，输入 %d / 输出 %d token；读回 %d 条回答，%d 处对不上"), Reply.Seconds, Reply.PromptTokens, Reply.CompletionTokens, Parsed.Num(), Issues.Num());
			for (const FModelParsedAnswer& A : Parsed)
			{
				XW_ASK_LOG(TEXT("%s ·「%s」选 %s"), *A.Who, *A.Decision, A.Choices.Num() > 0 ? *FString::Join(A.Choices, TEXT("、")) : TEXT("（不做）"));
				XW_ASK_LOG(TEXT("    理由：%s"), *A.Reason);
				XW_ASK_LOG(TEXT("    心理活动：%s"), *A.Monologue);
				Answers += FString::Printf(TEXT("### %s ·「%s」\n\n- 选：%s\n- 理由：%s\n- 心理活动：%s\n"), *A.Who, *A.Decision,
					A.Choices.Num() > 0 ? *FString::Join(A.Choices, TEXT("、")) : TEXT("（不做）"), *A.Reason, *A.Monologue);
				for (const FXWCommand& C : A.Commands)
				{
					const FCommandResult Check = XWCommand::Check(*W, C);
					const FString Line = FString::Printf(TEXT("%s ——检查：%s"), *XWObserve::DescribeCommand(*W, C), Check.bOk ? TEXT("能下") : *FString::Printf(TEXT("下不了 %s（%s）"), *Check.Code, *Check.Text));
					XW_ASK_LOG(TEXT("    令：%s"), *Line);
					Answers += TEXT("- 令：") + Line + TEXT("\n");
				}
				Answers += TEXT("\n");
			}
			for (const FString& I : Issues) { XW_ASK_LOG(TEXT("对不上：%s"), *I); Answers += TEXT("- 对不上：") + I + TEXT("\n"); }
		}

		Md += TEXT("## 读回来的答案（不下令）\n\n") + (Answers.IsEmpty() ? FString(TEXT("（没有）\n")) : Answers);
		Md += TEXT("\n## 工具参数原文\n\n```json\n") + Args + TEXT("\n```\n");
		if (!Reply.Content.IsEmpty()) { Md += TEXT("\n## 文字回复\n\n") + Reply.Content + TEXT("\n"); }
		if (!Reply.Reasoning.IsEmpty()) { Md += TEXT("\n## 思考\n\n") + Reply.Reasoning + TEXT("\n"); }
		Md += TEXT("\n## 系统提示\n\n") + Request->System + TEXT("\n\n## 用户消息\n\n") + Request->User + TEXT("\n");
		FFileHelper::SaveStringToFile(Md, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		XW_ASK_LOG(TEXT("完：提示词和回复写在 %s"), *FPaths::ConvertRelativePathToFull(Path));
	});

	if (!bBlocking) { return; }
	// 无头长跑：当场等回复（自己推 HTTP 管理器，回调在这个线程上跑）
	const double Deadline = FPlatformTime::Seconds() + XWLLM::GetConfig().TimeoutSeconds + 15.0;
	while (!*bDone && FPlatformTime::Seconds() < Deadline)
	{
		FHttpModule::Get().GetHttpManager().Tick(0.05f);
		FPlatformProcess::Sleep(0.05f);
	}
	if (!*bDone) { XW_ASK_LOG(TEXT("等回复超时")); }
}

} // namespace XWLLMAsk
