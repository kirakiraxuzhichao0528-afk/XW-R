// Copyright Epic Games, Inc. All Rights Reserved.

// 局内控制器：事件布告与剧情（代码规范 B1 从 XWDemoPlayerController.cpp 拆出）

#include "Game/XWDemoPlayerController.h"
#include "UI/C3/SXWHud.h"
#include "UI/C3/SXWNoticeCard.h"
#include "UI/C3/SXWStoryPage.h"
#include "Render/XWLambLook.h"
#include "World/BattleState.h"
#include "World/SignatureSkills.h"
#include "World/Spatial.h"

#include "World/Chronicle.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "Story/StoryEngine.h"
#include "Progress/UnlockTexts.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"

#include "Game/XWDemoGameMode.h"
#include "Game/XWGameUserSettings.h"
#include "LLM/XWLLMClient.h"
#include "Core/XWText.h"
#include "Game/XWSaveFile.h"
#include "Game/XWSessionSubsystem.h"
#include "Look/XWLookSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "Render/XWMapCameraPawn.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "Progress/ProgressTree.h"
#include "UI/SXWTileYieldLayer.h"
#include "UI/SXWTileResourceLayer.h"
#include "UI/SXWTileHighlightLayer.h"
#include "World/PlayerEvents.h"
#include "World/MoveOrders.h"
#include "World/Commands.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "UI/SXWMapLabelLayer.h"
#include "Entity/DistrictRegistry.h"
#include "World/WorldEvents.h"
#include "Vision/CivilizationKnowledge.h"
#include "Entity/PersonTemplate.h"
#include "Entity/PersonTypes.h"
#include "Entity/EntityRegistry.h"
#include "Engine/UserInterfaceSettings.h"
#include "Entity/CityRegistry.h"
#include "World/CivilizationBirth.h"
#include "World/ResourceTypes.h"
#include "World/YieldTypes.h"
#include "World/YogStart.h"
#include "Progress/CivilizationProgress.h"
#include "Core/XWData.h"
#include "UI/XWMapHighlights.h"
#include "Render/XWMapRenderer.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "UI/XWStyle.h"
#include "World/Captives.h"
#include "UI/SXWVoiceBubbles.h"
#include "World/YogAbilities.h"
#include "World/Family.h"
#include "UI/C3/SXWShellPages.h"
#include "UI/C3/XWC3Shell.h"
#include "UI/C3/SXWNewGamePage.h"
#include "UI/C3/SXWEnding.h"
#include "UI/C3/XWC3Wizard.h"
#include "UI/C3/XWC3Stars.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "World/Observation.h"
#include "Game/XWGameLog.h"

// ============================================================================
// ⭐⭐ 事件布告（NB.1）
// ============================================================================

void AXWDemoPlayerController::ShowNotice(const FString& NoticeId, const FXWNoticeArgs& Args)
{
	const FXWNoticeDef* Def = FXWNoticeText::Get().Find(NoticeId);
	if (Def == nullptr)
	{
		// ⚠️⚠️ 写错 Id **必须看得见** —— ⭐ 默默不弹的话，
		//    「那段话没出来」的原因有十几种，查起来最费时间。
		UE_LOG(LogXW, Warning, TEXT("[XW.Notice] Notice not in the table: %s"), *NoticeId);
		ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.NoticeMissing")), TEXT("Id"), FText::FromString(NoticeId)), true);
		return;
	}

	// NB.2：`Once` 问的是本局弹过没有，弹过的布告跟着存档走，所以读档后屏障那条不会再弹
	AXWDemoGameMode* Mode = GetDemoMode();
	if (Def->bOnce && Mode != nullptr && Mode->HasShownNotice(NoticeId))
	{
		return;
	}

	// 三档都记「弹过」（含 `Toast` 与 `Silent`）
	if (Mode != nullptr)
	{
		Mode->MarkNoticeShown(NoticeId);
	}

	const FText Body = FXWNoticeText::Format(Def->Body, Args);

	switch (Def->Level)
	{
	case EXWNoticeLevel::Toast:
		// ⭐ 复用现成的提示条 —— ⚠️ 它没有标题
		ShowToast(Body);
		return;

	case EXWNoticeLevel::Silent:
		// ⏳ NB.2 之前没有日志，这一档现在**等于什么都不做**
		UE_LOG(LogXW, Log, TEXT("[XW.Notice] (silent) %s"), *Body.ToString());
		return;

	case EXWNoticeLevel::Modal:
	default:
		break;
	}

	NoticeQueue.Add({ FXWNoticeText::Format(Def->Title, Args), Body });
	++NoticeBatchTotal;

	if (!bNoticeOpen)
	{
		ShowNextNotice();
	}
}

