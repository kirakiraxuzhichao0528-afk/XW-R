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
		XW_ASK_LOG(TEXT("No civilization #%d. Existing:"), CivIndex);
		for (int32 I = 0; I < Civs.Num(); ++I)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civs[I]);
			XW_ASK_LOG(TEXT("  %d: %s"), I, C ? *C->Name : TEXT("?"));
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
	if (Request->Questions.Num() == 0) { XW_ASK_LOG(TEXT("%s has no decision points to ask this turn"), *CivName); return; }
	XW_ASK_LOG(TEXT("Asking %s, turn %d: king + %d governors, %d decision points, %d candidates; system prompt %d chars, user message %d chars"),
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

		FString Md = FString::Printf(TEXT("# Model dry run: %s, turn %d\n\n"), *CivName, Request->Turn);
		Md += FString::Printf(TEXT("- Result: %s\n- Took %.2f s (queued %.2f s); %d input tokens, %d output tokens; finish reason %s\n- %d decision points, %d candidates\n\n"),
			Reply.bOk ? TEXT("ok") : *(TEXT("failed: ") + Reply.Error), Reply.Seconds, Reply.QueuedSeconds, Reply.PromptTokens, Reply.CompletionTokens,
			*Reply.FinishReason, Request->Questions.Num(), Request->Candidates.Num());

		const FString Args = XWLLM::FindToolArguments(Reply, XWModelPrompt::GetToolName(), TEXT("answers"));

		FString Answers;
		if (!Reply.bOk) { XW_ASK_LOG(TEXT("Failed: %s (%.2f s)"), *Reply.Error, Reply.Seconds); }
		else if (Args.IsEmpty()) { XW_ASK_LOG(TEXT("The %s tool was not called; text reply: %s"), XWModelPrompt::GetToolName(), *Reply.Content.Left(300)); }
		else if (!W) { XW_ASK_LOG(TEXT("The world changed before the reply arrived; recording the raw text only")); }
		else
		{
			FRuleSkip Out;
			TArray<FModelParsedAnswer> Parsed;
			TArray<FString> Issues;
			XWModelPrompt::Parse(*W, *Request, Args, Out, Parsed, Issues);
			XW_ASK_LOG(TEXT("Ok: %.2f s, %d input / %d output tokens; %d answers read back, %d issues"), Reply.Seconds, Reply.PromptTokens, Reply.CompletionTokens, Parsed.Num(), Issues.Num());
			for (const FModelParsedAnswer& A : Parsed)
			{
				XW_ASK_LOG(TEXT("%s / %s chose %s"), *A.Who, *A.Decision, A.Choices.Num() > 0 ? *FString::Join(A.Choices, TEXT(", ")) : TEXT("(nothing)"));
				XW_ASK_LOG(TEXT("    reason: %s"), *A.Reason);
				XW_ASK_LOG(TEXT("    monologue: %s"), *A.Monologue);
				Answers += FString::Printf(TEXT("### %s / %s\n\n- Chose: %s\n- Reason: %s\n- Monologue: %s\n"), *A.Who, *A.Decision,
					A.Choices.Num() > 0 ? *FString::Join(A.Choices, TEXT(", ")) : TEXT("(nothing)"), *A.Reason, *A.Monologue);
				for (const FXWCommand& C : A.Commands)
				{
					const FCommandResult Check = XWCommand::Check(*W, C);
					const FString Line = FString::Printf(TEXT("%s | check: %s"), *XWObserve::DescribeCommand(*W, C), Check.bOk ? TEXT("ok") : *FString::Printf(TEXT("cannot issue %s (%s)"), *Check.Code, *Check.Text));
					XW_ASK_LOG(TEXT("    order: %s"), *Line);
					Answers += TEXT("- Order: ") + Line + TEXT("\n");
				}
				Answers += TEXT("\n");
			}
			for (const FString& I : Issues) { XW_ASK_LOG(TEXT("Issue: %s"), *I); Answers += TEXT("- Issue: ") + I + TEXT("\n"); }
		}

		Md += TEXT("## Answers read back (not issued)\n\n") + (Answers.IsEmpty() ? FString(TEXT("(none)\n")) : Answers);
		Md += TEXT("\n## Raw tool arguments\n\n```json\n") + Args + TEXT("\n```\n");
		if (!Reply.Content.IsEmpty()) { Md += TEXT("\n## Text reply\n\n") + Reply.Content + TEXT("\n"); }
		if (!Reply.Reasoning.IsEmpty()) { Md += TEXT("\n## Reasoning\n\n") + Reply.Reasoning + TEXT("\n"); }
		Md += TEXT("\n## System prompt\n\n") + Request->System + TEXT("\n\n## User message\n\n") + Request->User + TEXT("\n");
		FFileHelper::SaveStringToFile(Md, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		XW_ASK_LOG(TEXT("Done: prompt and reply written to %s"), *FPaths::ConvertRelativePathToFull(Path));
	});

	if (!bBlocking) { return; }
	// 无头长跑：当场等回复（自己推 HTTP 管理器，回调在这个线程上跑）
	const double Deadline = FPlatformTime::Seconds() + XWLLM::GetConfig().TimeoutSeconds + 15.0;
	while (!*bDone && FPlatformTime::Seconds() < Deadline)
	{
		FHttpModule::Get().GetHttpManager().Tick(0.05f);
		FPlatformProcess::Sleep(0.05f);
	}
	if (!*bDone) { XW_ASK_LOG(TEXT("Timed out waiting for the reply")); }
}

} // namespace XWLLMAsk