void AXWDemoPlayerController::ShowChronicleNotice(const FChronicleEntry& Entry)
{
	TArray<const FXWNoticeDef*> Defs;
	FXWNoticeText::Get().FindByWhen(FString(TEXT("Chronicle.")) + GetChronicleKindId(Entry.Kind), Defs);
	FXWNoticeArgs Args;
	Args.Turn = Entry.Turn;
	if (Defs.Num() > 0 && Defs[0])   // 单独写了这一类：照它
	{
		Args.Subject = Entry.SubjectName;
		Args.Other = Entry.OtherName;
		Args.Count = Entry.Count;
		Args.Amount = Entry.Amount;
		ShowNotice(Defs[0]->Id, Args);
		return;
	}
	Args.Subject = GetChronicleKindName(Entry.Kind);   // 通用：标题 = 种类名、正文 = 编年史那一句
	Args.Other = XWChronicle::Describe(Entry);
	ShowNotice(TEXT("Notice.Chronicle"), Args);
}

void AXWDemoPlayerController::PlayTriggerStories(const FString& Trigger)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	TArray<const FStoryDef*> Stories;
	XWStory::GetStoriesByTrigger(Trigger, Stories);
	TArray<FString> Ids;
	for (const FStoryDef* Story : Stories)
	{
		if (!Story->Condition.IsEmpty() && (!World || XWStory::Evaluate(*World, Story->Condition, FStoryBinding()) != EStoryTruth::True)) { continue; }
		Ids.Add(Story->Id);   // 先拷 Id：播的过程中剧情表若被重读，指针会失效
	}
	for (const FString& Id : Ids)
	{
		PlayStory(Id);   // 布告在 PlayStory 里转给 ShowNotice
	}
}

void AXWDemoPlayerController::ShowNextNotice()
{
	if (bNoticeOpen || NoticeQueue.Num() == 0 || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	if (!bGameHudBuilt && !XWC3Hud::IsOpen()) { return; }   // 局内界面还没搭：排着，BuildGameHud 搭完再出

	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);

	// ⭐ 文字直接传进去，不走属性 lambda —— 队列头会变，绑 lambda 反而要多操心生命周期。
	// C3 第 21 步：布告卡（21-6 甲），「关闭」回到 DismissCurrentNotice
	const FPendingNotice& Current = NoticeQueue[0];
	const int32 Ordinal = NoticeBatchTotal - NoticeQueue.Num() + 1;
	bNoticeOpen = true;
	SetCameraLocked(true);
	XWC3Notice::Show(Current.Title, Current.Body, Ordinal, NoticeBatchTotal, FSimpleDelegate::CreateLambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->DismissCurrentNotice(); } }));
}

void AXWDemoPlayerController::DismissCurrentNotice()
{
	if (!bNoticeOpen)
	{
		return;
	}

	XWC3Notice::Close();   // C3 第 21 步
	bNoticeOpen = false;

	if (NoticeQueue.Num() > 0)
	{
		NoticeQueue.RemoveAt(0);
	}

	// ⭐ 后面还排着就接着弹 —— ⚠️ 中间不放开镜头和输入，免得闪一下
	if (NoticeQueue.Num() > 0)
	{
		ShowNextNotice();
		return;
	}

	NoticeBatchTotal = 0;

	// ⭐ 底下可能还压着暂停菜单 —— ⚠️ 交给它统一处理
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::ToggleNoticeLog()
{
	// 原布告日志页（L9a-13）随网页层删了（C3 第 26 步）：L 键开编年史（第 16 步）；游戏模式只记弹过哪些布告（第 152 问）
	XWC3Chronicle::Open();
}

void AXWDemoPlayerController::RestoreInputAfterNotice()
{
	// 布告卡、剧情页、结局都是 C3 的页，键盘焦点归它们自己的宿主；这里只放开镜头与回合输入
	SetCameraLocked(false);
	SetGameInputMode();
}

// ============================================================================
// 剧情（玩家介入 A-3c）
// ============================================================================

void AXWDemoPlayerController::PlayStory(const FString& StoryId, const FStoryBinding& Binding, bool bPreview, bool bWorldChoice)
{
	const FStoryDef* Story = XWStory::FindStory(StoryId);
	if (!Story)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Story] Story not in the table: %s"), *StoryId);
		ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.StoryMissing")), TEXT("Id"), FText::FromString(StoryId)), true);
		return;
	}
	if (Story->Kind == EStoryKind::Notice)
	{
		ShowNotice(StoryId);
		return;
	}
	if (const AXWDemoGameMode* Mode = GetDemoMode(); Mode && !bPreview && !bWorldChoice && Mode->HasSeenStory(StoryId))
	{
		return;   // 剧情都是唯一的，这局播过了（A-3d / A-3f1）
	}
	FStorySession Session;
	Session.Id = StoryId;
	Session.bPreview = bPreview;
	Session.bWorldChoice = bWorldChoice;   // 世界剧情的唯一由世界的记录管，不记「播过」
	Session.Binding = Binding;
	if (Session.Binding.MainRole.IsEmpty() && Story->Roles.Num() > 0) { Session.Binding.MainRole = Story->Roles[0].Name; }
	const bool bAdvisor = Story->Kind == EStoryKind::Advisor;
	TArray<FStorySession>& Queue = bAdvisor ? AdvisorQueue : StoryQueue;
	Queue.Add(MoveTemp(Session));
	if (Queue.Num() == 1) { ShowStoryPage(bAdvisor); }
}

void AXWDemoPlayerController::ShowStoryPage(bool bAdvisor)
{
	TArray<FStorySession>& Queue = bAdvisor ? AdvisorQueue : StoryQueue;
	if (Queue.Num() == 0 || !GEngine || !GEngine->GameViewport) { return; }

	if (bAdvisor && (bStoryOpen || StoryQueue.Num() > 0)) { return; }   // 顾问等开场页、对话播完再出（A-3d：新手指引开关还没定）
	if (!bGameHudBuilt) { return; }   // 局内界面还没搭（主菜单读档时等玩家选的剧情先于 EnterGame 弹）：排着，BuildGameHud 搭完再出

	FStorySession& Session = Queue[0];
	const FStoryDef* Story = XWStory::FindStory(Session.Id);
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const bool bTutorialOff = Story && Story->bTutorial && Mode && !Mode->IsTutorialOn();   // 新手指引关着：属于指引的不播（A-3d）
	if (!Story || !World || !Story->Pages.IsValidIndex(Session.Page) || bTutorialOff)   // 剧情表重读后没了这段 / 这一页，或者没有世界
	{
		Queue.RemoveAt(0);
		if (Queue.Num() > 0) { ShowStoryPage(bAdvisor); return; }
		if (!bAdvisor) { bStoryOpen = false; XWC3Story::Close(); RestoreInputAfterNotice(); }
		return;
	}

	if (Session.Page == 0 && !Session.bPreview && !Session.bWorldChoice && Mode) { Mode->MarkStorySeen(Story->Id); }   // 剧情都是唯一的：开始播就算播过（A-3d）

	const FStoryPage& Page = Story->Pages[Session.Page];
	XWStory::GetVisibleOptions(*World, Page, Session.Binding, Session.Visible);
	TArray<FText> Options;
	for (const int32 Index : Session.Visible) { Options.Add(FText::FromString(XWStory::FormatText(*World, Page.Options[Index].Text, Session.Binding))); }
	const bool bLast = Session.Page == Story->Pages.Num() - 1;
	FText Continue;
	switch (Story->Kind)
	{
	case EStoryKind::Opening: Continue = bLast ? XWText::Get(TEXT("Demo.StoryBegin")) : XWText::Get(TEXT("Demo.StoryNextPage")); break;
	case EStoryKind::Advisor: Continue = bLast ? XWText::Get(TEXT("Demo.StoryGotIt")) : XWText::Get(TEXT("Demo.StoryContinue")); break;
	default:                  Continue = bLast ? XWText::Get(TEXT("Demo.StoryClose")) : XWText::Get(TEXT("Demo.StoryContinue")); break;
	}

	// C3 第 21 步：剧情页（21-6 甲）；顾问也走对话版式（21-4 甲）
	XWC3Story::FPageView V;
	V.bOpening = Story->Kind == EStoryKind::Opening;
	V.bMain = Story->Layer == EStoryLayer::Main;
	V.bEnding = Story->Layer == EStoryLayer::Ending;
	V.bYog = Page.Speaker == TEXT("Yog");
	V.Title = FText::FromString(Story->Title);
	V.Speaker = FText::FromString(XWStory::GetSpeakerName(*World, *Story, Page, Session.Binding));
	V.Body = FText::FromString(XWStory::FormatText(*World, Page.Text, Session.Binding));
	V.Options = Options;
	V.Continue = Continue;
	V.Image = V.bOpening ? Page.Image : XWStory::GetSpeakerPortrait(Page);
	V.Page = Session.Page + 1;
	V.Total = Story->Pages.Num();
	if (!bAdvisor) { bStoryOpen = true; }
	SetCameraLocked(true);
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	XWC3Story::Show(V, [WeakThis, bAdvisor](int32 I) { if (WeakThis.IsValid()) { WeakThis->OnStoryChoose(bAdvisor, I); } },
		FSimpleDelegate::CreateLambda([WeakThis, bAdvisor]() { if (WeakThis.IsValid()) { WeakThis->EndStory(bAdvisor); } }));   // 跳过 = 照旧 EndStory（21-8 甲）
}

void AXWDemoPlayerController::OnStoryChoose(bool bAdvisor, int32 VisibleIndex)
{
	TArray<FStorySession>& Queue = bAdvisor ? AdvisorQueue : StoryQueue;
	if (Queue.Num() == 0) { return; }
	FStorySession& Session = Queue[0];
	const FStoryDef* Story = XWStory::FindStory(Session.Id);
	if (!Story || !Story->Pages.IsValidIndex(Session.Page)) { EndStory(bAdvisor); return; }

	if (Session.Visible.IsValidIndex(VisibleIndex))
	{
		const FStoryOption& Option = Story->Pages[Session.Page].Options[Session.Visible[VisibleIndex]];
		if (Session.bWorldChoice) { Session.Path.Add(Session.Visible[VisibleIndex] + 1); }   // 世界剧情：记下路径，走完再提交
		for (const FStoryEffect& Effect : Option.Effects)
		{
			if (Session.bWorldChoice) { break; }   // 世界剧情的后果由世界在「剧情选择」生效时执行（A-3g）
			UE_LOG(LogXW, Display, TEXT("[XW.Story] %s chose \"%s\": effect \"%s\" not applied until A-3g"), *Session.Id, *Option.Text, *Effect.Text);
		}
		if (Option.Action == TEXT("Close") || Option.Action == TEXT("SkipOpening"))
		{
			EndStory(bAdvisor);
			return;
		}
		if (Option.Action == TEXT("TutorialOn") || Option.Action == TEXT("TutorialOff"))   // A-3d
		{
			if (AXWDemoGameMode* Mode = GetDemoMode()) { Mode->SetTutorialOn(Option.Action == TEXT("TutorialOn")); }
		}
		else if (!Option.Action.IsEmpty())   // 打开捏人界面（A-4）
		{
			ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.StoryActionPending")), TEXT("Action"), FText::FromString(Option.Action)));
		}
		if (!Option.Goto.IsEmpty())
		{
			const int32 Target = XWStory::FindPage(*Story, Option.Goto);
			if (Target != INDEX_NONE)
			{
				Session.Page = Target;
				ShowStoryPage(bAdvisor);
				return;
			}
		}
	}
	if (Session.Page + 1 < Story->Pages.Num())
	{
		++Session.Page;
		ShowStoryPage(bAdvisor);
		return;
	}
	EndStory(bAdvisor);
}

void AXWDemoPlayerController::EndStory(bool bAdvisor)
{
	TArray<FStorySession>& Queue = bAdvisor ? AdvisorQueue : StoryQueue;
	if (Queue.Num() > 0 && Queue[0].bWorldChoice)   // 世界剧情走完：选择路径提交给世界（A-3f2）
	{
		const FStorySession Done = Queue[0];
		QueuedWorldStories.Remove(Done.Id);
		AXWDemoGameMode* Mode = GetDemoMode();
		const FStoryRecord* Record = Mode && Mode->GetSimWorld() ? XWStoryEngine::FindRecord(*Mode->GetSimWorld(), Done.Id) : nullptr;
		if (Mode && Record && Record->bAwaitingPlayer)
		{
			FXWCommand Command;
			Command.Verb = ECommandVerb::ChooseStory;
			Command.Id = FName(*Done.Id);
			for (const int32 Choice : Done.Path) { Command.Ids.Add(FName(*FString::FromInt(Choice))); }
			Command.Reason = TEXT("player story choice");
			if (!XWGovernor::GetMonarch(*Mode->GetSimWorld(), Record->Civ).IsSet() && Record->Roles.Num() > 0) { Command.Issuer = Record->Roles[0].Person; }   // 还没有王（律令之前）：由这段的主角色下
			const FCommandResult Result = Mode->IssuePlayerCommand(Command, Record->Civ);
			if (!Result.bOk) { ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.StoryChoiceFailed")), TEXT("Reason"), FText::FromString(Result.Text)), true); }
		}
	}
	if (Queue.Num() > 0) { Queue.RemoveAt(0); }
	if (Queue.Num() > 0)
	{
		ShowStoryPage(bAdvisor);
		return;
	}
	XWC3Story::Close();   // C3 第 21 步
	if (!bAdvisor)
	{
		bStoryOpen = false;
		RestoreInputAfterNotice();
		if (AdvisorQueue.Num() > 0) { ShowStoryPage(true); }   // 等着的顾问可以出了（A-3d）
	}
}

void AXWDemoPlayerController::ShowAwaitingStories()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	// 顾问的提示不挡回合，回合推进时世界已替玩家收起：排着的顾问卡也撤掉（2026-11-02 用户定）
	const FString FrontBefore = AdvisorQueue.Num() > 0 ? AdvisorQueue[0].Id : FString();
	AdvisorQueue.RemoveAll([this, World](const FStorySession& S)
	{
		if (!S.bWorldChoice) { return false; }
		const FStoryRecord* Record = XWStoryEngine::FindRecord(*World, S.Id);
		if (Record && Record->bAwaitingPlayer) { return false; }
		QueuedWorldStories.Remove(S.Id);
		return true;
	});
	if (!FrontBefore.IsEmpty() && (AdvisorQueue.Num() == 0 || AdvisorQueue[0].Id != FrontBefore))   // 正显示的那张撤了
	{
		if (AdvisorQueue.Num() > 0) { ShowStoryPage(true); }
	}
	TArray<FString> Ids;
	for (const FStoryRecord& Record : World->StoryState.Records)
	{
		if (Record.bAwaitingPlayer && World->IsPlayerControlled(Record.Civ) && !QueuedWorldStories.Contains(Record.Id)) { Ids.Add(Record.Id); }
	}
	for (const FString& Id : Ids)
	{
		const FStoryRecord* Record = XWStoryEngine::FindRecord(*World, Id);
		if (!Record || !XWStory::FindStory(Id)) { continue; }
		QueuedWorldStories.Add(Id);
		PlayStory(Id, XWStoryEngine::MakeBinding(*World, *Record), /*bPreview*/ false, /*bWorldChoice*/ true);
	}
}
