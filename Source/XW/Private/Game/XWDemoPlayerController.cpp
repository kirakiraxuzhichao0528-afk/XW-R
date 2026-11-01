// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWDemoPlayerController.h"
#include "World/BattleState.h"
#include "World/SignatureSkills.h"
#include "World/Spatial.h"

#include "World/Chronicle.h"
#include "World/Exploration.h"
#include "World/Authority.h"
#include "World/GodSpecials.h"
#include "World/LandmarkTypes.h"
#include "World/XWWorld.h"
#include "UI/XWPortraitStudio.h"
#include "UI/XWLeaderLines.h"
#include "World/Rules.h"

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

#include "Game/XWDemoGameMode.h"
#include "Game/XWGameUserSettings.h"
#include "LLM/XWLLMClient.h"
#include "Core/XWText.h"
#include "Game/XWSaveFile.h"
#include "Game/XWSessionSubsystem.h"
#include "Look/XWLookSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "Render/XWMapCameraPawn.h"
#include "UI/SXWGameUI.h"
#include "UI/SXWNoticeCard.h"
#include "UI/SXWStoryView.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "Progress/ProgressTree.h"
#include "UI/SXWNoticeLog.h"
#include "UI/SXWNewGameWizard.h"
#include "UI/SXWTileYieldLayer.h"
#include "UI/SXWTileResourceLayer.h"
#include "UI/SXWTileHighlightLayer.h"
#include "UI/SXWCapitalPicker.h"
#include "UI/SXWAdamChildPicker.h"
#include "World/PlayerEvents.h"
#include "World/MoveOrders.h"
#include "World/Commands.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "UI/SXWBattleBar.h"
#include "UI/SXWMapLabelLayer.h"
#include "World/DistrictAdjacency.h"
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
#include "UI/SXWViewpointBar.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "UI/XWWebUI.h"
#include "UI/XWWebShell.h"
#include "UI/XWWebWizard.h"
#include "UI/XWWebTopicsPerson.h"
#include "UI/XWWebTopicsCity.h"
#include "UI/XWWebTopicsRegime.h"
#include "UI/XWWebTopicsDiplo.h"
#include "UI/XWWebTopicsDeal.h"
#include "UI/XWWebTopicsLog.h"
#include "UI/XWWebTopicsTile.h"
#include "UI/XWWebTopicsMarket.h"
#include "UI/XWWebTopicsStars.h"
#include "World/Captives.h"
#include "World/Serenity.h"
#include "World/Morale.h"
#include "UI/SXWVoiceBubbles.h"
#include "World/YogAbilities.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "World/Family.h"

namespace
{
	// 视口里的层级：产出图标贴着地图最底下，回合条 / 向导在其上，暂停菜单再盖上去；
	// 提示条最上（暂停菜单里保存后也要看得见）
	constexpr int32 ZOrderYieldLayer = 5;
	constexpr int32 ZOrderHighlightLayer = 4;   // 地图高亮压在产出图标之下（A-4b）
	constexpr int32 ZOrderMapBanner = 3;        // 城市横幅压在地图高亮之下：邻格的路径回合数、倒计时、飘字不被它盖住（A-6 验收）
	constexpr int32 ZOrderCapitalBanner = 20;   // 选首都（A-4c）：横幅、悬停卡片在 HUD 之上，确认卡在布告之下
	constexpr int32 ZOrderCapitalConfirm = 130;
	constexpr int32 ZOrderChildPicker = 130;   // 亚当之子选人卡（A-4d），同确认卡一层
	constexpr int32 ZOrderHud = 10;
	constexpr int32 ZOrderWebLayer = 60;
	constexpr int32 ZOrderVoiceBubbles = 8;     // 地图心声气泡（L9a-2）：城市横幅、产出图标之上，Slate 界面之下        // 网页界面层（L9a-1）：Slate 界面、顾问之上，暂停菜单、布告之下

	TAutoConsoleVariable<int32> CVarXWWebLayer(
		TEXT("xw.WebLayer"),
		1,
		TEXT("Web UI layer (L9a-1): 1 = build it with the in-game HUD, 0 = Slate only. Takes effect when the HUD is rebuilt."));
	constexpr int32 ZOrderPauseMenu = 100;
	// ⭐ 布告压在暂停菜单之上（NB.1）—— ⚠️ 当前唯一触发点是开局，两者碰不到一起
	constexpr int32 ZOrderNotice = 150;
	// ⭐ 日志面板压在布告之下（NB.2）—— ⚠️ 日志开着时收不到 L，也碰不到
	constexpr int32 ZOrderNoticeLog = 140;
	// 剧情（A-3c）：开场页、对话压在布告之下（剧情播到一半弹布告，布告先读）；顾问只在 HUD 之上
	constexpr int32 ZOrderStory = 145;
	constexpr int32 ZOrderAdvisor = 50;
	constexpr int32 ZOrderToast = 200;

	constexpr double ToastSeconds = 3.0;
}

AXWDemoPlayerController::AXWDemoPlayerController()
{
	bShowMouseCursor = true;
}

AXWDemoGameMode* AXWDemoPlayerController::GetDemoMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
}

void AXWDemoPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// MF.3：进关卡时应用界面缩放（设置里存的值）；JP-1：语言同理
	if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->ApplyUIScale();
		Settings->ApplyLanguage();
		Settings->ApplyLLM();   // E-8a：大模型照设置开关（控制台 XW.LLM.On 照旧能临时切）；L8b-8 起连同用哪边、地址
	}

	// ⚠️ 挂哪套界面等 GameMode 通知（EnterSetup / EnterGame）。
	//    若 GameMode 的 BeginPlay 先跑完了，这里补一次。
	if (const AXWDemoGameMode* Mode = GetDemoMode())
	{
		if (Mode->IsInSetup() && !WizardRoot.IsValid())
		{
			EnterSetup();
		}
		else if (Mode->IsWorldReady() && !TurnBarRoot.IsValid())
		{
			EnterGame();
		}
	}
}

void AXWDemoPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveWidget(WizardRoot);
	RemoveWidget(TurnBarRoot);
	RemoveWidget(CourtNavRoot);
	RemoveWidget(TurnBannerRoot);
	RemoveWidget(WhisperRoot);
	RemoveWidget(ToastRoot);
	RemoveWidget(NoticeRoot);
	RemoveWidget(NoticeLogRoot);
	RemoveWidget(StoryRoot);
	RemoveWidget(AdvisorRoot);
	RemoveWidget(YieldLayerRoot);
	RemoveWidget(ResourceLayerRoot);
	RemoveWidget(HighlightLayerRoot);
	RemoveWidget(CapitalBannerRoot);
	RemoveWidget(CapitalCardRoot);
	RemoveWidget(CapitalConfirmRoot);
	RemoveWidget(ChildPickerRoot);
	RemoveWidget(BattleQueueRoot);
	RemoveWidget(BattleNoteRoot);
	RemoveWidget(PersonPanelRoot);
	RemoveWidget(CityPanelRoot);
	RemoveWidget(PlacePromptRoot);
	RemoveWidget(PlaceConfirmRoot);
	RemoveWidget(MapLabelRoot);
	RemoveWidget(MapBannerRoot);
	RemoveWidget(ViewpointBarRoot);
	RemoveWidget(TopBarRoot);
	RemoveWidget(StarChartRoot);
	RemoveWidget(OracleRoot);
	RemoveWidget(NotifyRoot);
	YieldLayer.Reset();
	ResourceLayer.Reset();
	if (bPauseMenuOpen)
	{
		RemoveWidget(PauseMenuRoot);
	}
	PauseMenuRoot.Reset();
	PauseMenu.Reset();

	// ⚠️ 界面缩放写在 CDO 上，编辑器内退出游戏要还原，否则留在编辑器进程里
	UXWGameUserSettings::RestoreEditorUIScale();
	UXWGameUserSettings::RestoreEditorLanguage();

	Super::EndPlay(EndPlayReason);
}

void AXWDemoPlayerController::RemoveWidget(TSharedPtr<SWidget>& Widget)
{
	if (Widget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
}

// ---------------------------------------------------------------------------
// 开局设置
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::EnterSetup()
{
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport || WizardRoot.IsValid())
	{
		return;
	}

	UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
	if (!Session)
	{
		return;
	}

	bInSetup = true;
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);

	WizardRoot =
		SNew(SXWNewGameWizard)
		.Config(&Session->GetNewGameConfigMutable())
		.OnBack_Lambda([WeakThis]()
		{
			if (AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr)
			{
				Mode->ReturnToFrontEnd();
			}
		})
		.OnStart_Lambda([WeakThis](TSharedPtr<FMapGenContext> Context)
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (Mode && Context.IsValid())
			{
				Mode->StartFromSetup(Context);
				WeakThis->EnterGame();
			}
		})
		.OnRebuildPreview_Lambda([WeakThis](TSharedPtr<FMapGenContext> Context)
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			UXWSessionSubsystem* S = (WeakThis.IsValid() && WeakThis->GetGameInstance())
				? WeakThis->GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
			if (Mode && S && Context.IsValid())
			{
				Mode->RebuildPreview(*Context, S->GetNewGameConfig().Render);
			}
		})
		.OnSelectLook_Lambda([WeakThis](EXWLook Look)
		{
			const UWorld* World = WeakThis.IsValid() ? WeakThis->GetWorld() : nullptr;
			if (UXWLookSubsystem* Looks = World ? World->GetSubsystem<UXWLookSubsystem>() : nullptr)
			{
				Looks->SetLook(Look);
			}
		})
		.OnPageChanged_Lambda([WeakThis](int32 Page)
		{
			// ⭐ 镜头只在第三页「美术」可操作：前两页是整块面板，地图在后面看不见
			if (WeakThis.IsValid())
			{
				WeakThis->SetCameraLocked(Page != SXWNewGameWizard::PageLook);
			}
		});

	GEngine->GameViewport->AddViewportWidgetContent(WizardRoot.ToSharedRef(), ZOrderHud);

	SetCameraLocked(true);
	SetGameInputMode();
	StartSetupWeb();   // 网页开局向导（L9a-15）：起来了撤掉上面的 Slate 向导
}

// ---------------------------------------------------------------------------
// 一局进行中
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::BuildGameHud()
{
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);

	// --- 地块产出图标：铺满视口，压在 HUD 之下（Y 键切显隐）--------------------
	//
	// ⚠️ 三个取值全部走 lambda 现取：读档会换掉世界对象，重开可能换掉渲染器 Actor，
	//    在这里抓一次指针存下来的话，读完档整层就哑了。
	YieldLayerRoot = SAssignNew(YieldLayer, SXWTileYieldLayer)
		.RendererGetter([WeakThis]() -> AXWMapRenderer*
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetMapRenderer() : nullptr;
		})
		.WorldGetter([WeakThis]() -> const FXWWorld*
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetSimWorld() : nullptr;
		})
		.TurnGetter([WeakThis]() -> int32
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetCurrentTurn() : 0;
		})
		.ViewpointGetter([WeakThis]() -> FCivilizationHandle
		{
			if (!WeakThis.IsValid()) { return FCivilizationHandle(); }
			if (WeakThis->GetViewpointCivilization().IsSet()) { return WeakThis->GetViewpointCivilization(); }
			const AXWDemoGameMode* Mode = WeakThis->GetDemoMode();   // 没选视角时跟着战争迷雾走（E-5）：只显示犹格文明探索过的格
			return Mode ? Mode->GetFogViewer() : FCivilizationHandle();
		});
	GEngine->GameViewport->AddViewportWidgetContent(YieldLayerRoot.ToSharedRef(), ZOrderYieldLayer);

	// --- 地块资源标记：与产出层同一层级、同一个视角（2026-09-26，资源显示）----------
	//
	// ⚠️ 只画视角文明看得见的资源；自由视角画全部。取值同样全走 lambda 现取。
	ResourceLayerRoot = SAssignNew(ResourceLayer, SXWTileResourceLayer)
		.RendererGetter([WeakThis]() -> AXWMapRenderer*
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetMapRenderer() : nullptr;
		})
		.WorldGetter([WeakThis]() -> const FXWWorld*
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetSimWorld() : nullptr;
		})
		.TurnGetter([WeakThis]() -> int32
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetCurrentTurn() : 0;
		})
		.ViewpointGetter([WeakThis]() -> FCivilizationHandle
		{
			if (!WeakThis.IsValid()) { return FCivilizationHandle(); }
			if (WeakThis->GetViewpointCivilization().IsSet()) { return WeakThis->GetViewpointCivilization(); }
			const AXWDemoGameMode* Mode = WeakThis->GetDemoMode();   // 没选视角时跟着战争迷雾走（E-5）：只显示犹格文明探索过的格
			return Mode ? Mode->GetFogViewer() : FCivilizationHandle();
		});
	GEngine->GameViewport->AddViewportWidgetContent(ResourceLayerRoot.ToSharedRef(), ZOrderYieldLayer);

	// --- 地图高亮层（A-4b）：悬停、选中、范围、逐格上色 ---------------------------
	if (!MapHighlights.IsValid()) { MapHighlights = MakeShared<FXWMapHighlights>(); }
	HighlightLayerRoot = SNew(SXWTileHighlightLayer)
		.RendererGetter([WeakThis]() -> AXWMapRenderer*
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetMapRenderer() : nullptr;
		})
		.WorldGetter([WeakThis]() -> const FXWWorld*
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetSimWorld() : nullptr;
		})
		.Highlights(MapHighlights);
	GEngine->GameViewport->AddViewportWidgetContent(HighlightLayerRoot.ToSharedRef(), ZOrderHighlightLayer);
	OnTileClicked.AddUObject(this, &AXWDemoPlayerController::OnMapTileClicked);   // 左键选人（A-6a）

	// 地图文字层（A-6c）：城市横幅一层压在高亮之下，倒下倒计时与飘字一层在上面
	if (!MapLabels.IsValid()) { MapLabels = MakeShared<FXWMapLabels>(); }
	auto MakeLabelLayer = [WeakThis, this](EXWMapLabelPart Part) -> TSharedRef<SWidget>
	{
		return SNew(SXWMapLabelLayer)
			.Part(Part)
			.RendererGetter([WeakThis]() -> AXWMapRenderer*
			{
				AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				return Mode ? Mode->GetMapRenderer() : nullptr;
			})
			.WorldGetter([WeakThis]() -> const FXWWorld*
			{
				const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				return Mode ? Mode->GetSimWorld() : nullptr;
			})
			.Labels(MapLabels);
	};
	MapBannerRoot = MakeLabelLayer(EXWMapLabelPart::Banners);
	GEngine->GameViewport->AddViewportWidgetContent(MapBannerRoot.ToSharedRef(), ZOrderMapBanner);
	MapLabelRoot = MakeLabelLayer(EXWMapLabelPart::Overlay);
	GEngine->GameViewport->AddViewportWidgetContent(MapLabelRoot.ToSharedRef(), ZOrderYieldLayer);

	// 战斗预览卡（A-6b）：跟着鼠标
	BattleNoteRoot = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SAssignNew(BattleNote, SXWPointerNote)
			.LinesGetter([WeakThis]() { return WeakThis.IsValid() ? WeakThis->BattlePreviewLines : TArray<FString>(); })
		];
	BattleNote->SetVisibility(EVisibility::Collapsed);
	GEngine->GameViewport->AddViewportWidgetContent(BattleNoteRoot.ToSharedRef(), ZOrderCapitalBanner + 1);

	// 人物面板（A-7a）：左下角，选中人时出现
	PersonPanelRoot = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(24.0f, 0.0f, 0.0f, 24.0f))
		.Visibility_Lambda([WeakThis]()
		{
			const bool bShow = WeakThis.IsValid() && !WeakThis->WebUI.IsValid() && WeakThis->SelectedPerson.IsSet() && WeakThis->PersonPanelData.bValid && !WeakThis->bCapitalPicking;   // 网页层开着时换成网页人物卡（L9a-6）
			return bShow ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		})
		[
			SAssignNew(PersonPanelWidget, SXWPersonPanel)
			.DataGetter([WeakThis]() -> const FXWPersonPanelData* { return WeakThis.IsValid() ? &WeakThis->PersonPanelData : nullptr; })
			.OnAction_Lambda([WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnPersonPanelAction(Index); } })
			.OnSlot_Lambda([WeakThis](int32 Code, int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnPersonPanelSlot(Code, Index); } })
			.OnSelectPerson_Lambda([WeakThis](FPersonHandle Who) { if (WeakThis.IsValid()) { WeakThis->SelectPerson(Who); } })   // 家族页点人（2f）
		];
	GEngine->GameViewport->AddViewportWidgetContent(PersonPanelRoot.ToSharedRef(), ZOrderHud);

	// 城市面板（A-8a）：右侧、回合条上方，选中本国城时出现（选了人就收起）
	CityPanelRoot = SNew(SBox)
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.0f, 0.0f, 24.0f, 148.0f))   // 让出右下的结束回合缎带（R-9）
		.Visibility_Lambda([WeakThis]()
		{
			const bool bShow = WeakThis.IsValid() && !WeakThis->WebUI.IsValid() && WeakThis->CityPanelData.bValid && !WeakThis->SelectedPerson.IsSet() && !WeakThis->bCapitalPicking   // 网页层在时换成网页城市页（L9a-7）
				&& WeakThis->MapLabels.IsValid() && WeakThis->MapLabels->SelectedCity.IsSet();
			return bShow ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SXWCityPanel)
			.DataGetter([WeakThis]() -> const FXWCityPanelData* { return WeakThis.IsValid() ? &WeakThis->CityPanelData : nullptr; })
			.OnEntry_Lambda([WeakThis](int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnCityPanelEntry(Index); } })
		];
	GEngine->GameViewport->AddViewportWidgetContent(CityPanelRoot.ToSharedRef(), ZOrderHud);

	// 放置提示条（A-8b）：顶上居中
	PlacePromptRoot = SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.0f, 96.0f, 0.0f, 0.0f))
		.Visibility_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->bPlacing ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 10.0f))
			[
				SNew(STextBlock)
				.Text_Lambda([WeakThis]()
				{
					if (!WeakThis.IsValid() || !WeakThis->bPlacing) { return FText::GetEmpty(); }
					const FXWCityPanelEntry& E = WeakThis->PlaceEntry;
					if (E.bLeave) { return FText::FormatNamed(XWText::Get(TEXT("Demo.PlaceLeave")), TEXT("Name"), FText::FromString(E.Label.Left(E.Label.Find(TEXT(" · "))))); }   // A-8d
					if (E.bAim) { return XWText::Get(TEXT("Demo.PlaceAim")); }   // A-8e
					if (E.bWork) { return FText::FormatNamed(XWText::Get(TEXT("Demo.PlaceWork")), TEXT("Name"), FText::FromString(E.Label.Left(E.Label.Find(TEXT(" ——"))))); }   // E-7e
					const FString What = E.PlaceWonder.IsNone() ? FString(GetDistrictTypeName(E.PlaceDistrict)) : E.Label.Left(E.Label.Find(TEXT(" · ")));
					return FText::FormatNamed(XWText::Get(TEXT("Demo.PlacePick")), TEXT("Name"), FText::FromString(What));
				})
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::GoldHi)
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(PlacePromptRoot.ToSharedRef(), ZOrderCapitalBanner);

	// --- 顶栏（A-9a）：顶上横一条，有犹格文明才出 --------------------------------
	TopBarRoot =
		SNew(SBox)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Top)
		.Visibility_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->TopBarData.bValid ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SXWTopBar)
			.DataGetter([WeakThis]() -> const FXWTopBarData* { return WeakThis.IsValid() ? &WeakThis->TopBarData : nullptr; })
			.OnOpenStarChart_Lambda([WeakThis](int32 Tree) { if (WeakThis.IsValid()) { WeakThis->OpenStarChart(Tree); } })
			.OnToggleOverdraft_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->IssueKingCommand(ECommandVerb::SetOverdraft, !WeakThis->TopBarData.bAllowOverdraft); } })
			.OnAcclaimKing_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->IssueKingCommand(ECommandVerb::Acclaim, false); } })
		];
	GEngine->GameViewport->AddViewportWidgetContent(TopBarRoot.ToSharedRef(), ZOrderHud);

	// --- 右侧朝政入口（R-9，照界面原型 #nav）：领袖条下面；城市面板开着、选首都、大面板开着时收起 -------------
	CourtNavRoot =
		SNew(SBox)
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding_Lambda([WeakThis]() { return FMargin(0.0f, WeakThis.IsValid() && WeakThis->LeaderBarData.Entries.Num() > 0 ? 150.0f : 84.0f, 24.0f, 0.0f); })
		.Visibility_Lambda([WeakThis]()
		{
			if (!WeakThis.IsValid() || WeakThis->WebUI.IsValid() || !WeakThis->TopBarData.bValid || WeakThis->bCapitalPicking || WeakThis->bStarChartOpen || WeakThis->bOracleOpen || WeakThis->bPolicyOpen || WeakThis->bDiploOpen || WeakThis->bDealOpen || WeakThis->bBargainOpen || WeakThis->bPromoteOpen || WeakThis->bTrialOpen || WeakThis->bCraftOpen) { return EVisibility::Collapsed; }
			const bool bCityPanel = WeakThis->CityPanelData.bValid && !WeakThis->SelectedPerson.IsSet() && WeakThis->MapLabels.IsValid() && WeakThis->MapLabels->SelectedCity.IsSet();
			return bCityPanel ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
		})
		[
			SNew(SXWCourtNav)
			.DataGetter([WeakThis]() -> const FXWTopBarData* { return WeakThis.IsValid() ? &WeakThis->TopBarData : nullptr; })
			.OnMemorials_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenPolicyPanel(3); } })
			.OnPolicy_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenPolicyPanel(0); } })
			.OnOracle_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenOraclePanel(); } })
			.OnStarChart_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenStarChart((int32)EProgressTree::Num); } })
			.OnMethods_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenPolicyPanel(1); } })
			.OnChurch_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenPolicyPanel(2); } })
			.OnKing_Lambda([WeakThis]()
			{
				const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
				if (W && W->GetProtagonist().IsSet()) { WeakThis->SelectPerson(W->GetProtagonist()); }
			})
		];
	GEngine->GameViewport->AddViewportWidgetContent(CourtNavRoot.ToSharedRef(), ZOrderHud);

	// --- 领袖条（E-4c）：右上角、顶栏下面；认识的文明一个纸娃娃头像，点了开外交面板 -------------
	LeaderBarRoot =
		SNew(SBox)
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.0f, 76.0f, 24.0f, 0.0f))   // 顶栏 R-9 起高 66
		.Visibility_Lambda([WeakThis]()
		{
			if (!WeakThis.IsValid() || WeakThis->LeaderBarData.Entries.Num() == 0 || WeakThis->bCapitalPicking) { return EVisibility::Collapsed; }
			return EVisibility::SelfHitTestInvisible;
		})
		[
			SNew(SXWLeaderBar)
			.DataGetter([WeakThis]() -> const FXWLeaderBarData* { return WeakThis.IsValid() ? &WeakThis->LeaderBarData : nullptr; })
			.PortraitGetter([WeakThis](FPersonHandle H) -> const FSlateBrush* { return WeakThis.IsValid() ? WeakThis->GetPortraitBrush(H) : nullptr; })
			.OnClick_Lambda([WeakThis](FCivilizationHandle Civ) { if (WeakThis.IsValid()) { WeakThis->OpenDiploPanel(Civ); } })
		];
	GEngine->GameViewport->AddViewportWidgetContent(LeaderBarRoot.ToSharedRef(), ZOrderHud);

	// --- 通知栏（A-9c）：右侧、顶栏下面；城市面板开着、选首都、星位图开着时收起 -------------
	NotifyRoot =
		SNew(SBox)
		.HAlign(HAlign_Left)   // R-9：挪到左边视角条下面（世界动向），右边让给朝政入口
		.Visibility_Lambda([WeakThis]()
		{
			if (!WeakThis.IsValid() || WeakThis->WebUI.IsValid() || WeakThis->NotifyEntries.Num() == 0 || WeakThis->bCapitalPicking || WeakThis->bStarChartOpen || WeakThis->bOracleOpen || WeakThis->bPolicyOpen || WeakThis->bDiploOpen || WeakThis->bDealOpen || WeakThis->bBargainOpen || WeakThis->bPromoteOpen || WeakThis->bTrialOpen || WeakThis->bCraftOpen) { return EVisibility::Collapsed; }
			return EVisibility::SelfHitTestInvisible;
		})
		[
			SNew(SXWNotifyBar)
			.EntriesGetter([WeakThis]() -> const TArray<FXWNotifyEntry>* { return WeakThis.IsValid() ? &WeakThis->NotifyEntries : nullptr; })
			.OnClick_Lambda([WeakThis](int32 I) { if (WeakThis.IsValid() && WeakThis->NotifyActions.IsValidIndex(I)) { TFunction<void()> A = WeakThis->NotifyActions[I]; A(); } })
			.OnDismiss_Lambda([WeakThis](int32 I)
			{
				if (!WeakThis.IsValid() || !WeakThis->NotifyEntries.IsValidIndex(I)) { return; }
				if (const FString* PutOffKey = WeakThis->NotifyPutOffKeys.Find(WeakThis->NotifyEntries[I].Key)) { WeakThis->PutOffEvent(*PutOffKey); return; }   // 先不管（B-d）
				const AXWDemoGameMode* M = WeakThis->GetDemoMode();
				const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
				WeakThis->NotifyDismissed.Add(WeakThis->NotifyEntries[I].Key, W ? W->GetCurrentTurn() : 0);
				WeakThis->NotifyAt = -1.0;
				WeakThis->TickNotifications();
			})
		];
	// ⚠️ 不单独挂进视口：放进下面视角条那一列（R-9）

	// --- 视角切换条：左上角（顶栏下面，A-9a 起往下挪） ----------------------------
	ViewpointBarRoot =
		SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(24.0f, 84.0f, 0.0f, 0.0f))   // 顶栏 R-9 起高 66
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
			SNew(SXWViewpointBar)
			.WorldGetter([WeakThis]() -> const FXWWorld*
			{
				const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				return Mode ? Mode->GetSimWorld() : nullptr;
			})
			.TurnGetter([WeakThis]() -> int32
			{
				const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				return Mode ? Mode->GetCurrentTurn() : 0;
			})
			.Current_Lambda([WeakThis]()
			{
				return WeakThis.IsValid() ? WeakThis->GetViewpointCivilization() : FCivilizationHandle();
			})
			.OnSelect_Lambda([WeakThis](FCivilizationHandle Civ)
			{
				if (!WeakThis.IsValid())
				{
					return;
				}
				WeakThis->SetViewpointCivilization(Civ);

				// ⭐⭐ 用户 2026-09-23 反馈：切换文明视角镜头不会追过去，
				//    要自己在地图上找。⚠️ 只在切到**某个文明**时追焦
				//    （切回自由视角不跳镜头——那本来就是"看全世界"，没有一个
				//    该追的点）。追到该文明**首都**：`GetCapitalOf` 保证
				//    "没首都退回槽位序第一座城、一座城都没有才给无效句柄"，
				//    比"随便挑一座城"更确定。
				if (!Civ.IsSet()) { return; }

				AXWDemoGameMode* Mode = WeakThis->GetDemoMode();
				const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
				AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
				AXWMapCameraPawn* CameraPawn = Cast<AXWMapCameraPawn>(WeakThis->GetPawn());
				if (!World || !Renderer || !CameraPawn) { return; }

				const FCityHandle Capital = World->GetCities().GetCapitalOf(Civ);
				const FCity* CapitalCity = World->GetCities().Find(Capital);
				if (!CapitalCity || CapitalCity->CenterTile == INDEX_NONE) { return; }

				CameraPawn->SetFocusLocation(Renderer->GetTileWorldLocation(
					CapitalCity->CenterTile, Renderer->GetLastMapWidth(), Renderer->GetLastMapHeight()));
			})
			]
			// 透镜（玩家介入 E-1）：关 · 改良 · 信仰，同一时间只开一种；有犹格文明才出
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
			[
				SNew(SBorder)
				.Visibility_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->TopBarData.bValid ? EVisibility::Visible : EVisibility::Collapsed; })
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
				.Padding(FMargin(10.0f, 6.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(STextBlock).Text(XWText::Get(TEXT("Demo.LensTitle"))).Font(FXWStyle::Font(EXWFontSize::Caption, true)).ColorAndOpacity(XWColors::Gold)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("Demo.LensOff")))
						.bSelected_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->Lens == EXWLens::None; })
						.OnClicked_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->SetLens(EXWLens::None); } })
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("Demo.LensImprove")))
						.bSelected_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->Lens == EXWLens::Improve; })
						.OnClicked_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->SetLens(EXWLens::Improve); } })
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("Demo.LensFaith")))
						.bSelected_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->Lens == EXWLens::Faith; })
						.OnClicked_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->SetLens(EXWLens::Faith); } })
					]
				]
			]
			// 世界动向（通知栏，R-9 从右上挪来）
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 0.0f)
			[
				NotifyRoot.ToSharedRef()
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(ViewpointBarRoot.ToSharedRef(), ZOrderHud);

	// --- 回合条：右下角 ------------------------------------------------------
	TurnBarRoot =
		SNew(SBox)
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.0f, 0.0f, 32.0f, 32.0f))
		.Visibility_Lambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->WebUI.IsValid() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })   // 网页层开着时换成网页的缎带（L9a-2）
		[
			SNew(SXWTurnBar)
			.Turn_Lambda([WeakThis]()
			{
				const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				return Mode ? Mode->GetCurrentTurn() : 0;
			})
			.ButtonText_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->GetTurnButtonText() : FText::GetEmpty(); })
			.Warn_Lambda([WeakThis]()   // 「还有 N 本急奏未批」（R-9）
			{
				const int32 N = WeakThis.IsValid() && WeakThis->TopBarData.bValid ? WeakThis->TopBarData.MemorialsUrgent : 0;
				return N > 0 ? FText::FormatNamed(XWText::Get(TEXT("GameUI.UrgentWarn")), TEXT("Count"), FText::AsNumber(N)) : FText::GetEmpty();
			})
			.OnNextTurn_Lambda([WeakThis]()
			{
				if (WeakThis.IsValid()) { WeakThis->PressTurnButton(); }   // A-5：有挡的事件先跳过去，没有才结束回合
			})
		];
	GEngine->GameViewport->AddViewportWidgetContent(TurnBarRoot.ToSharedRef(), ZOrderHud);

	// --- 回合横幅（R-9）：回合数一变放一次，不挡鼠标 --------------------------------
	TurnBannerRoot =
		SNew(SXWTurnBanner)
		.Turn_Lambda([WeakThis]()
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetCurrentTurn() : 0;
		})
		.SubText_Lambda([WeakThis]() { return WeakThis.IsValid() ? FText::FromString(WeakThis->TopBarData.EraTitle) : FText::GetEmpty(); });
	GEngine->GameViewport->AddViewportWidgetContent(TurnBannerRoot.ToSharedRef(), ZOrderToast - 1);

	// --- 神迹的低语（R-8）：发光的字浮在模型头顶上 30 厘米，跟着镜头走；淡入 1 秒、停 2.6 秒、淡出 1 秒 --------------------
	{
		auto WhisperAlpha = [WeakThis]() -> float
		{
			if (!WeakThis.IsValid()) { return 0.0f; }
			const float T = (float)(FPlatformTime::Seconds() - WeakThis->WhisperStart);
			return T < 0.0f || T > 4.6f ? 0.0f : FMath::Clamp(FMath::Min(T, 4.6f - T), 0.0f, 1.0f);
		};
		TSharedRef<SOverlay> Glow = SNew(SOverlay);
		static const FVector2f GlowOffsets[] = { FVector2f(-2.0f, 0.0f), FVector2f(2.0f, 0.0f), FVector2f(0.0f, -2.0f), FVector2f(0.0f, 2.0f), FVector2f(-1.5f, -1.5f), FVector2f(1.5f, 1.5f), FVector2f(-1.5f, 1.5f), FVector2f(1.5f, -1.5f) };
		for (const FVector2f& Off : GlowOffsets)   // Slate 的字影不带模糊：八个方向各叠一层淡青，近似网页的 text-shadow 0 0 14px
		{
			Glow->AddSlot().Padding(FMargin(FMath::Max(0.0f, Off.X), FMath::Max(0.0f, Off.Y), FMath::Max(0.0f, -Off.X), FMath::Max(0.0f, -Off.Y)))
			[
				SNew(STextBlock).Text_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->WhisperText : FText::GetEmpty(); })
				.Font(FXWStyle::Font(EXWFontSize::Display)).Justification(ETextJustify::Center)
				.ColorAndOpacity_Lambda([WhisperAlpha]() { return FSlateColor(FLinearColor(0.31f, 0.85f, 0.74f, 0.22f * WhisperAlpha())); })
			];
		}
		Glow->AddSlot()
		[
			SNew(STextBlock).Text_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->WhisperText : FText::GetEmpty(); })
			.Font(FXWStyle::Font(EXWFontSize::Display)).Justification(ETextJustify::Center)
			.ColorAndOpacity_Lambda([WhisperAlpha]() { return FSlateColor(FLinearColor::FromSRGBColor(FColor(0xE9, 0xFF, 0xF8)).CopyWithNewOpacity(WhisperAlpha())); })
		];
		WhisperRoot = SNew(SBox)
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.Visibility_Lambda([WhisperAlpha]() { return WhisperAlpha() > 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SBox)
				.WidthOverride(640.0f)
				.RenderTransform_Lambda([WeakThis]() -> TOptional<FSlateRenderTransform>
				{
					FVector2D Px;
					int32 SizeX = 0, SizeY = 0;
					if (!WeakThis.IsValid()) { return TOptional<FSlateRenderTransform>(); }
					WeakThis->GetViewportSize(SizeX, SizeY);
					if (SizeX <= 0 || !WeakThis->ProjectWorldLocationToScreen(WeakThis->WhisperAt + FVector(0.0, 0.0, 30.0), Px)) { return FSlateRenderTransform(FVector2f(-9999.0f, -9999.0f)); }
					const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
					return FSlateRenderTransform(FVector2f((float)Px.X / Dpi - 320.0f, (float)Px.Y / Dpi - 56.0f));
				})
				[
					Glow
				]
			];
		GEngine->GameViewport->AddViewportWidgetContent(WhisperRoot.ToSharedRef(), ZOrderHud + 1);
	}

	// --- 提示条：上方居中，平时隐藏 --------------------------------------------
	ToastRoot =
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.0f, 80.0f, 0.0f, 0.0f))   // 顶栏 R-9 起高 66
		.Visibility_Lambda([WeakThis]()
		{
			return (WeakThis.IsValid() && FPlatformTime::Seconds() < WeakThis->ToastUntil)
				? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
			.BorderBackgroundColor(XWColors::InkDeep)
			.Padding(FMargin(0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(3.0f)
					[
						SNew(SImage).Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
						.ColorAndOpacity_Lambda([WeakThis]() { return FSlateColor((WeakThis.IsValid() && WeakThis->bToastError) ? XWColors::Cinnabar : XWColors::Gold); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(20.0f, 12.0f, 28.0f, 12.0f))
				[
				SNew(STextBlock)
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.Text_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->ToastText : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([WeakThis]()
				{
					return FSlateColor((WeakThis.IsValid() && WeakThis->bToastError) ? XWColors::Rose : XWColors::Paper);
				})
				]
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(ToastRoot.ToSharedRef(), ZOrderToast);

	// --- 暂停菜单：建好但先不挂 ----------------------------------------------
	PauseMenuRoot =
		SAssignNew(PauseMenu, SXWPauseMenu)
		.TutorialGetter([WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M ? M->IsTutorialOn() : true; })
		.TutorialSetter([WeakThis](bool bOn) { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->SetTutorialOn(bOn); } })
		.CurrentLook_Lambda([WeakThis]()
		{
			const UWorld* World = WeakThis.IsValid() ? WeakThis->GetWorld() : nullptr;
			const UXWLookSubsystem* Looks = World ? World->GetSubsystem<UXWLookSubsystem>() : nullptr;
			return Looks ? Looks->GetCurrentLook() : EXWLook::Num;
		})
		.OnResume_Lambda([WeakThis]()
		{
			if (WeakThis.IsValid()) { WeakThis->ClosePauseMenu(); }
		})
		.CurrentTurn_Lambda([WeakThis]()
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetCurrentTurn() : 0;
		})
		.OnSelectLook_Lambda([WeakThis](EXWLook Look)
		{
			// 记进这一局的配置：之后存档带上切换后的观感
			if (AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr)
			{
				Mode->SetRunningLook(Look);
			}
		})
		.OnSaveGame_Lambda([WeakThis](const FString& ExistingPath, const FString& Name)
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (Mode && Mode->IsModelThinking())   // 大模型这回合还没下完，不让存（AI g2）
			{
				WeakThis->ShowToast(XWText::Get(TEXT("Demo.SaveWhileThinking")), true);
				return false;
			}
			if (Mode && Mode->IsYogStartPending())   // 开局没做完，不让存（A-4a）
			{
				WeakThis->ShowToast(XWText::Get(TEXT("Demo.SaveBeforeStart")), true);
				return false;
			}
			const bool bOk = Mode && Mode->SaveManual(ExistingPath, Name);
			if (bOk)
			{
				WeakThis->ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.Saved")), TEXT("Name"), FText::FromString(Name)));
			}
			return bOk;
		})
		.OnLoadSave_Lambda([WeakThis](const FString& SavePath)
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (!Mode)
			{
				return;
			}
			// ⭐ 不重新加载关卡，直接替换当前这一局（同 F9）；失败时菜单不关，当前这一局不受影响
			if (Mode->LoadGameFrom(SavePath))
			{
				WeakThis->ClosePauseMenu();
				WeakThis->ShowToast(XWText::Get(TEXT("Demo.Loaded")));
			}
			else
			{
				WeakThis->ShowToast(XWText::Get(TEXT("Demo.LoadFailedInGame")), true);
			}
		})
		.OnReturnToFrontEnd_Lambda([WeakThis]()
		{
			if (AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr)
			{
				Mode->ReturnToFrontEnd();
			}
		})
		.OnQuit_Lambda([WeakThis]()
		{
			if (WeakThis.IsValid())
			{
				UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false);
			}
		});

	// --- 网页界面层（L9a-1）：整层透明叠在 Slate 界面之上、布告与暂停菜单之下；面板逐块从 Slate 搬过来（L9a-2 起） ---
	if (CVarXWWebLayer.GetValueOnGameThread() != 0)
	{
		FXWWebUIHooks Hooks;
		Hooks.GetWorld = [WeakThis]() -> const FXWWorld*
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetSimWorld() : nullptr;
		};
		Hooks.GetCiv = [Hooks]() -> FCivilizationHandle
		{
			const FXWWorld* W = Hooks.GetWorld();
			return W ? XWYogStart::FindYogCivilization(*W) : FCivilizationHandle();
		};
		Hooks.Issue = [WeakThis](const FXWCommand& Command) -> FCommandResult
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
			const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
			if (!Civ.IsSet()) { return FCommandResult(); }
			const FCommandResult Result = Mode->IssuePlayerCommand(Command, Civ);
			// 网页面板自己显示结果；Slate 那边照旧刷新（顶栏的精力、政令面板）
			WeakThis->TopBarAt = -1.0;
			WeakThis->RefreshPolicyPanel(true);
			return Result;
		};
		Hooks.Action = [WeakThis](const FString& Name, const FString& Arg) { if (WeakThis.IsValid()) { WeakThis->HandleWebAction(Name, Arg); } };
		WebUI = MakeShared<FXWWebUI>(MoveTemp(Hooks));
		WebUI->SetLocalTopic(TEXT("hud"), [WeakThis]() -> TSharedPtr<FJsonObject> { return WeakThis.IsValid() ? WeakThis->BuildWebHud() : nullptr; });
		WebUI->SetLocalTopic(TEXT("person"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 人物卡与人物页（L9a-6）
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (!W) { return nullptr; }
			WeakThis->RefreshPersonPanel(false);
			return XWWebPersonTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->GetWebPerson(), WeakThis->PersonPanelData);
		});
		WebUI->SetLocalTopic(TEXT("city"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 城市面板（L9a-7）：选中的城
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (!W) { return nullptr; }
			WeakThis->RefreshCityPanel(false);
			return XWWebCityTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->CityPanelData);
		});
		WebUI->SetLocalTopic(TEXT("regime"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 体制与朝廷页（L9a-8）：换人的选择在控制器
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			return W ? XWWebRegimeTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->PolicySel) : nullptr;
		});
		WebUI->SetLocalTopic(TEXT("diplo"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 外交页（L9a-9）：看哪一国在控制器
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (!W) { return nullptr; }
			WeakThis->RefreshDiploPanel(false);
			return XWWebDiploTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->DiploCiv, WeakThis->DiploData);
		});
		WebUI->SetLocalTopic(TEXT("stars"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 三维星位图（L9c 界面统一更新 U7）：页开着才给星
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (!W) { return nullptr; }
			const bool bOpen = WeakThis->WebPage == TEXT("stars");
			if (bOpen) { WeakThis->RefreshStarChart(false); }
			return XWWebStarsTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->StarChartData, bOpen);
		});
		WebUI->SetLocalTopic(TEXT("market"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 集市页（L9c 界面统一更新 U6）：挑的买家在控制器；页开着才列货
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			return W ? XWWebMarketTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->MarketBuyer, WeakThis->WebPage == TEXT("market")) : nullptr;
		});
		WebUI->SetLocalTopic(TEXT("deal"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 谈判桌（L9a-9 补）：桌上的状态在控制器
		{
			if (!WeakThis.IsValid()) { return nullptr; }
			if (WeakThis->bDealOpen) { WeakThis->RefreshDealTable(false); }
			return XWWebDealTopic::Build(WeakThis->DealData, WeakThis->bDealOpen);
		});
		WebUI->SetLocalTopic(TEXT("story"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 剧情页（L9a-13，用户定 C1 乙全屏）：当前这一页
		{
			if (WeakThis.IsValid() && WeakThis->bStoryOpen && WeakThis->WebStory.IsValid()) { return WeakThis->WebStory; }
			const TSharedRef<FJsonObject> Off = MakeShared<FJsonObject>();
			Off->SetBoolField(TEXT("valid"), false);
			return Off;
		}, true);   // 开场剧情在犹格文明建起来之前（L9a-15 补）
		WebUI->SetLocalTopic(TEXT("log"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 日志页（L9a-13）：开着才拼，布告记录在游戏模式手里
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() && WeakThis->WebPage == TEXT("log") ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (W) { return XWWebLogTopic::Build(*W, M->GetNoticeLog()); }
			const TSharedRef<FJsonObject> Off = MakeShared<FJsonObject>();
			Off->SetBoolField(TEXT("valid"), false);
			return Off;
		});
		WebUI->SetLocalTopic(TEXT("tile"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 「看这一格」小卡（L9a-14 补，用户定 1 甲）
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() && WeakThis->LookTile != INDEX_NONE ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (W) { return XWWebTileTopic::Build(*W, XWYogStart::FindYogCivilization(*W), WeakThis->LookTile, WeakThis->LookAt); }
			const TSharedRef<FJsonObject> Off = MakeShared<FJsonObject>();
			Off->SetBoolField(TEXT("valid"), false);
			return Off;
		});
		WebUI->SetLocalTopic(TEXT("ending"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 结局（L9a-13，用户定 C3）：本朝史 → 结束画面
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (W) { return XWWebEndingTopic::Build(*W, WeakThis->GameOverData, WeakThis->bGameOverOpen, WeakThis->bStoryOpen, WeakThis->GameOverSerial); }
			const TSharedRef<FJsonObject> Off = MakeShared<FJsonObject>();
			Off->SetBoolField(TEXT("valid"), false);
			return Off;
		});
		RegisterShellWebTopics();   // 晋升、打造、选首都、选人卡（L9a-15）
		WebUI->Start(ZOrderWebLayer);
	}

	// --- 地图心声气泡（L9a-2）：地图标记之上、Slate 界面之下；跟着镜头每帧挪 ---
	VoiceRoot = SAssignNew(VoiceBubbles, SXWVoiceBubbles)
		.RendererGetter([WeakThis]() -> const AXWMapRenderer*
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetMapRenderer() : nullptr;
		})
		.WorldGetter([WeakThis]() -> const FXWWorld*
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			return Mode ? Mode->GetSimWorld() : nullptr;
		})
		.CivGetter([WeakThis]() -> FCivilizationHandle
		{
			const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = Mode ? Mode->GetSimWorld() : nullptr;
			return W ? XWYogStart::FindYogCivilization(*W) : FCivilizationHandle();
		})
		.OnPick([WeakThis](FPersonHandle Person) { if (WeakThis.IsValid()) { WeakThis->SelectPerson(Person); } });
	GEngine->GameViewport->AddViewportWidgetContent(VoiceRoot.ToSharedRef(), ZOrderVoiceBubbles);
	bVoiceWasOn = false;
	VoiceBurstTurn = -1;

	// 搭界面之前排着的剧情（主菜单读档）现在出；换语言重搭时网页层是新的，也重出一遍
	if (StoryQueue.Num() > 0) { ShowStoryPage(false); }
	else if (AdvisorQueue.Num() > 0 && !AdvisorRoot.IsValid()) { ShowStoryPage(true); }

	BuiltTextRevision = XWText::GetRevision();
}

void AXWDemoPlayerController::RemoveGameHud()
{
	if (WebUI.IsValid()) { WebUI->Shutdown(); WebUI.Reset(); }
	WebPage.Empty();
	RemoveWidget(VoiceRoot);
	VoiceBubbles.Reset();
	RemoveWidget(YieldLayerRoot);
	RemoveWidget(ResourceLayerRoot);
	RemoveWidget(HighlightLayerRoot);
	RemoveWidget(MapBannerRoot);
	RemoveWidget(MapLabelRoot);
	RemoveWidget(BattleNoteRoot);
	RemoveWidget(PersonPanelRoot);
	RemoveWidget(CityPanelRoot);
	RemoveWidget(PlacePromptRoot);
	RemoveWidget(TopBarRoot);
	RemoveWidget(LeaderBarRoot);
	RemoveWidget(NotifyRoot);
	RemoveWidget(ViewpointBarRoot);
	RemoveWidget(TurnBarRoot);
	RemoveWidget(CourtNavRoot);
	RemoveWidget(TurnBannerRoot);
	RemoveWidget(WhisperRoot);
	RemoveWidget(ToastRoot);
	YieldLayer.Reset();
	ResourceLayer.Reset();
	if (bPauseMenuOpen)
	{
		RemoveWidget(PauseMenuRoot);
		bPauseMenuOpen = false;
	}
	PauseMenuRoot.Reset();
	PauseMenu.Reset();
}

void AXWDemoPlayerController::RebuildForLanguage()
{
	const bool bPause = bPauseMenuOpen;
	const bool bSettings = bPause && PauseMenu.IsValid() && PauseMenu->IsOnSettingsPage();
	// 按需打开的面板直接关掉（重开时用新语言）；布告、剧情、失败画面不动
	ClosePromote();
	CloseCraft();
	CloseTrial();
	CloseStarChart();
	CloseOraclePanel();
	ClosePolicyPanel();
	CloseDealTable();
	CloseDiploPanel();
	RemoveGameHud();
	BuildGameHud();
	RefreshPersonPanel(true);
	RefreshCityPanel(true);
	if (bPause)
	{
		OpenPauseMenu();
		if (bSettings && PauseMenu.IsValid()) { PauseMenu->ShowSettingsPage(); }
	}
}

void AXWDemoPlayerController::EnterGame()
{
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport || TurnBarRoot.IsValid())
	{
		return;
	}

	bInSetup = false;
	RemoveWidget(WizardRoot);
	WebWizard.Reset();   // 开局向导的网页层拆掉，局内界面另建一层（L9a-15）
	if (WebUI.IsValid()) { WebUI->Shutdown(); WebUI.Reset(); }

	BuildGameHud();

	SetCameraLocked(false);
	SetGameInputMode();

	// --- ⭐⭐ 开局剧本（NB.1）---------------------------------------------
	//
	// ⚠️⚠️ 必须判**是不是真开局** —— ⭐ `EnterGame()` 读档进来也会调
	//    （`XWDemoGameMode.cpp` 的 `BeginPlay` 读档分支），
	//    ⚠️ 不分辨的话**每次读档都会把屏障那条重弹一遍**。
	//
	// 播什么在剧情表里：触发点「开局」上的剧情（开场、布告……），按表里的先后（A-3d）
	if (const AXWDemoGameMode* Mode = GetDemoMode())
	{
		if (Mode->IsFreshStart())
		{
			PlayTriggerStories(TEXT("GameStart"));
		}
	}
}

// ---------------------------------------------------------------------------
// 鼠标选格（玩家介入 A-4b）
// ---------------------------------------------------------------------------

int32 AXWDemoPlayerController::PickTileAtScreen(const FVector2D& ScreenPx) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
	FVector Origin, Direction;
	if (!Renderer || !DeprojectScreenPositionToWorld(ScreenPx.X, ScreenPx.Y, Origin, Direction)) { return INDEX_NONE; }
	return Renderer->PickTile(Origin, Direction);
}

bool AXWDemoPlayerController::IsCursorOverMap() const
{
	return FSlateApplication::IsInitialized() && IsScreenPointOverMap(FSlateApplication::Get().GetCursorPos());
}

bool AXWDemoPlayerController::IsScreenPointOverMap(const FVector2D& AbsolutePos) const
{
	if (!FSlateApplication::IsInitialized()) { return false; }
	FSlateApplication& App = FSlateApplication::Get();
	const FWidgetPath Path = App.LocateWindowUnderMouse(AbsolutePos, App.GetInteractiveTopLevelWindows(), /*bIgnoreEnabledStatus*/ true);
	if (!Path.IsValid() || !GEngine || !GEngine->GameViewport) { return false; }
	// 最里面一层接鼠标的控件就是游戏视口本身 = 鼠标在地图上；视口里任何接鼠标的界面（面板、按钮，或忘了设穿透的整屏层）盖着 = 不在
	const TSharedPtr<SViewport> Viewport = GEngine->GameViewport->GetGameViewportWidget();
	return Viewport.IsValid() && Path.GetLastWidget() == Viewport.ToSharedRef();
}

int32 AXWDemoPlayerController::SimulatePointer(const FVector2D& ScreenPx, bool bClick)
{
	if (!MapHighlights.IsValid()) { return INDEX_NONE; }
	const int32 Tile = PickTileAtScreen(ScreenPx);
	MapHighlights->Hover = Tile;
	float MouseX = 0.0f, MouseY = 0.0f;
	GetMousePosition(MouseX, MouseY);
	bSimulatedPointer = true;
	SimulatedFromMouse = FVector2D(MouseX, MouseY);
	SimulatedCardAnchor = ScreenPx;
	if (bClick)
	{
		MapHighlights->Selected = Tile;
		if (Tile != INDEX_NONE) { OnTileClicked.Broadcast(Tile); }
	}
	return Tile;
}

FString AXWDemoPlayerController::DescribePointerAt(const FVector2D* ViewportPx) const
{
	FString Out = FString::Printf(TEXT("Pick-blocking switches: notice %d / story %d / menu %d / capital card %d / picker %d / right button held %d / mouse shown %d | choosing capital %d"),
		bNoticeOpen, bStoryOpen, bPauseMenuOpen, bCapitalConfirmOpen, bChildPickOpen, IsInputKeyDown(EKeys::RightMouseButton), (bool)bShowMouseCursor, bCapitalPicking);
	if (!FSlateApplication::IsInitialized()) { return Out; }
	FSlateApplication& App = FSlateApplication::Get();
	FVector2D Abs = App.GetCursorPos();
	if (ViewportPx && GEngine && GEngine->GameViewport)
	{
		if (const TSharedPtr<SViewport> Viewport = GEngine->GameViewport->GetGameViewportWidget())
		{
			Abs = FVector2D(Viewport->GetTickSpaceGeometry().LocalToAbsolute(FVector2f(*ViewportPx)));
		}
	}
	const FWidgetPath Path = App.LocateWindowUnderMouse(Abs, App.GetInteractiveTopLevelWindows(), /*bIgnoreEnabledStatus*/ true);
	TArray<FString> Types;
	for (int32 I = 0; I < Path.Widgets.Num(); ++I) { Types.Add(Path.Widgets[I].Widget->GetType().ToString()); }
	Out += FString::Printf(TEXT("\n  point (%.0f, %.0f): %s\n  counts as on the map: %s"), Abs.X, Abs.Y,
		Types.Num() > 0 ? *FString::Join(Types, TEXT(" > ")) : TEXT("(no widget)"), IsScreenPointOverMap(Abs) ? TEXT("yes") : TEXT("no"));
	return Out;
}

void AXWDemoPlayerController::UpdateMapPointer()
{
	if (!MapHighlights.IsValid()) { return; }
	const int32 Before = MapHighlights->Hover;
	// 弹窗、剧情、菜单开着，转镜头（右键）时，或鼠标在界面面板上：不拾取
	float MouseX = 0.0f, MouseY = 0.0f;
	if (bSimulatedPointer)   // 开发命令设的悬停：真鼠标没动就留着
	{
		float NowX = 0.0f, NowY = 0.0f;
		GetMousePosition(NowX, NowY);
		if (FVector2D(NowX, NowY).Equals(SimulatedFromMouse, 1.0)) { return; }
		bSimulatedPointer = false;
	}
	const bool bBlocked = bNoticeOpen || bStoryOpen || bPauseMenuOpen || bCapitalConfirmOpen || bChildPickOpen || bStarChartOpen || bOracleOpen || bPolicyOpen || bDiploOpen || bDealOpen || bBargainOpen || bPromoteOpen || bTrialOpen || bCraftOpen || IsInputKeyDown(EKeys::RightMouseButton) || !bShowMouseCursor;
	if (bBlocked || !GetMousePosition(MouseX, MouseY) || !IsCursorOverMap())
	{
		MapHighlights->Hover = INDEX_NONE;
		// 左键穿过界面落到了视口上，却没算在地图上（点在面板空白处也会这样）：整屏控件忘了设穿透时靠这行查
		if (!bBlocked && WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			UE_LOG(LogTemp, Log, TEXT("[XW.Tile] Left click landed on the viewport but not on the map: %s"), *DescribePointerAt(nullptr));
		}
	}
	else
	{
		MapHighlights->Hover = PickTileAtScreen(FVector2D(MouseX, MouseY));
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton))   // 左键：选中这一格并广播；点到地图外清掉选中
		{
			MapHighlights->Selected = MapHighlights->Hover;
			if (MapHighlights->Hover != INDEX_NONE) { OnTileClicked.Broadcast(MapHighlights->Hover); }
			if (Lens == EXWLens::Posts && MapHighlights->Hover != INDEX_NONE)   // 岗位透镜：点一格开小卡，挑人、锁岗（L9c 神授）
			{
				float MX = 0.0f, MY = 0.0f;
				GetMousePosition(MX, MY);
				int32 VX = 0, VY = 0;
				GetViewportSize(VX, VY);
				const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::Max(1, VX), FMath::Max(1, VY))));
				PickMapMenuItem(TEXT("Look"), MapHighlights->Hover, FVector2f(MX / Dpi, MY / Dpi));
			}
		}
	}
	if (bLogHoverTile && MapHighlights->Hover != Before)
	{
		UE_LOG(LogTemp, Display, TEXT("[XW.Tile] Under cursor: %d"), MapHighlights->Hover);
	}
}

// ---------------------------------------------------------------------------
// 选首都（玩家介入 A-4c）
// ---------------------------------------------------------------------------

namespace
{
	/** 开拓者透镜分 5 档：暗红 → 橙 → 黄 → 浅绿 → 绿（用户 2026-10-09 定甲），半透明 */
	const FLinearColor CapitalBands[5] =
	{
		FLinearColor::FromSRGBColor(FColor(0x8B, 0x2A, 0x1E, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0xD0, 0x7A, 0x2A, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0xE0, 0xC0, 0x40, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0x9B, 0xCF, 0x5A, 0x70)),
		FLinearColor::FromSRGBColor(FColor(0x3F, 0xA3, 0x4D, 0x78)),
	};
}

FXWTileInfo AXWDemoPlayerController::DescribeTileForCapital(int32 Tile) const
{
	FXWTileInfo Info;
	Info.Tile = Tile;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !World->GetGrid().IsValidIndex(Tile)) { return Info; }
	const FTile& T = World->GetMap().GetTile(Tile);
	TArray<FString> Terrain = { GetTerrainName(T.Terrain), GetElevationName(T.Elevation) };
	if (T.Feature != EFeatureType::None) { Terrain.Add(GetFeatureName(T.Feature)); }
	Info.Terrain = FString::Join(Terrain, TEXT(" · "));
	static const FCivilizationProgress NoProgress;   // 还没有文明：要研究才看得见的资源当作没有
	Info.Yields = XWData::FormatYields(FYieldTable::GetPlaceholder().ComputeTileYields(World->GetMap(), Tile, &NoProgress));
	if (T.Resource.IsValid())
	{
		const FResourceDefinition* Def = XWResources::Find(T.Resource);
		if (Def && XWResources::IsVisibleTo(*Def, &NoProgress)) { Info.Resource = Def->DisplayName; }
	}
	TArray<FString> Water;
	if (FCityRegistry::HasFreshWaterAt(Tile, World->GetMap(), World->GetGrid())) { Water.Add(XWText::Str(TEXT("Demo.FreshWater"))); }
	if (FCityRegistry::IsCoastalAt(Tile, World->GetMap(), World->GetGrid())) { Water.Add(XWText::Str(TEXT("Demo.Coastal"))); }
	Info.Water = FString::Join(Water, *XWText::Str(TEXT("Common.ListSep")));
	Info.WhyNot = XWYogStart::WhyNotSite(*World, Tile);
	if (Info.WhyNot.IsEmpty()) { Info.Score = XWCivBirth::ScoreCitySite(Tile, *World); }
	Info.Rank = CapitalSites.IndexOfByKey(Tile) + 1;
	return Info;
}

void AXWDemoPlayerController::FocusCameraOnTile(int32 Tile)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const AXWMapRenderer* Renderer = Mode ? Mode->GetMapRenderer() : nullptr;
	AXWMapCameraPawn* Camera = Cast<AXWMapCameraPawn>(GetPawn());
	if (!Renderer || !Camera || Tile == INDEX_NONE) { return; }
	Camera->SetFocusLocation(Renderer->GetTileWorldLocation(Tile, Renderer->GetLastMapWidth(), Renderer->GetLastMapHeight()));
}

void AXWDemoPlayerController::FocusNextCapitalSite()
{
	if (CapitalSites.Num() == 0) { return; }
	CapitalSiteCursor = CapitalSiteCursor % CapitalSites.Num();
	FocusCameraOnTile(CapitalSites[CapitalSiteCursor]);
	++CapitalSiteCursor;
}

void AXWDemoPlayerController::BeginCapitalPick()
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !MapHighlights.IsValid() || !GEngine || !GEngine->GameViewport) { return; }
	bCapitalPicking = true;

	// 透镜：能建首都的格按城址分分 5 档（按名次五等分），不能建的不上色
	struct FScored { int32 Tile; float Score; };
	TArray<FScored> Scored;
	const int32 Count = World->GetGrid().GetTileCount();
	for (int32 Tile = 0; Tile < Count; ++Tile)
	{
		if (XWYogStart::WhyNotSite(*World, Tile).IsEmpty()) { Scored.Add({ Tile, XWCivBirth::ScoreCitySite(Tile, *World) }); }
	}
	Scored.Sort([](const FScored& A, const FScored& B) { return A.Score != B.Score ? A.Score < B.Score : A.Tile < B.Tile; });
	MapHighlights->TileFills.Reset();
	for (int32 I = 0; I < Scored.Num(); ++I) { MapHighlights->TileFills.Add(Scored[I].Tile, CapitalBands[FMath::Min(4, I * 5 / FMath::Max(1, Scored.Num()))]); }

	// 推荐城址：金色描边 + 名次
	XWYogStart::RecommendSites(*World, World->YogStartParams.RecommendedSites, CapitalSites);
	MapHighlights->Markers.Reset();
	for (int32 I = 0; I < CapitalSites.Num(); ++I)
	{
		FXWHighlightMarker& M = MapHighlights->Markers.AddDefaulted_GetRef();
		M.Tile = CapitalSites[I];
		M.Label = FString::FromInt(I + 1);
		M.Color = XWHighlightColors::Selected;
	}
	CapitalSiteCursor = 0;
	FocusNextCapitalSite();   // 镜头先对到第 1 处

	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	if (!WebUI.IsValid())   // 网页层在时左上的说明与「下一个推荐」是网页画的（话题 capital，L9a-15）
	{
		CapitalBannerRoot = SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.0f, 96.0f, 0.0f, 0.0f))   // 让出顶上提示条的位置
			[
				SNew(SXWCapitalBanner)
				.NextText_Lambda([WeakThis]()
				{
					const int32 Total = WeakThis.IsValid() ? WeakThis->CapitalSites.Num() : 0;
					const int32 Next = WeakThis.IsValid() && Total > 0 ? WeakThis->CapitalSiteCursor % Total + 1 : 0;
					return FText::FormatNamed(XWText::Get(TEXT("Demo.CapitalNext")), TEXT("Index"), Next, TEXT("Total"), Total);
				})
				.OnNext_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->FocusNextCapitalSite(); } })
			];
		GEngine->GameViewport->AddViewportWidgetContent(CapitalBannerRoot.ToSharedRef(), ZOrderCapitalBanner);
	}

	// 悬停卡片：跟着鼠标（位置每帧在 TickCapitalPick 里摆）
	CapitalCardRoot = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SAssignNew(CapitalCard, SXWTileInfoCard)
			.InfoGetter([WeakThis]() -> const FXWTileInfo*
			{
				return WeakThis.IsValid() && WeakThis->HoverInfo.Tile != INDEX_NONE ? &WeakThis->HoverInfo : nullptr;
			})
		];
	GEngine->GameViewport->AddViewportWidgetContent(CapitalCardRoot.ToSharedRef(), ZOrderCapitalBanner + 1);
	HoverInfo = FXWTileInfo();

	CapitalClickHandle = OnTileClicked.AddUObject(this, &AXWDemoPlayerController::OnCapitalTileClicked);
	PlayStory(TEXT("Advisor.PickCapital"));   // 犹格说一句（新手指引关着就不说）
	UE_LOG(LogTemp, Display, TEXT("[XW] Choose capital: %d buildable tiles, %d recommended"), Scored.Num(), CapitalSites.Num());
}

void AXWDemoPlayerController::EndCapitalPick()
{
	if (!bCapitalPicking) { return; }
	bCapitalPicking = false;
	CloseCapitalConfirm();
	OnTileClicked.Remove(CapitalClickHandle);
	if (MapHighlights.IsValid())
	{
		MapHighlights->TileFills.Reset();
		MapHighlights->Markers.Reset();
		MapHighlights->Selected = INDEX_NONE;
	}
	RemoveWidget(CapitalBannerRoot);
	RemoveWidget(CapitalCardRoot);
	CapitalCard.Reset();
	CapitalSites.Reset();
	ApplyLens();   // 透镜（E-1）
}

void AXWDemoPlayerController::OnCapitalTileClicked(int32 Tile)
{
	if (!bCapitalPicking || bCapitalConfirmOpen || !GEngine || !GEngine->GameViewport) { return; }
	ConfirmInfo = DescribeTileForCapital(Tile);
	if (!ConfirmInfo.WhyNot.IsEmpty())   // 不能建：提示原因，不弹卡，也不留选中
	{
		if (MapHighlights.IsValid()) { MapHighlights->Selected = INDEX_NONE; }
		ShowToast(FText::FromString(ConfirmInfo.WhyNot), true);
		return;
	}
	const AXWDemoGameMode* Mode = GetDemoMode();
	if (WebUI.IsValid())   // 网页确认卡（L9a-15）：摆在点的那一处，城名、建城、换一块回 capital.*
	{
		float MouseX = 0.0f, MouseY = 0.0f;
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		const FVector2D Px = bSimulatedPointer ? SimulatedCardAnchor : GetMousePosition(MouseX, MouseY) ? FVector2D(MouseX, MouseY) : FVector2D(SizeX * 0.5, SizeY * 0.5);
		WebCapitalAt = SizeX > 0 && SizeY > 0 ? FVector2D(Px.X / SizeX, Px.Y / SizeY) : FVector2D(0.5, 0.5);
		bCapitalConfirmOpen = true;
		SetCameraLocked(true);
		WebUI->RefreshSoon();
		return;
	}
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	CapitalConfirmRoot = SAssignNew(CapitalConfirm, SXWCapitalConfirm)
		.Info(ConfirmInfo)
		.DefaultName(Mode && Mode->GetSimWorld() ? XWYogStart::SuggestCityName(*Mode->GetSimWorld()) : FString())
		.OnConfirm_Lambda([WeakThis](const FString& Name)
		{
			if (!WeakThis.IsValid()) { return; }
			AXWDemoGameMode* M = WeakThis->GetDemoMode();
			const int32 At = WeakThis->ConfirmInfo.Tile;
			WeakThis->CloseCapitalConfirm();
			const EYogStartResult Result = M ? M->FoundYogCapital(At, Name) : EYogStartResult::NoCivilization;
			if (Result != EYogStartResult::Ok) { WeakThis->ShowToast(FText::FromString(GetYogStartResultName(Result)), true); }
		})
		.OnCancel_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseCapitalConfirm(); } });
	GEngine->GameViewport->AddViewportWidgetContent(CapitalConfirmRoot.ToSharedRef(), ZOrderCapitalConfirm);
	bCapitalConfirmOpen = true;
	SetCameraLocked(true);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(CapitalConfirm->GetFocusTarget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void AXWDemoPlayerController::CloseCapitalConfirm()
{
	if (!bCapitalConfirmOpen) { return; }
	bCapitalConfirmOpen = false;
	RemoveWidget(CapitalConfirmRoot);
	CapitalConfirm.Reset();
	if (MapHighlights.IsValid()) { MapHighlights->Selected = INDEX_NONE; }
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::ConfirmCapitalForDev(const FString& Name)
{
	if (!bCapitalConfirmOpen) { return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const int32 At = ConfirmInfo.Tile;
	const FString Use = Name.IsEmpty() && Mode && Mode->GetSimWorld() ? XWYogStart::SuggestCityName(*Mode->GetSimWorld()) : Name;
	CloseCapitalConfirm();
	const EYogStartResult Result = Mode ? Mode->FoundYogCapital(At, Use) : EYogStartResult::NoCivilization;
	if (Result != EYogStartResult::Ok) { ShowToast(FText::FromString(GetYogStartResultName(Result)), true); }
}

void AXWDemoPlayerController::TickCapitalPick()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const bool bNeed = Mode && Mode->GetYogStartStage() == AXWDemoGameMode::EYogStartStage::Capital;
	if (!bCapitalPicking)
	{
		if (bNeed && !bStoryOpen && !bNoticeOpen && StoryQueue.Num() == 0) { BeginCapitalPick(); }   // 开场播完再进
		return;
	}
	if (!bNeed) { EndCapitalPick(); return; }   // 建好了（或开发命令建的）

	// 悬停卡片：内容跟着悬停的格换，位置放在鼠标右下方（贴边就翻到另一侧）
	const int32 Hover = MapHighlights.IsValid() ? MapHighlights->Hover : INDEX_NONE;
	if (Hover != HoverInfo.Tile) { HoverInfo = Hover == INDEX_NONE ? FXWTileInfo() : DescribeTileForCapital(Hover); }
	if (!CapitalCard.IsValid()) { return; }
	float MouseX = 0.0f, MouseY = 0.0f;
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	FVector2D Anchor;
	if (bSimulatedPointer) { Anchor = SimulatedCardAnchor; }   // 开发命令模拟的鼠标：卡片跟着模拟的位置
	else if (GetMousePosition(MouseX, MouseY)) { Anchor = FVector2D(MouseX, MouseY); }
	else { Anchor = FVector2D(-1.0, -1.0); }
	if (Hover == INDEX_NONE || bCapitalConfirmOpen || SizeX <= 0 || Anchor.X < 0.0)
	{
		CapitalCard->SetVisibility(EVisibility::Collapsed);
		return;
	}
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
	const FVector2f Local(Anchor.X / Dpi, Anchor.Y / Dpi);
	const FVector2f View(SizeX / Dpi, SizeY / Dpi);
	const FVector2f CardSize(300.0f, 190.0f);
	FVector2f Pos = Local + FVector2f(22.0f, 22.0f);
	if (Pos.X + CardSize.X > View.X) { Pos.X = Local.X - 22.0f - CardSize.X; }
	if (Pos.Y + CardSize.Y > View.Y) { Pos.Y = Local.Y - 22.0f - CardSize.Y; }
	CapitalCard->SetRenderTransform(FSlateRenderTransform(Pos));
	CapitalCard->SetVisibility(EVisibility::HitTestInvisible);
}

// ---------------------------------------------------------------------------
// 亚当孕育第一人（玩家介入 A-4d）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::TickChildPick()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	if (const FXWWorld* AdamWorld = Mode ? Mode->GetSimWorld() : nullptr)   // 孕育机会变多了：亚当说一句（C-4）
	{
		if (AdamWorld == LastAdamWorld && AdamWorld->AdamOffers > LastAdamOffers && AdamWorld->AdamChildrenBorn > 0) { PlayStory(TEXT("Adam.NewEra")); }
		LastAdamOffers = AdamWorld->AdamOffers;
		LastAdamWorld = AdamWorld;
	}
	const bool bNeed = Mode && Mode->GetYogStartStage() == AXWDemoGameMode::EYogStartStage::Child;
	if (!bNeed)
	{
		if (bChildPickOpen && !bLaterChildPick) { CloseChildPicker(); }   // 开发命令生过了 / 读档（开局之后的孕育不收，C-4）
		bAdamSpoke = false;
		return;
	}
	if (bChildPickOpen || bStoryOpen || bNoticeOpen || StoryQueue.Num() > 0) { return; }   // 等布告、亚当的话播完
	if (!bAdamSpoke)
	{
		bAdamSpoke = true;
		PlayStory(TEXT("Adam.FirstPerson"));   // 亚当说一段（剧情表）；播完下一帧再弹选人卡
		return;
	}
	OpenChildPicker();
}

void AXWDemoPlayerController::OpenChildPicker(bool bLater)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !GEngine || !GEngine->GameViewport || bChildPickOpen) { return; }
	if (bLater && World->AdamOffers <= 0) { ShowToast(XWText::Get(TEXT("Demo.NoAdamOffer")), true); return; }

	// 候选（按地图种子定，永远是这几个）；百分位和普通人比（Default 模板）
	TArray<FPerson> People;
	XWYogStart::RollChildren(*World, People);
	const FPersonTemplate& Ordinary = XWPersonTemplates::GetDefault();
	TArray<FXWChildCandidate> Candidates;
	for (const FPerson& P : People)
	{
		FXWChildCandidate& C = Candidates.AddDefaulted_GetRef();
		C.Name = P.Name;
		C.Gender = GetGenderName(P.Gender);
		C.Age = P.Age;
		C.ReasonCapacity = P.ReasonCapacity;
		C.ReasonPercentile = Ordinary.ReasonCapacity.GetPercentile(P.ReasonCapacity);
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			C.AttributeNames.Add(GetAttributeName((EAttribute)A));
			C.Growth.Add(P.Attributes.Growth[A]);
			C.GrowthPercentile.Add(Ordinary.AttributeGrowth.GetPercentile(P.Attributes.Growth[A]));
		}
	}
	if (Candidates.Num() == 0) { return; }

	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	bLaterChildPick = bLater;
	if (WebUI.IsValid())   // 网页选人卡（L9a-15）：候选给话题 child，选了回 child.confirm
	{
		WebChildCandidates = MoveTemp(Candidates);
		WebChildPick = -1;
		bChildPickOpen = true;
		SetCameraLocked(true);
		WebUI->RefreshSoon();
		return;
	}
	FSimpleDelegate Cancel;
	if (bLater) { Cancel.BindLambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseChildPicker(); } }); }   // 以后再说（C-4）
	ChildPickerRoot = SAssignNew(ChildPicker, SXWAdamChildPicker)
		.Candidates(Candidates)
		.OnConfirm_Lambda([WeakThis](int32 Index, const FString& Name) { if (WeakThis.IsValid()) { WeakThis->OnChildConfirmed(Index, Name); } })
		.OnCancel(Cancel);
	GEngine->GameViewport->AddViewportWidgetContent(ChildPickerRoot.ToSharedRef(), ZOrderChildPicker);
	bChildPickOpen = true;
	SetCameraLocked(true);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(ChildPicker->GetFocusTarget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void AXWDemoPlayerController::CloseChildPicker()
{
	if (!bChildPickOpen) { return; }
	bChildPickOpen = false;
	bLaterChildPick = false;
	RemoveWidget(ChildPickerRoot);
	ChildPicker.Reset();
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::OnChildConfirmed(int32 Index, const FString& Name)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	if (!Mode) { return; }
	FPersonHandle Born;
	const EYogStartResult Result = Mode->BirthAdamChild(Index, Name, &Born);
	if (Result != EYogStartResult::Ok)
	{
		ShowToast(FText::FromString(GetYogStartResultName(Result)), true);
		return;
	}
	CloseChildPicker();
	// 镜头对到刚生下的那个人（进了城就对城）
	if (const FXWWorld* World = Mode->GetSimWorld())
	{
		const FPerson* P = World->GetEntities().FindPerson(Born);
		if (P && P->IsOnMap()) { FocusCameraOnTile(P->TileIndex); }
		else if (const FCity* City = World->GetCities().Find(World->GetCities().GetCityOf(Born))) { FocusCameraOnTile(City->CenterTile); }
	}
}

bool AXWDemoPlayerController::PickChildForDev(int32 Index)
{
	if (bChildPickOpen && WebUI.IsValid() && WebChildCandidates.IsValidIndex(Index)) { WebChildPick = Index; WebUI->RefreshSoon(); return true; }   // 网页选人卡跟着换（L9a-15）
	if (!bChildPickOpen || !ChildPicker.IsValid()) { return false; }
	ChildPicker->Select(Index);
	return true;
}

bool AXWDemoPlayerController::ConfirmChildForDev(const FString& Name)
{
	if (bChildPickOpen && WebUI.IsValid())   // 网页选人卡（L9a-15）：没挑过就是第一个，没给名字就用他自己的
	{
		const int32 Index = WebChildCandidates.IsValidIndex(WebChildPick) ? WebChildPick : 0;
		if (!WebChildCandidates.IsValidIndex(Index)) { return false; }
		OnChildConfirmed(Index, Name.IsEmpty() ? WebChildCandidates[Index].Name : Name.Left(SXWAdamChildPicker::MaxNameLength));
		return true;
	}
	if (!bChildPickOpen || !ChildPicker.IsValid()) { return false; }
	ChildPicker->Confirm(Name);
	return true;
}

// ---------------------------------------------------------------------------
// 事件队列（玩家介入 A-5）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::CollectPlayerEvents(TArray<FPlayerEvent>& Out) const
{
	Out.Reset();
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	// 开局两步在表现层
	if (Mode->GetYogStartStage() == AXWDemoGameMode::EYogStartStage::Capital) { Out.Add(XWPlayerEvents::Make(TEXT("YogCapital"), FString())); }
	if (Mode->GetYogStartStage() == AXWDemoGameMode::EYogStartStage::Child) { Out.Add(XWPlayerEvents::Make(TEXT("AdamChild"), FString())); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	if (Yog.IsSet())
	{
		TArray<FPlayerEvent> FromWorld;
		XWPlayerEvents::Collect(*World, Yog, FromWorld);
		Out.Append(FromWorld);
	}
	Out.StableSort([](const FPlayerEvent& A, const FPlayerEvent& B) { return A.bBlocking && !B.bBlocking; });
}

FText AXWDemoPlayerController::GetTurnButtonText() const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	if (!Mode) { return FText::GetEmpty(); }
	if (Mode->IsModelThinking()) { return XWText::Get(TEXT("Demo.OthersActing")); }   // 等别的文明（大模型还在答）
	const double Now = FPlatformTime::Seconds();
	if (CachedEventsAt < 0.0 || Now - CachedEventsAt > 0.25)   // 每帧都算太贵（要观察每个人），隔一会儿算一次
	{
		CollectPlayerEvents(CachedEvents);
		CachedEventsAt = Now;
	}
	int32 Blocking = 0;
	for (const FPlayerEvent& E : CachedEvents) { Blocking += E.bBlocking ? 1 : 0; }
	if (Blocking > 0) { return FText::FormatNamed(XWText::Get(TEXT("Demo.NextEvent")), TEXT("Count"), Blocking); }
	return XWText::Get(TEXT("Demo.EndTurn"));
}

void AXWDemoPlayerController::GoToEvent(const FPlayerEvent& Event)
{
	if (Event.Tile != INDEX_NONE) { FocusCameraOnTile(Event.Tile); }
	if (Event.Kind == TEXT("Story")) { ShowAwaitingStories(); }                         // 剧情：再弹出来
	else if ((Event.Kind == TEXT("BattleTurn") || Event.Kind == TEXT("Idle") || Event.Kind == TEXT("Downed")) && Event.Person.IsSet()) { SelectPerson(Event.Person); }   // 轮到出手（A-6b）、有人没命令（A-7c）、自己人倒下（B-d）：选中他
	else if (Event.Kind == TEXT("AdamOffer")) { OpenChildPicker(true); }   // 亚当还能孕育：弹选人卡（C-4）
	else if (Event.Kind == TEXT("Starving") && Event.City.IsSet()) { CityTabRequest = 2; ++CityTabSerial; SelectCity(Event.City); }   // 饿肚子：打开「人」页选谁（B-d）
	else if (Event.Kind == TEXT("Research")) { OpenStarChart(3); }   // 研究空了：打开星位图（A-9b）
	else if (Event.Kind == TEXT("Method")) { OpenPolicyPanel(1); }   // 方略与教义可选：打开那一页（5c）
	else if (Event.Kind == TEXT("Promote") && Event.Person.IsSet()) { SelectPerson(Event.Person); OpenPromote(Event.Person); }   // 能晋升：选中他、打开晋升弹窗（E-6b）
	else if (Event.Kind == TEXT("Memorials")) { OpenPolicyPanel(3); }   // 急奏：打开政令面板「奏章」页（第一版落地 L3c；别国的交易、议和改成外交来书）
	else if (Event.Kind == TEXT("Production") && Event.City.IsSet()) { CityTabRequest = 0; ++CityTabSerial; SelectCity(Event.City); }   // 生产队列空了：选中那座城、打开「产出」页（A-8a）
	else if ((Event.Kind == TEXT("BattleTurnCity") || Event.Kind == TEXT("FaithUnrest")) && Event.City.IsSet()) { CityTabRequest = 3; ++CityTabSerial; SelectCity(Event.City); }   // 城轮到出手、信仰动荡：打开「城防」页（A-8e）
	else if (Event.Kind == TEXT("YogCapital") && bCapitalPicking) { FocusNextCapitalSite(); }   // 选首都：镜头对到推荐城址
	ShowToast(FText::FromString(Event.Text));
}

void AXWDemoPlayerController::OpenCityTabForDev(int32 Tab)
{
	CityTabRequest = Tab;
	++CityTabSerial;
	if (!MapLabels.IsValid() || !MapLabels->SelectedCity.IsSet())
	{
		const AXWDemoGameMode* Mode = GetDemoMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		const FCityHandle Capital = World ? World->GetCities().GetCapitalOf(XWYogStart::FindYogCivilization(*World)) : FCityHandle();
		if (Capital.IsSet()) { SelectCity(Capital); }
	}
	RefreshCityPanel(true);
}

void AXWDemoPlayerController::PutOffEvent(const FString& PutOffKey)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	FXWCommand C;
	C.Verb = ECommandVerb::PutOff;
	C.Issuer = World->GetKingOf(Civ);
	C.Id = FName(*PutOffKey);
	const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
	ShowToast(Result.bOk ? XWText::Get(TEXT("Demo.PutOffDone")) : FText::FromString(Result.Text), !Result.bOk);
	CachedEventsAt = -1.0;
	NotifyAt = -1.0;
	TickNotifications();
}

void AXWDemoPlayerController::IssueKingCommand(ECommandVerb Verb, bool bFlag)
{
	// 顶栏的王的指令（第一版落地 L3a）：透支开关、传颂王；走指令层，进指令日志
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	FXWCommand C;
	C.Verb = Verb;
	C.Issuer = World->GetRulerOf(Civ);
	C.Target = C.Issuer;
	C.bFlag = bFlag;
	const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
	if (!Result.bOk) { ShowToast(FText::FromString(Result.Text), true); }
	TopBarAt = -1.0;
	RefreshTopBar();
}

void AXWDemoPlayerController::PressTurnButton()
{
	AXWDemoGameMode* Mode = GetDemoMode();
	if (!Mode) { return; }
	if (Mode->IsModelThinking())
	{
		ShowToast(XWText::Get(TEXT("Demo.OthersActingWait")));
		return;
	}
	TArray<FPlayerEvent> Events;
	CollectPlayerEvents(Events);
	CachedEventsAt = -1.0;
	if (Events.Num() > 0 && Events[0].bBlocking)   // 挡的在前：还有没办的事就跳过去
	{
		GoToEvent(Events[0]);
		return;
	}
	Mode->StepTurn();
}

// ---------------------------------------------------------------------------
// 选人与移动（玩家介入 A-6a）
// ---------------------------------------------------------------------------

namespace
{
	const FName MoveRangeId(TEXT("MoveRange"));
}

FPersonHandle AXWDemoPlayerController::FindOwnPersonAt(int32 Tile) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !World->GetGrid().IsValidIndex(Tile)) { return FPersonHandle(); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Tile))
	{
		const FPerson* P = World->GetEntities().FindPerson(H);
		if (P && Yog.IsSet() && P->Civilization == Yog && P->IsOnMap() && P->IsStanding()) { return H; }
	}
	return FPersonHandle();
}

FPersonHandle AXWDemoPlayerController::FindVisibleOtherAt(int32 Tile) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !World->GetGrid().IsValidIndex(Tile)) { return FPersonHandle(); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	const FCivilizationKnowledge* Knowledge = Yog.IsSet() ? World->GetKnowledge(Yog) : nullptr;
	if (!Knowledge || !Knowledge->IsVisible(Tile)) { return FPersonHandle(); }   // 迷雾里的不给看（看面板也要先看得见）
	for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Tile))
	{
		const FPerson* P = World->GetEntities().FindPerson(H);
		if (P && P->Civilization != Yog && P->IsOnMap() && !P->IsMonster()) { return H; }
	}
	return FPersonHandle();
}

void AXWDemoPlayerController::SelectPerson(FPersonHandle Person)
{
	if (Person != SelectedPerson) { PersonChooserKind = 0; PersonChooserSlot = INDEX_NONE; PersonAim = 0; }   // 换了人，「换…」列表收起（E-6a）、选目标取消
	SelectedPerson = Person;
	ViewedPerson = FPersonHandle();
	PathPreviewTile = INDEX_NONE;
	RefreshSelectionHighlights();
	RefreshPersonPanel(true);
}

// ---------------------------------------------------------------------------
// 人物面板（玩家介入 A-7a）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::RefreshPersonPanel(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && PersonPanelAt >= 0.0 && Now - PersonPanelAt < 0.25) { return; }   // 每 0.25 秒按世界重算一次
	PersonPanelAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPersonHandle Who = GetWebPerson();   // 没选人时是网页上看的别国的人（L9a-6）
	if (!World || !Who.IsSet()) { PersonPanelData = FXWPersonPanelData(); return; }
	XWPersonPanel::Build(*World, Who, PersonPanelData, PersonChooserKind, PersonChooserSlot);
}

// ---------------------------------------------------------------------------
// 晋升弹窗（玩家介入 E-6b）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenPromote(FPersonHandle Person)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !GEngine || !GEngine->GameViewport || !Person.IsSet()) { return; }
	bool bShow = false;
	const FString Why = XWPromotePanel::CanOpen(*World, Person, bShow);
	if (!Why.IsEmpty()) { ShowToast(FText::FromString(Why), true); return; }
	PromoteState = FXWPromoteState();
	PromoteState.Person = Person;
	XWPromotePanel::AutoPick(*World, PromoteState);   // 按配方先挑好品级正好的（用户定）
	RefreshPromote();
	if (!PromoteData.bValid) { return; }
	if (!bPromoteOpen && WebUI.IsValid())   // 网页晋升弹窗（L9a-15）：数据给话题 promote，网页自己打开
	{
		bPromoteOpen = true;
		SetCameraLocked(true);
		WebUI->RefreshSoon();
	}
	if (!bPromoteOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		PromoteRoot = SNew(SXWPromotePanel)
			.DataGetter([WeakThis]() -> const FXWPromoteData* { return WeakThis.IsValid() ? &WeakThis->PromoteData : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePromote(); } })
			.OnAction_Lambda([WeakThis](int32 Code, int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnPromoteAction(Code, Index); } });
		GEngine->GameViewport->AddViewportWidgetContent(PromoteRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bPromoteOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::ClosePromote()
{
	if (!bPromoteOpen) { return; }
	bPromoteOpen = false;
	RemoveWidget(PromoteRoot);
	RestoreInputAfterNotice();
	RefreshPersonPanel(true);
}

void AXWDemoPlayerController::RefreshPromote()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { PromoteData = FXWPromoteData(); return; }
	XWPromotePanel::Build(*World, PromoteState, PromoteData);
}

FString AXWDemoPlayerController::DescribePromoteForDev()
{
	RefreshPromote();
	return bPromoteOpen ? XWPromotePanel::Describe(PromoteData) : FString(TEXT("promote dialog is not open"));
}

void AXWDemoPlayerController::OnPromoteAction(int32 Code, int32 Index)
{
	RefreshPromote();
	switch (Code)
	{
	case 0:   // 展开 / 收起第 n 件的「换…」
		PromoteState.OpenSlot = PromoteState.OpenSlot == Index ? INDEX_NONE : Index;
		break;
	case 1:   // 换上列表第 n 项
		if (PromoteData.Options.IsValidIndex(Index) && PromoteState.Picks.IsValidIndex(PromoteState.OpenSlot))
		{
			PromoteState.Picks[PromoteState.OpenSlot] = PromoteData.Options[Index].Item;
			PromoteState.OpenSlot = INDEX_NONE;
		}
		break;
	case 2:   // 选第 n 条神赐术式
		if (PromoteData.Skills.IsValidIndex(Index)) { PromoteState.GodSkill = PromoteData.Skills[Index].Id; }
		break;
	case 10:   // 晋升：成功率不到 100% 先确认（用户定）
	{
		if (!PromoteData.bCanPromote) { ShowToast(FText::FromString(PromoteData.Why), true); break; }
		const FXWCommand Cmd = XWPromotePanel::MakeCommand(PromoteState, PromoteData.City);
		if (PromoteData.Chance < 1.0f)
		{
			TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
			OpenConfirm(XWText::Get(TEXT("Demo.PromoteRiskTitle")),
				XWText::Fmt(TEXT("Demo.PromoteRisk"), TEXT("Percent"), XWText::Num(PromoteData.Chance * 100.0f)),
				XWText::Get(TEXT("Demo.PromoteRiskOk")), [WeakThis, Cmd]() { if (WeakThis.IsValid()) { WeakThis->IssuePromote(Cmd); } });
			break;
		}
		IssuePromote(Cmd);
		return;
	}
	default: break;
	}
	RefreshPromote();
}

void AXWDemoPlayerController::IssuePromote(const FXWCommand& Command)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(Command.Issuer) : nullptr;
	if (!P) { return; }
	const FString Name = XWFamily::GetDisplayName(*World, Command.Issuer);
	const FCommandResult Result = Mode->IssuePlayerCommand(Command, P->Civilization);
	if (Result.bOk) { ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.Promoted")), TEXT("Name"), FText::FromString(Name)), false); ClosePromote(); }
	else if (Result.Code == TEXT("PromotionFailed")) { ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.PromoteFailed")), TEXT("Name"), FText::FromString(Name)), true); ClosePromote(); }
	else { ShowToast(FText::FromString(Result.Text), true); RefreshPromote(); }
	Mode->RefreshViewForDev();
}

// ---------------------------------------------------------------------------
// 失败画面（玩家介入 E-9）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenGameOver(bool bAwakening)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !GEngine || !GEngine->GameViewport) { return; }
	const FCivilizationHandle Viewer = XWYogStart::FindYogCivilization(*World).IsSet() ? XWYogStart::FindYogCivilization(*World) : KnownYogCiv;
	XWGameOver::Build(*World, Viewer, bAwakening, GameOverData);
	CloseGameOver();
	if (WebUI.IsValid())   // 网页结局（L9a-13，用户定 C3）：结局那段剧情演完 → 本朝史一段一页 → 结束画面；按钮回 ending.*
	{
		bGameOverOpen = true;
		++GameOverSerial;
		WebUI->RefreshSoon();
		SetCameraLocked(true);
		RestoreInputAfterNotice();
		return;
	}
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	GameOverRoot = SNew(SXWGameOverPanel)
		.Data(GameOverData)
		.OnLoad_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseGameOver(); WeakThis->OpenLoadPage(); } })
		.OnMainMenu_Lambda([WeakThis]() { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->ReturnToFrontEnd(); } })
		.OnStay_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseGameOver(); } });   // 留下来看地图：回合已经不能再过
	GEngine->GameViewport->AddViewportWidgetContent(GameOverRoot.ToSharedRef(), ZOrderPauseMenu - 4);
	bGameOverOpen = true;
	SetCameraLocked(true);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::CloseGameOver()
{
	if (!bGameOverOpen) { return; }
	bGameOverOpen = false;
	RemoveWidget(GameOverRoot);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::OpenLoadPage()
{
	if (OpenWebPause(TEXT("load"))) { return; }   // 网页暂停菜单直接翻到读档（L9a-15）
	OpenPauseMenu();
	if (bPauseMenuOpen && PauseMenu.IsValid()) { PauseMenu->ShowLoadPage(); }
}

// ---------------------------------------------------------------------------
// 打造弹窗（玩家介入 E-7f）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenCraft(FCityHandle City)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !GEngine || !GEngine->GameViewport || !City.IsSet()) { return; }
	const FString Why = XWCraftPanel::CanOpen(*World, City);
	if (!Why.IsEmpty()) { ShowToast(FText::FromString(Why), true); return; }
	CraftState = FXWCraftState();
	CraftState.City = City;
	RefreshCraft();
	if (!CraftData.bValid) { return; }
	const FXWCraftCard* First = CraftData.Cards.FindByPredicate([](const FXWCraftCard& C) { return C.bReady; });   // 先选第一件凑得出单子的
	if (!First && CraftData.Cards.Num() > 0) { First = &CraftData.Cards[0]; }
	if (First) { XWCraftPanel::SelectEquipment(*World, CraftState, First->Id); RefreshCraft(); }
	if (!bCraftOpen && WebUI.IsValid())   // 网页打造弹窗（L9a-15）：数据给话题 craft，网页自己打开
	{
		bCraftOpen = true;
		SetCameraLocked(true);
		WebUI->RefreshSoon();
	}
	if (!bCraftOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		CraftRoot = SNew(SXWCraftPanel)
			.DataGetter([WeakThis]() -> const FXWCraftData* { return WeakThis.IsValid() ? &WeakThis->CraftData : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseCraft(); } })
			.OnAction_Lambda([WeakThis](int32 Code, int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnCraftAction(Code, Index); } });
		GEngine->GameViewport->AddViewportWidgetContent(CraftRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bCraftOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::CloseCraft()
{
	if (!bCraftOpen) { return; }
	bCraftOpen = false;
	RemoveWidget(CraftRoot);
	RestoreInputAfterNotice();
	RefreshCityPanel(true);
}

void AXWDemoPlayerController::RefreshCraft()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { CraftData = FXWCraftData(); return; }
	XWCraftPanel::Build(*World, CraftState, CraftData);
}

void AXWDemoPlayerController::OnCraftAction(int32 Code, int32 Index)
{
	if (!bCraftOpen) { return; }
	RefreshCraft();
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	switch (Code)
	{
	case 0:   // 选第 n 件装备：安抚物、奇珍按默认重新挑
		if (CraftData.Cards.IsValidIndex(Index)) { XWCraftPanel::SelectEquipment(*World, CraftState, CraftData.Cards[Index].Id); }
		break;
	case 1:   // 展开 / 收起第 n 件安抚物的「换…」
		CraftState.OpenSlot = CraftState.OpenSlot == Index ? INDEX_NONE : Index;
		break;
	case 2:   // 换上列表第 n 项
		if (CraftData.Options.IsValidIndex(Index) && CraftState.Picks.IsValidIndex(CraftState.OpenSlot))
		{
			XWCraftPanel::PickOption(*World, CraftState, CraftData.Options[Index].Item);   // 换到别的档时另几件跟着换成同档的（装备重核 6g-1）
		}
		break;
	case 3:   // 选第 n 种奇珍
		if (CraftData.Luxuries.IsValidIndex(Index)) { CraftState.Luxury = CraftData.Luxuries[Index].Id; }
		break;
	case 4:   // 谁出钱：城库，或主角、神授的人（L9c 界面统一更新 B6）
		if (CraftData.Patrons.IsValidIndex(Index)) { CraftState.Patron = CraftData.Patrons[Index].Person; }
		break;
	case 10:   // 挂上
	{
		if (!CraftData.bCanStart) { LastCraftResult = CraftData.Why; ShowToast(FText::FromString(CraftData.Why), true); return; }
		const FCity* City = World->GetCities().Find(CraftState.City);
		if (!City) { return; }
		AXWDemoGameMode* M = GetDemoMode();
		const FCommandResult Result = M->IssuePlayerCommand(CraftData.Command, City->Civilization);
		const FXWCraftCard* Card = CraftData.Cards.FindByPredicate([this](const FXWCraftCard& C) { return C.Id == CraftState.Equipment; });
		LastCraftResult = Result.bOk ? XWText::Fmt(TEXT("Demo.CraftQueued"), TEXT("Item"), FText::FromString(Card ? Card->Title : FString(TEXT("?")))) : Result.Text;
		ShowToast(FText::FromString(LastCraftResult), !Result.bOk);
		if (Result.bOk) { CloseCraft(); }
		M->RefreshViewForDev();
		return;
	}
	default: break;
	}
	RefreshCraft();
}

FString AXWDemoPlayerController::CraftForDev(const FString& Op, int32 N)
{
	if (Op == TEXT("open"))
	{
		OpenCityTabForDev(0);
		const int32 Entry = CityPanelData.Entries.IndexOfByPredicate([](const FXWCityPanelEntry& E) { return E.bCraft; });
		if (Entry == INDEX_NONE) { return TEXT("the yields page has no craft entry (this city cannot craft)"); }
		OnCityPanelEntry(Entry);
	}
	else if (Op == TEXT("gear")) { OnCraftAction(0, N); }
	else if (Op == TEXT("swap")) { OnCraftAction(1, N); }
	else if (Op == TEXT("pick")) { OnCraftAction(2, N); }
	else if (Op == TEXT("luxury")) { OnCraftAction(3, N); }
	else if (Op == TEXT("confirm"))
	{
		if (!bCraftOpen) { return TEXT("craft dialog is not open"); }
		LastCraftResult.Reset();
		OnCraftAction(10, 0);
		RefreshCityPanel(true);
		return LastCraftResult + TEXT("\n") + XWCityPanel::Describe(CityPanelData);
	}
	RefreshCraft();
	return bCraftOpen ? XWCraftPanel::Describe(CraftData) : FString(TEXT("craft dialog is not open"));
}

// ---------------------------------------------------------------------------
// 闯关弹窗（玩家介入 E-6c2）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenTrial(FPersonHandle Person, FName Landmark)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !GEngine || !GEngine->GameViewport || !Person.IsSet() || Landmark.IsNone()) { return; }
	TrialState = FXWTrialState();
	TrialState.Person = Person;
	TrialState.Landmark = Landmark;
	XWTrialPanel::AutoPick(*World, TrialState);   // 同伴按这一关判定的四维从高到低挑满（用户定）
	RefreshTrial();
	if (!TrialData.bValid) { return; }
	if (!bTrialOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		TrialRoot = SNew(SXWTrialPanel)
			.DataGetter([WeakThis]() -> const FXWTrialData* { return WeakThis.IsValid() ? &WeakThis->TrialData : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseTrial(); } })
			.OnAction_Lambda([WeakThis](int32 Code, int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnTrialAction(Code, Index); } });
		GEngine->GameViewport->AddViewportWidgetContent(TrialRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bTrialOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::CloseTrial()
{
	if (!bTrialOpen) { return; }
	bTrialOpen = false;
	RemoveWidget(TrialRoot);
	RestoreInputAfterNotice();
	RefreshPersonPanel(true);
}

void AXWDemoPlayerController::RefreshTrial()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { TrialData = FXWTrialData(); return; }
	XWTrialPanel::Build(*World, TrialState, TrialData);
}

FString AXWDemoPlayerController::TrialForDev(const FString& Op, int32 N)
{
	if (Op == TEXT("open"))
	{
		RefreshPersonPanel(true);
		TArray<int32> Buttons;
		for (int32 I = 0; I < PersonPanelData.Actions.Num(); ++I) { if (PersonPanelData.Actions[I].bTrial) { Buttons.Add(I); } }
		if (!Buttons.IsValidIndex(N)) { return FString::Printf(TEXT("no trial button %d (%d in total)"), N, Buttons.Num()); }
		const FXWPanelAction A = PersonPanelData.Actions[Buttons[N]];
		if (!A.bEnabled) { return FString::Printf(TEXT("'%s' disabled: %s"), *A.Label, *A.Reason); }
		OnPersonPanelAction(Buttons[N]);
	}
	else if (Op == TEXT("person")) { OnTrialAction(0, N); }
	else if (Op == TEXT("confirm"))
	{
		if (!bTrialOpen) { return TEXT("trial dialog is not open"); }
		LastTrialResult.Reset();
		OnTrialAction(10, 0);
		return (LastTrialResult.IsEmpty() ? TrialData.Why : LastTrialResult) + TEXT("\n") + DescribePersonPanel();
	}
	RefreshTrial();
	return bTrialOpen ? XWTrialPanel::Describe(TrialData) : FString(TEXT("trial dialog is not open"));
}

void AXWDemoPlayerController::OnTrialAction(int32 Code, int32 Index)
{
	if (!bTrialOpen) { return; }
	RefreshTrial();
	if (Code == 0)   // 勾 / 取消第 n 个候选
	{
		if (!TrialData.Members.IsValidIndex(Index)) { return; }
		const FXWTrialMember& M = TrialData.Members[Index];
		if (M.bLeader) { return; }
		if (TrialState.Companions.Contains(M.Person)) { TrialState.Companions.Remove(M.Person); }
		else if (!M.bCanPick) { ShowToast(FText::FromString(M.Why), true); }
		else if (TrialState.Companions.Num() >= XWExploration::GetParams().MaxTeam - 1) { ShowToast(XWText::Get(TEXT("Demo.TrialFull")), true); }
		else { TrialState.Companions.Add(M.Person); }
		RefreshTrial();
		return;
	}
	if (Code != 10) { return; }
	if (!TrialData.bCanTry) { ShowToast(FText::FromString(TrialData.Why), true); return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(TrialState.Person) : nullptr;
	const FLandmarkDef* Def = XWLandmarks::Find(TrialState.Landmark);
	if (!P || !Def) { return; }
	const FCivilizationHandle Civ = P->Civilization;
	const FString Name = Def->DisplayName;
	const FCommandResult Result = Mode->IssuePlayerCommand(XWTrialPanel::MakeCommand(TrialState), Civ);
	if (!Result.bOk) { LastTrialResult = Result.Text; ShowToast(FText::FromString(Result.Text), true); RefreshTrial(); return; }
	// 探索（第一版落地 L5d）：指令只是派出去，之后一章两回合、在探索里推进
	LastTrialResult = XWText::Fmt(TEXT("Demo.ExploreSent"), TEXT("Name"), FText::FromString(Name), TEXT("Count"), XWText::Int(TrialState.Companions.Num() + 1));
	ShowToast(FText::FromString(LastTrialResult), false);
	CloseTrial();
	Mode->RefreshViewForDev();
}

void AXWDemoPlayerController::OnPersonPanelSlot(int32 Code, int32 Index)
{
	RefreshPersonPanel(true);
	const FXWPanelAction* Do = nullptr;
	switch (Code)
	{
	case 0: if (PersonPanelData.GearRows.IsValidIndex(Index)) { Do = &PersonPanelData.GearRows[Index].Remove; } break;
	case 2: if (PersonPanelData.SkillRows.IsValidIndex(Index)) { Do = &PersonPanelData.SkillRows[Index].Remove; } break;
	case 1: case 3:   // 展开 / 收起「换…」
	{
		const int32 Kind = Code == 1 ? 1 : 2;
		const bool bSame = PersonChooserKind == Kind && PersonChooserSlot == Index;
		PersonChooserKind = bSame ? 0 : Kind;
		PersonChooserSlot = bSame ? INDEX_NONE : Index;
		RefreshPersonPanel(true);
		return;
	}
	case 4: if (PersonPanelData.ChooserOptions.IsValidIndex(Index)) { Do = &PersonPanelData.ChooserOptions[Index]; } break;
	default: break;
	}
	if (!Do || !Do->bHasCommand) { return; }
	if (!Do->bEnabled) { ShowToast(FText::FromString(Do->Reason), true); return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(GetWebPerson()) : nullptr;   // 网页上看的别国的人只能送礼（指令层会拒绝别的，L9a-6）
	if (!P) { return; }
	const FXWPanelAction Copy = *Do;
	const FPerson* Issuer = World->GetEntities().FindPerson(Copy.Command.Issuer);   // 送礼的令是王下的，算王的文明（补完 C3b-1）
	const FCommandResult Result = Mode->IssuePlayerCommand(Copy.Command, Issuer ? Issuer->Civilization : P->Civilization);
	ShowToast(FText::FromString(Result.bOk ? XWText::Fmt(TEXT("Demo.Done"), TEXT("Action"), FText::FromString(Copy.Label)) : Result.Text), !Result.bOk);
	if (Result.bOk && Code == 4) { PersonChooserKind = 0; PersonChooserSlot = INDEX_NONE; }
	Mode->RefreshViewForDev();
	RefreshPersonPanel(true);
}

void AXWDemoPlayerController::OnPersonPanelAction(int32 Index)
{
	RefreshPersonPanel(true);
	if (!PersonPanelData.Actions.IsValidIndex(Index)) { return; }
	const FXWPanelAction Action = PersonPanelData.Actions[Index];
	if (!Action.bEnabled) { ShowToast(FText::FromString(Action.Reason), true); return; }
	if (Action.bPromote) { OpenPromote(SelectedPerson); return; }   // 晋升弹窗（E-6b）
	if (Action.bPreach) { OpenPreachConfirm(Action); return; }   // 传教（E-6c1）：先弹确认卡
	if (Action.bTrial) { OpenTrial(SelectedPerson, Action.Command.Id); return; }   // 闯关弹窗（E-6c2）
	if (Action.bLeaveCity)   // 城里的人出城（E-6a）：照城市面板的出城走
	{
		const int32 Entry = CityPanelData.Entries.IndexOfByPredicate([this](const FXWCityPanelEntry& E) { return E.bLeave && E.Command.Issuer == SelectedPerson; });
		if (Entry == INDEX_NONE) { ShowToast(XWText::Get(TEXT("Demo.LeaveNeedsCity")), true); return; }
		OnCityPanelEntry(Entry);
		return;
	}
	if (Action.bAimMove || Action.bAimAttack)   // 移动、攻击：进选目标，下一次左键点格下令
	{
		PersonAim = Action.bAimAttack ? 2 : 1;
		ShowToast(FText::FromString(Action.Hint), false);
		return;
	}
	if (!Action.bHasCommand) { ShowToast(FText::FromString(Action.Hint), false); return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!P) { return; }
	const FCommandResult Result = Mode->IssuePlayerCommand(Action.Command, P->Civilization);
	ShowToast(FText::FromString(Result.bOk ? XWText::Fmt(TEXT("Demo.Done"), TEXT("Action"), FText::FromString(Action.Label)) : Result.Text), !Result.bOk);
	Mode->RefreshViewForDev();
	PathPreviewTile = INDEX_NONE;
	RefreshSelectionHighlights();   // 进城了就顺手取消选中
	RefreshPersonPanel(true);
}

void AXWDemoPlayerController::OpenPreachConfirm(const FXWPanelAction& Action)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	const FString Label = Action.Label.EndsWith(TEXT("…")) ? Action.Label.LeftChop(1) : Action.Label;
	const FXWCommand Command = Action.Command;
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	OpenConfirm(FText::FromString(Label + XWText::Str(TEXT("Common.QuestionMark"))), XWPersonPanel::DescribePreach(*World, Command.Issuer, Command.City), XWText::Get(TEXT("Demo.PreachOk")), [WeakThis, Command, Label]()
	{
		if (!WeakThis.IsValid()) { return; }
		AXWDemoGameMode* M = WeakThis->GetDemoMode();
		const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
		const FPerson* P = W ? W->GetEntities().FindPerson(Command.Issuer) : nullptr;
		if (!P) { return; }
		const FCommandResult Result = M->IssuePlayerCommand(Command, P->Civilization);
		WeakThis->ShowToast(FText::FromString(Result.bOk ? XWText::Fmt(TEXT("Demo.Started"), TEXT("Action"), FText::FromString(Label)) : Result.Text), !Result.bOk);
		M->RefreshViewForDev();
		WeakThis->RefreshPersonPanel(true);
	});
}

FString AXWDemoPlayerController::PreachForDev(const FString& Op, int32 N)
{
	if (Op == TEXT("confirm")) { const bool bDid = ConfirmPendingForDev(); return FString(bDid ? TEXT("clicked confirm\n") : TEXT("no confirm dialog\n")) + DescribePersonPanel(); }
	RefreshPersonPanel(true);
	TArray<int32> Preach;
	int32 Stop = INDEX_NONE;
	for (int32 I = 0; I < PersonPanelData.Actions.Num(); ++I)
	{
		const FXWPanelAction& A = PersonPanelData.Actions[I];
		if (A.bPreach) { Preach.Add(I); }
		else if (A.bHasCommand && A.Command.Verb == ECommandVerb::StopPreach) { Stop = I; }
	}
	if (Op == TEXT("stop"))
	{
		if (Stop == INDEX_NONE) { return TEXT("no stop preaching button"); }
		OnPersonPanelAction(Stop);
		return DescribePersonPanel();
	}
	if (Op == TEXT("city"))
	{
		if (!Preach.IsValidIndex(N)) { return FString::Printf(TEXT("no preach button %d (%d in total)"), N, Preach.Num()); }
		const FXWPanelAction A = PersonPanelData.Actions[Preach[N]];
		OnPersonPanelAction(Preach[N]);
		return PendingConfirm ? FString::Printf(TEXT("confirm dialog '%s?':\n%s"), *A.Label.LeftChop(1), *PendingConfirmText) : FString::Printf(TEXT("no confirm dialog: %s"), *A.Reason);
	}
	FString S = DescribePersonPanel();   // 不带参数：面板，再加通知栏里传教的几条和最近 5 回合的编年史「传教」
	for (const FXWHappening& H : Happenings)
	{
		if (H.Key.StartsWith(TEXT("M|"))) { S += TEXT("\n  notify bar: ") + H.Text; }
	}
	const AXWDemoGameMode* Mode = GetDemoMode();
	if (const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr)
	{
		for (const FChronicleEntry& E : World->GetChronicle().GetEntries())
		{
			if (E.Kind == EChronicleKind::Preached && E.Turn >= World->GetCurrentTurn() - 5) { S += TEXT("\n  chronicle: ") + XWChronicle::Describe(E); }
		}
	}
	return S;
}

FString AXWDemoPlayerController::DescribePersonPanel()
{
	RefreshPersonPanel(true);
	return XWPersonPanel::Describe(PersonPanelData);
}

void AXWDemoPlayerController::RefreshSelectionHighlights()
{
	if (!MapHighlights.IsValid()) { return; }
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	const FCity* InCity = P && !P->IsOnMap() ? World->GetCities().Find(World->GetCities().GetCityOf(SelectedPerson)) : nullptr;
	if ((InCity && InCity->Civilization == XWYogStart::FindYogCivilization(*World)) || (P && !P->bProtagonist && !XWCommand::IsGranted(*World, SelectedPerson) && P->IsOnMap()))   // 本国城里的人（E-6a）、主角以外的人（L9c 只控主角：只看、能派遣）：保持选中，地图上的范围、路线都收掉
	{
		MapHighlights->Selected = INDEX_NONE;
		MapHighlights->ClearRange(MoveRangeId);
		MapHighlights->ClearRange(FName(TEXT("AttackRange")));
		MapHighlights->ClearRange(FName(TEXT("BattleZone")));
		MapHighlights->Path = FXWHighlightPath();
		return;
	}
	if (!P || !P->IsOnMap() || !P->IsStanding())   // 选中的人不在了、出了本国的城、倒下了：取消
	{
		if (SelectedPerson.IsSet()) { MapHighlights->Selected = INDEX_NONE; }
		SelectedPerson = FPersonHandle();
		MapHighlights->ClearRange(MoveRangeId);
		MapHighlights->ClearRange(FName(TEXT("AttackRange")));
		MapHighlights->ClearRange(FName(TEXT("BattleZone")));
		MapHighlights->Path = FXWHighlightPath();
		ShowBattleQueue(TArray<FXWQueueEntry>());
		return;
	}
	MapHighlights->Selected = P->TileIndex;
	// 这回合走得到的格：和「移动」令同一套检查，一格格试（只试移动力够得着的那一圈）
	TArray<int32> Reach;
	if (P->MovementLeft > 0.0f)
	{
		TArray<int32> Disk;
		World->GetGrid().GetSpiral(P->TileIndex, FMath::CeilToInt(P->MovementLeft) + 1, Disk);
		FXWCommand Probe;
		Probe.Verb = ECommandVerb::Move;
		Probe.Issuer = SelectedPerson;
		for (int32 Tile : Disk)
		{
			if (Tile == P->TileIndex || !World->GetGrid().IsValidIndex(Tile)) { continue; }
			Probe.Tile = Tile;
			if (XWCommand::Check(*World, Probe).bOk) { Reach.Add(Tile); }
		}
	}
	if (Reach.Num() > 0) { MapHighlights->SetRange(MoveRangeId, Reach, XWHighlightColors::Move); }
	else { MapHighlights->ClearRange(MoveRangeId); }
	RefreshBattleHighlights(*World, *P);   // 攻击范围、交战区域、出手队列条（A-6b）
	SelectionRefreshedAt = FPlatformTime::Seconds();
}

void AXWDemoPlayerController::UpdatePathPreview()
{
	if (!MapHighlights.IsValid()) { return; }
	const int32 Hover = MapHighlights->Hover;
	if (!SelectedPerson.IsSet() || Hover == INDEX_NONE || bCapitalPicking)
	{
		MapHighlights->Path = FXWHighlightPath();
		PathPreviewTile = INDEX_NONE;
		return;
	}
	if (Hover == PathPreviewTile) { return; }
	PathPreviewTile = Hover;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	FXWHighlightPath Path;
	if (!P || Hover == P->TileIndex || IsEnemyTargetTile(Hover)) { MapHighlights->Path = Path; return; }   // 停在敌人上只出战斗预览（A-6 验收用户定甲）
	const FMovePlan Plan = XWMoveOrders::Plan(*World, SelectedPerson, Hover);
	if (!Plan.bOk)   // 走不到：目标格画红、写原因
	{
		Path.Tiles = { Hover };
		Path.Labels = { FString() };
		Path.Color = XWHighlightColors::Attack;
		Path.Note = Plan.WhyNot;
		MapHighlights->Path = Path;
		return;
	}
	Path.Tiles = Plan.Tiles;
	Path.Color = XWHighlightColors::Move;
	Path.Labels.Init(FString(), Plan.Tiles.Num());
	for (int32 I = 1; I < Plan.Tiles.Num(); ++I)   // 每回合走到的那一格标回合数
	{
		const bool bTurnEnd = I == Plan.Tiles.Num() - 1 || Plan.TurnOf[I + 1] != Plan.TurnOf[I];
		if (bTurnEnd) { Path.Labels[I] = FString::FromInt(Plan.TurnOf[I]); }
	}
	if (Plan.ZocStop != INDEX_NONE)
	{
		FString& L = Path.Labels[Plan.ZocStop];
		L = L.IsEmpty() ? XWText::Str(TEXT("Demo.StopHere")) : L + TEXT(" · ") + XWText::Str(TEXT("Demo.StopHere"));
	}
	MapHighlights->Path = Path;
}

bool AXWDemoPlayerController::IsEnemyTargetTile(int32 Tile) const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* Me = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!Me || Tile == INDEX_NONE) { return false; }
	for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Tile))
	{
		const FPerson* O = World->GetEntities().FindPerson(H);
		if (O && O->IsStanding() && XWRelations::AreHostile(*World, *Me, *O)) { return true; }
	}
	const FCityHandle CityHandle = World->GetCities().GetTileOwner(Tile);
	const FCity* City = World->GetCities().Find(CityHandle);
	return City && City->CenterTile == Tile && XWCityDefense::IsHostileTo(*World, SelectedPerson, CityHandle);
}

FCommandResult AXWDemoPlayerController::OrderSelectedTo(int32 Tile)
{
	FCommandResult Result;
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!P) { Result.Text = XWText::Str(TEXT("Demo.NoSelection")); return Result; }
	if (!P->bProtagonist && !XWCommand::IsGranted(*World, SelectedPerson))   // 只控主角与神授的人（L9c 神授）：别人右键不给走路、攻击
	{
		Result.Code = TEXT("UseDispatch");
		Result.Text = XWText::Str(TEXT("Command.UseDispatch"));
		ShowToast(FText::FromString(Result.Text), true);
		return Result;
	}
	// 格上是敌人或敌城的市中心：「攻击」（A-6b）；射程外不自动凑过去，提示原因（用户 2026-10-09 定甲）
	const bool bEnemy = IsEnemyTargetTile(Tile);
	// 这回合走得到：「移动」；到不了：「前往」（跨回合，A-6a 用户定甲）
	FXWCommand C;
	C.Issuer = SelectedPerson;
	C.Tile = Tile;
	C.Verb = bEnemy ? ECommandVerb::Attack : ECommandVerb::Move;
	if (!bEnemy && !XWCommand::Check(*World, C).bOk) { C.Verb = ECommandVerb::GoTo; }
	Result = Mode->IssuePlayerCommand(C, P->Civilization);
	if (!Result.bOk) { ShowToast(FText::FromString(Result.Text), true); }
	Mode->RefreshViewForDev();
	PathPreviewTile = INDEX_NONE;
	RefreshSelectionHighlights();
	return Result;
}

void AXWDemoPlayerController::OnMapTileClicked(int32 Tile)
{
	if (bCapitalPicking) { return; }   // 选首都时左键归选首都（A-4c）
	if (HandleMapMenuClick()) { return; }   // 右键菜单开着：这一下归菜单（L9a-14）
	if (bPlacing) { OnPlacementClick(Tile); return; }   // 放置区域、构筑神迹时左键归放置（A-8b）
	// 点到的格子动一下（地图美术重做 R-8：枝叶沙沙、窗亮起来、水起涟漪、神迹醒过来），神迹浮出低语
	if (AXWDemoGameMode* FxMode = GetDemoMode())
	{
		if (AXWMapRenderer* FxRenderer = FxMode->GetMapRenderer())
		{
			FVector At;
			const FString Whisper = FxRenderer->ReactTile(Tile, At);
			if (!Whisper.IsEmpty())
			{
				WhisperText = FText::FromString(Whisper);
				WhisperAt = At;
				WhisperStart = FPlatformTime::Seconds();
			}
		}
	}
	if (PersonAim != 0 && SelectedPerson.IsSet())   // 人物面板点了「移动」「攻击」：这一下左键就是下令（同右键）
	{
		if (PersonAim == 2 && !IsEnemyTargetTile(Tile)) { ShowToast(XWText::Get(TEXT("Demo.AimNeedEnemy")), true); return; }   // 攻击没点到敌人：留在选目标
		PersonAim = 0;
		OrderSelectedTo(Tile);
		return;
	}
	PersonAim = 0;
	// 点了敌人头上的「俘获」（第一版落地 L9a-12）：选中的人下「俘获」
	if (SelectedPerson.IsSet() && MapLabels.IsValid())
	{
		float MouseX = 0.0f, MouseY = 0.0f;
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
		if (SizeX > 0 && GetMousePosition(MouseX, MouseY))
		{
			for (const TPair<FPersonHandle, FSlateRect>& R : MapLabels->CaptureRects)
			{
				if (!R.Value.ContainsPoint(FVector2D(MouseX / Dpi, MouseY / Dpi))) { continue; }
				AXWDemoGameMode* Mode = GetDemoMode();
				const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
				const FPerson* Me = World ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
				if (!Me) { break; }
				FXWCommand C;
				C.Verb = ECommandVerb::CaptureFallen;
				C.Source = ECommandSource::Player;
				C.Issuer = SelectedPerson;
				C.Target = R.Key;
				const FCommandResult Result = Mode->IssuePlayerCommand(C, Me->Civilization);
				ShowToast(FText::FromString(Result.Text), !Result.bOk);
				Mode->RefreshViewForDev();
				return;
			}
		}
	}
	// 点横幅或市中心格：选城（A-6c）
	FCityHandle City = FindBannerAtMouse();
	if (!City.IsSet())
	{
		const AXWDemoGameMode* Mode = GetDemoMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		const FCity* C = World ? World->GetCities().Find(World->GetCities().GetTileOwner(Tile)) : nullptr;
		if (C && C->CenterTile == Tile) { City = World->GetCities().GetTileOwner(Tile); }
	}
	if (City.IsSet())
	{
		SelectCity(City);
		const AXWDemoGameMode* Mode = GetDemoMode();   // 点别国的城横幅：开它的外交面板（E-4c）
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		const FCity* C = World ? World->GetCities().Find(City) : nullptr;
		const FCivilizationHandle Yog = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
		if (C && C->Civilization.IsSet() && C->Civilization != Yog && FindBannerAtMouse() == City) { OpenDiploPanel(C->Civilization); }
		return;
	}
	SelectCity(FCityHandle());
	const FPersonHandle Who = FindOwnPersonAt(Tile);
	SelectPerson(Who);   // 点到自己人就选他；点别处取消
	if (!Who.IsSet() && WebUI.IsValid()) { ViewedPerson = FindVisibleOtherAt(Tile); PersonChooserKind = 0; PersonChooserSlot = INDEX_NONE; RefreshPersonPanel(true); }   // 网页人物卡能看别国的人（L9a-6）
}

void AXWDemoPlayerController::TickUnitControl(float DeltaTime)
{
	// 右键：按下到松开鼠标挪得很少 = 单击（下令）；挪多了是转镜头（A-6a 用户定甲）
	if (WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		RightPressTile = PrevHoverTile;   // 按下前一帧鼠标下那格（按住右键时悬停会被清掉）
		RightDrag = 0.0f;
	}
	if (IsInputKeyDown(EKeys::RightMouseButton))
	{
		float DX = 0.0f, DY = 0.0f;
		GetInputMouseDelta(DX, DY);
		RightDrag += FMath::Abs(DX) + FMath::Abs(DY);
	}
	if (WasInputKeyJustReleased(EKeys::RightMouseButton))
	{
		if (RightDrag < 3.0f && bPlacing && PlaceEntry.bAim && PlaceEntry.PlaceTiles.Contains(RightPressTile)) { OnPlacementClick(RightPressTile); }   // 城出手瞄准：右键敌人就打（A-8e）
		else if (RightDrag < 3.0f && bPlacing) { EndPlacement(); }   // 放置模式：右键单击取消（A-8b）
		else if (RightDrag < 3.0f && PersonAim != 0) { PersonAim = 0; ShowToast(XWText::Get(TEXT("Demo.AimCancelled")), false); }   // 「移动」「攻击」选目标：右键单击取消
		else if (RightDrag < 3.0f && RightPressTile != INDEX_NONE && SelectedPerson.IsSet() && !bCapitalPicking) { OrderSelectedTo(RightPressTile); }
		else if (RightDrag < 3.0f && RightPressTile != INDEX_NONE && !bCapitalPicking) { OpenMapMenu(RightPressTile); }   // 没选人：右键菜单（亲临，L9a-14 用户定 C4 甲）
		else if (RightDrag < 3.0f) { CloseMapMenu(); }
		RightPressTile = INDEX_NONE;
	}
	if (SelectedPerson.IsSet() && FPlatformTime::Seconds() - SelectionRefreshedAt > 0.5)   // 人走了、回合过了：范围跟着变
	{
		RefreshSelectionHighlights();
		PathPreviewTile = INDEX_NONE;
	}
	UpdatePathPreview();
	UpdateBattlePreview();   // 鼠标停在敌人上：战斗预览（A-6b）
	if (WasInputKeyJustPressed(EKeys::SpaceBar) && SelectedPerson.IsSet() && !bNoticeOpen && !bStoryOpen && !bPauseMenuOpen) { PassSelected(); }   // 空格：交战里空过，平时待命（A-7c）
	if (!IsInputKeyDown(EKeys::RightMouseButton)) { PrevHoverTile = MapHighlights.IsValid() ? MapHighlights->Hover : INDEX_NONE; }
}

// ---------------------------------------------------------------------------
// 交战（玩家介入 A-6b）
// ---------------------------------------------------------------------------

namespace
{
	const FName AttackRangeId(TEXT("AttackRange"));
	const FName BattleZoneId(TEXT("BattleZone"));
}

bool AXWDemoPlayerController::PlaceAtPointer(const TSharedPtr<SWidget>& Card, const FVector2f& CardSize)
{
	if (!Card.IsValid()) { return false; }
	float MouseX = 0.0f, MouseY = 0.0f;
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	FVector2D Anchor(-1.0, -1.0);
	if (bSimulatedPointer) { Anchor = SimulatedCardAnchor; }
	else if (GetMousePosition(MouseX, MouseY)) { Anchor = FVector2D(MouseX, MouseY); }
	if (SizeX <= 0 || Anchor.X < 0.0) { return false; }
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
	const FVector2f Local(Anchor.X / Dpi, Anchor.Y / Dpi);
	const FVector2f View(SizeX / Dpi, SizeY / Dpi);
	FVector2f Pos = Local + FVector2f(22.0f, 22.0f);
	if (Pos.X + CardSize.X > View.X) { Pos.X = Local.X - 22.0f - CardSize.X; }
	if (Pos.Y + CardSize.Y > View.Y) { Pos.Y = Local.Y - 22.0f - CardSize.Y; }
	Card->SetRenderTransform(FSlateRenderTransform(Pos));
	return true;
}

void AXWDemoPlayerController::RefreshBattleHighlights(const FXWWorld& World, const FPerson& Me)
{
	// 攻击范围（朱砂）：还有攻击次数，而且不在交战里或正轮到他；射程按断崖距离（格距 + 层差 N ≥ 2 多算 N − 1，第 4 步 4b）
	const bool bInZone = XWBattleState::FindZoneOf(World, SelectedPerson) != INDEX_NONE;
	const bool bCanAct = Me.AttacksLeft > 0 && (!bInZone || XWBattle::IsTurnOf(World, SelectedPerson));
	TArray<int32> Range;
	if (bCanAct)
	{
		const int32 R = XWCombat::GetAttackRange(World, SelectedPerson);
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Me.TileIndex, R, Disk);
		for (int32 Tile : Disk)
		{
			if (Tile == Me.TileIndex || !World.GetGrid().IsValidIndex(Tile)) { continue; }
			if (XWSpatial::GetDistance(World, Me.TileIndex, Tile, ESpatialDistance::Cliff) > R) { continue; }
			Range.Add(Tile);
		}
		// 烙罪祭火坛（第 4 步 4e-2b2）：被点着、在领域范围内的敌人超出射程也打得到
		World.GetEntities().ForEachPerson([&World, &Range, this](FPersonHandle H, const FPerson& P)
		{
			if (P.IsOnMap() && XWCombat::IgniteReachable(World, SelectedPerson, H)) { Range.AddUnique(P.TileIndex); }
		});
	}
	if (Range.Num() > 0) { MapHighlights->SetRange(AttackRangeId, Range, XWHighlightColors::Attack, /*bFill*/ false, 1.6f); }
	else { MapHighlights->ClearRange(AttackRangeId); }

	// 交战区域（米白细轮廓）与出手队列条
	const int32 Z = XWBattleState::FindZoneOf(World, SelectedPerson);
	TArray<FXWQueueEntry> Entries;
	if (Z != INDEX_NONE)
	{
		const FBattleZone& Zone = World.BattleZones[Z];
		TArray<int32> ZoneTiles;
		for (int32 I = 0; I < Zone.Order.Num(); ++I)
		{
			FXWQueueEntry& E = Entries.AddDefaulted_GetRef();
			E.bCurrent = I == Zone.Cursor;
			E.bDone = I < Zone.Cursor;
			if (const FCityHandle CityHandle = Zone.CityAt(I); CityHandle.IsSet())
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				E.bCity = true;
				E.Name = City ? City->Name : TEXT("?");
				E.Side = City && City->Civilization == Me.Civilization ? 0 : XWCityDefense::IsHostileTo(World, SelectedPerson, CityHandle) ? 1 : 2;
				if (City) { ZoneTiles.AddUnique(City->CenterTile); }
				continue;
			}
			const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
			E.Name = P ? XWFamily::GetDisplayName(World, Zone.Order[I]) : TEXT("?");
			E.Side = P && P->Civilization == Me.Civilization ? 0 : P && XWRelations::AreHostile(World, Me, *P) ? 1 : 2;
			if (P)   // 心气、崩溃与振奋、兜底在打的（第一版落地 L9a-12）
			{
				E.Morale = FMath::Clamp(XWSerenity::GetPersonMorale(World, Zone.Order[I]) / 100.0f, 0.0f, 1.0f);
				const EMoraleBreak Break = XWMorale::GetBreak(World, Zone.Order[I]);
				const int32* Inspired = World.Morale.Inspired.Find(Zone.Order[I]);
				E.bInspired = Break == EMoraleBreak::None && Inspired && *Inspired >= World.GetCurrentTurn();
				E.Mark = Break != EMoraleBreak::None ? XWText::Str(*(FString(TEXT("BattleBar.Break.")) + GetMoraleBreakId(Break))) : E.bInspired ? XWText::Str(TEXT("BattleBar.Inspired")) : FString();
				E.bAuto = E.Side == 0 && !XWMorale::IsPlayerDirected(World, Zone.Order[I]);
			}
			if (P && P->IsOnMap()) { ZoneTiles.AddUnique(P->TileIndex); }
		}
		MapHighlights->SetRange(BattleZoneId, ZoneTiles, XWHighlightColors::Zone, /*bFill*/ false, 1.4f);
	}
	else { MapHighlights->ClearRange(BattleZoneId); }
	ShowBattleQueue(Entries);
}

void AXWDemoPlayerController::ShowBattleQueue(const TArray<FXWQueueEntry>& Entries)
{
	FString Signature;
	for (const FXWQueueEntry& E : Entries) { Signature += FString::Printf(TEXT("%s%d%d%d%d%s%d|"), *E.Name, E.Side, E.bCurrent, E.bDone, FMath::RoundToInt(E.Morale * 20.0f), *E.Mark, E.bAuto); }
	if (Signature == BattleQueueSignature) { return; }
	BattleQueueSignature = Signature;
	RemoveWidget(BattleQueueRoot);
	if (Entries.Num() == 0 || !GEngine || !GEngine->GameViewport) { return; }
	BattleQueueRoot = SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.0f, 96.0f, 0.0f, 0.0f))
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SXWBattleQueueBar).Entries(Entries)
		];
	GEngine->GameViewport->AddViewportWidgetContent(BattleQueueRoot.ToSharedRef(), ZOrderCapitalBanner);
}

void AXWDemoPlayerController::UpdateBattlePreview()
{
	BattlePreviewLines.Reset();
	AXWDemoGameMode* Mode = GetDemoMode();
	FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
	const int32 Hover = MapHighlights.IsValid() ? MapHighlights->Hover : INDEX_NONE;
	const FPerson* Me = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (bPlacing) { FillPlacementLines(); }   // 放置模式：这张卡写放置的明细（A-8b）
	else if (Me && Hover != INDEX_NONE && !bCapitalPicking)
	{
		FPersonHandle Target;
		FCityHandle TargetCity;
		for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Hover))
		{
			const FPerson* P = World->GetEntities().FindPerson(H);
			if (P && P->IsStanding() && XWRelations::AreHostile(*World, *Me, *P)) { Target = H; break; }
		}
		if (!Target.IsSet())
		{
			const FCityHandle CityHandle = World->GetCities().GetTileOwner(Hover);
			const FCity* City = World->GetCities().Find(CityHandle);
			if (City && City->CenterTile == Hover && XWCityDefense::IsHostileTo(*World, SelectedPerson, CityHandle)) { TargetCity = CityHandle; Target = XWCityDefense::GetDefender(*World, CityHandle); }
		}
		if (Target.IsSet() || TargetCity.IsSet())
		{
			FXWCommand C;
			C.Verb = ECommandVerb::Attack;
			C.Issuer = SelectedPerson;
			C.Tile = Hover;
			const FCommandResult Check = XWCommand::Check(*World, C);
			const FPerson* T = World->GetEntities().FindPerson(Target);
			if (T)
			{
				const float Damage = XWCombat::PreviewHit(*World, SelectedPerson, Target, 1.0f, /*bStrategy*/ false);
				const float Health = XWCombat::GetHealth(*T, World->CombatParams);
				BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.AttackPreview"), TEXT("Damage"), XWText::Num(Damage)));
				BattlePreviewLines.Add(TargetCity.IsSet()
					? XWText::Fmt(TEXT("Demo.CityHitPreview"), TEXT("City"), FText::FromString(World->GetCities().Find(TargetCity)->Name), TEXT("Defender"), FText::FromString(T->Name), TEXT("From"), XWText::Num(Health), TEXT("To"), XWText::Num(FMath::Max(0.0f, Health - Damage)), TEXT("Percent"), XWText::Num(XWCityDefense::GetWallReduction(*World, TargetCity) * 100.0f))
					: XWText::Fmt(TEXT("Demo.HitPreview"), TEXT("Name"), FText::FromString(T->Name), TEXT("From"), XWText::Num(Health), TEXT("To"), XWText::Num(FMath::Max(0.0f, Health - Damage))));
				BattlePreviewLines.Add(XWText::Str(TEXT("Demo.SkillsNotCounted")));
			}
			else { BattlePreviewLines.Add(XWText::Str(TEXT("Demo.DefenseEmpty"))); }
			if (!Check.bOk) { BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.CannotAttack"), TEXT("Reason"), FText::FromString(Check.Text))); }
		}
	}
	if (!bPlacing && BattlePreviewLines.Num() == 0 && Lens != EXWLens::None && Hover != INDEX_NONE)   // 透镜：悬停这一格的明细（E-1）
	{
		if (const TArray<FString>* Lines = LensData.Hover.Find(Hover)) { BattlePreviewLines = *Lines; }
	}
	if (!BattleNote.IsValid()) { return; }
	const bool bShow = BattlePreviewLines.Num() > 0 && PlaceAtPointer(BattleNote, FVector2f(280.0f, 120.0f));
	BattleNote->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
}

FCommandResult AXWDemoPlayerController::PassSelected()
{
	FCommandResult Result;
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World && SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr;
	if (!P) { Result.Text = XWText::Str(TEXT("Demo.NoSelection")); return Result; }
	FXWCommand C;
	C.Verb = XWBattleState::FindZoneOf(*World, SelectedPerson) != INDEX_NONE ? ECommandVerb::Pass : ECommandVerb::Standby;   // 不在交战就是待命（A-7c）
	C.Issuer = SelectedPerson;
	Result = Mode->IssuePlayerCommand(C, P->Civilization);
	if (!Result.bOk) { ShowToast(FText::FromString(Result.Text), true); }
	Mode->RefreshViewForDev();
	RefreshSelectionHighlights();
	RefreshPersonPanel(true);
	return Result;
}

// ---------------------------------------------------------------------------
// 横幅与飘字（玩家介入 A-6c）
// ---------------------------------------------------------------------------

namespace
{
	const FName CityTerritoryId(TEXT("CityTerritory"));
}

void AXWDemoPlayerController::SelectCity(FCityHandle City)
{
	if (!MapLabels.IsValid() || !MapHighlights.IsValid()) { return; }
	MapLabels->SelectedCity = City;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCity* C = World ? World->GetCities().Find(City) : nullptr;
	if (!C) { MapHighlights->ClearRange(CityTerritoryId); RefreshCityPanel(true); return; }
	SelectPerson(FPersonHandle());   // 选城就不选人
	MapHighlights->Selected = C->CenterTile;
	MapHighlights->SetRange(CityTerritoryId, C->OwnedTiles, XWHighlightColors::Selected, /*bFill*/ false, 1.4f);
	RefreshCityPanel(true);   // 城市面板（A-8a）
	if (WebUI.IsValid() && CityPanelData.bValid) { WebUI->Call(TEXT("open"), TEXT("\"city\"")); }   // 网页城市页（L9a-7）：本国的城
}

// ---------------------------------------------------------------------------
// 城市面板（玩家介入 A-8a）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::RefreshCityPanel(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && CityPanelAt >= 0.0 && Now - CityPanelAt < 1.0) { return; }   // 城主观察层要试遍可建的东西，平时每秒一次
	CityPanelAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCityHandle City = MapLabels.IsValid() ? MapLabels->SelectedCity : FCityHandle();
	if (!World || !City.IsSet()) { CityPanelData = FXWCityPanelData(); return; }
	if (City != CityLibraryCity) { CityLibraryOpen = FItemHandle(); CityLibraryCity = City; }   // 换了城：库页收起
	XWCityPanel::Build(*World, City, XWYogStart::FindYogCivilization(*World), CityPanelData, CityLibraryOpen);
	CityPanelData.OpenTab = CityTabRequest;   // 事件跳过来要开哪一页（A-8e）
	CityPanelData.OpenTabSerial = CityTabSerial;
}

void AXWDemoPlayerController::OnCityPanelEntry(int32 Index)
{
	RefreshCityPanel(true);
	if (!CityPanelData.Entries.IsValidIndex(Index)) { return; }
	const FXWCityPanelEntry Entry = CityPanelData.Entries[Index];
	if (!Entry.bEnabled) { ShowToast(FText::FromString(Entry.Reason), true); return; }
	if (Entry.bInfo) { return; }   // 区域页的一行字（E-7a）
	if (Entry.bCraft) { OpenCraft(CityPanelData.City); return; }   // 挂打造：打开打造弹窗（E-7f）
	if (Entry.LibraryToggle.IsSet()) { CityLibraryOpen = CityLibraryOpen == Entry.LibraryToggle ? FItemHandle() : Entry.LibraryToggle; RefreshCityPanel(true); return; }   // 库页展开 / 收起（E-7c）
	if (Entry.FocusTile != INDEX_NONE) { FocusCameraOnTile(Entry.FocusTile); return; }   // 区域页「看位置」（E-7a）
	if (Entry.bAdamPicker) { OpenChildPicker(true); return; }   // 请亚当孕育（C-4）
	if (Entry.ViewPerson.IsSet()) { SelectPerson(Entry.ViewPerson); return; }   // 城里的人：选中、看人物面板（E-6a）
	if (Entry.bPlace) { BeginPlacement(Entry); return; }   // 区域、构筑神迹（A-8b）、出城（A-8d）、城出手瞄准（A-8e）：进入选格模式
	if (!Entry.Confirm.IsEmpty())   // 杀光 / 迁徙：先确认（A-8e，用户定甲）
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		const FXWCityPanelEntry Copy = Entry;
		OpenConfirm(FText::FromString(Copy.Label.Left(Copy.Label.Find(*XWText::Str(TEXT("Common.ParenOpen"))))), Copy.Confirm, XWText::Get(TEXT("Demo.ConfirmDo")), [WeakThis, Copy]()
		{
			if (!WeakThis.IsValid()) { return; }
			AXWDemoGameMode* M = WeakThis->GetDemoMode();
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			const FCity* C = W ? W->GetCities().Find(Copy.Command.City) : nullptr;
			if (!C) { return; }
			const FCommandResult R = M->IssuePlayerCommand(Copy.Command, C->Civilization);
			WeakThis->ShowToast(FText::FromString(R.bOk ? XWText::Fmt(TEXT("Demo.Done"), TEXT("Action"), FText::FromString(Copy.Label.Left(Copy.Label.Find(*XWText::Str(TEXT("Common.ParenOpen")))))) : R.Text), !R.bOk);
			M->RefreshViewForDev();
			WeakThis->RefreshCityPanel(true);
		});
		return;
	}
	if (!Entry.bHasCommand) { ShowToast(FText::FromString(Entry.Hint), false); return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCity* City = World ? World->GetCities().Find(CityPanelData.City) : nullptr;
	if (!City) { return; }
	const FCommandResult Result = Mode->IssuePlayerCommand(Entry.Command, City->Civilization);
	ShowToast(FText::FromString(Result.bOk ? XWText::Fmt(TEXT("Demo.Done"), TEXT("Action"), FText::FromString(Entry.Label)) : Result.Text), !Result.bOk);
	if (Result.bOk && Entry.Page == 5) { CityLibraryOpen = FItemHandle(); }   // 库页：穿上了 / 交出去了就收起（E-7c）
	Mode->RefreshViewForDev();
	RefreshCityPanel(true);
}

// ---------------------------------------------------------------------------
// 放置区域、构筑神迹（玩家介入 A-8b）
// ---------------------------------------------------------------------------

namespace
{
	const FLinearColor PlaceFill(0.30f, 0.72f, 0.40f, 0.32f);   // 能放的格：淡绿

	/** 一种区域放在这一格的相邻加成（预览：造一个不登记的区域去算） */
	FYields PreviewAdjacency(const FXWWorld& World, EDistrictType Type, FCityHandle City, int32 Tile, TArray<FAdjacencyBreakdownEntry>* OutBreakdown = nullptr)
	{
		FDistrict D;
		D.Type = Type;
		D.TileIndex = Tile;
		D.City = City;
		return XWAdjacency::Compute(D, World.GetMap(), World.GetGrid(), World.GetDistricts(), OutBreakdown);
	}
}

void AXWDemoPlayerController::BeginPlacement(const FXWCityPanelEntry& Entry)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !MapHighlights.IsValid()) { return; }
	EndPlacement();
	bPlacing = true;
	PlaceEntry = Entry;
	MapHighlights->TileFills.Reset();
	MapHighlights->Markers.Reset();
	for (int32 Tile : Entry.PlaceTiles)
	{
		MapHighlights->TileFills.Add(Tile, Entry.bAim ? XWHighlightColors::Attack : Entry.bLeave ? XWHighlightColors::Move : Entry.bWork ? XWHighlightColors::Selected : PlaceFill);   // 出城（A-8d）青蓝、城出手（A-8e）朱砂
		if (Entry.bLeave || Entry.bAim || Entry.bWork || !Entry.PlaceWonder.IsNone()) { continue; }   // 出城、城出手、构筑神迹、主角能力没有相邻加成
		// 只标这种区域的主产出（加得最多的那一种），越大越亮（用户 2026-10-09 定甲）
		const FYields Y = PreviewAdjacency(*World, Entry.PlaceDistrict, Entry.Command.City, Tile);
		float Best = 0.0f;
		for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { Best = FMath::Max(Best, Y.Get((EYieldType)I)); }
		FXWHighlightMarker& M = MapHighlights->Markers.AddDefaulted_GetRef();
		M.Tile = Tile;
		M.Label = FString::Printf(TEXT("+%.0f"), Best);
		M.Color = Best >= 3.0f ? XWColors::GoldHi : Best >= 2.0f ? XWColors::Gold : Best >= 1.0f ? XWColors::Paper : XWColors::PaperDim;
	}
}

void AXWDemoPlayerController::EndPlacement()
{
	ClosePlaceConfirm();
	if (!bPlacing) { return; }
	bPlacing = false;
	if (MapHighlights.IsValid())
	{
		MapHighlights->TileFills.Reset();
		MapHighlights->Markers.Reset();
	}
	ApplyLens();   // 透镜开着就画回来（E-1）
}

TArray<FString> AXWDemoPlayerController::PlacementWarnings(int32 Tile) const
{
	TArray<FString> Out;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !World->GetGrid().IsValidIndex(Tile)) { return Out; }
	if (World->GetMap().GetTile(Tile).Improvement.IsValid()) { Out.Add(XWText::Str(TEXT("Demo.PlaceRemovesImprovement"))); }
	TArray<FCityHandle> Cities;
	World->GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* C = World->GetCities().Find(H);
		bool bWorked = false;
		if (C) { for (const TPair<FPersonHandle, int32>& W : C->WorkAssignments) { if (W.Value == Tile) { bWorked = true; break; } } }
		if (bWorked)
		{
			Out.Add(XWText::Str(TEXT("Demo.PlaceStopsWork")));
			break;
		}
	}
	return Out;
}

void AXWDemoPlayerController::FillPlacementLines()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const int32 Hover = MapHighlights.IsValid() ? MapHighlights->Hover : INDEX_NONE;
	const FCity* City = World ? World->GetCities().Find(PlaceEntry.Command.City.IsSet() ? PlaceEntry.Command.City : CityPanelData.City) : nullptr;   // 出城的指令不带城（A-8d）
	if (!City || Hover == INDEX_NONE) { return; }
	if (PlaceEntry.bAim)   // 城出手（A-8e）：同人的战斗预览
	{
		if (!PlaceEntry.PlaceTiles.Contains(Hover)) { return; }
		const FPersonHandle Shooter = XWCityDefense::GetShooter(*World, PlaceEntry.Command.City);
		for (FPersonHandle H : World->GetOccupancy().GetPeopleAt(Hover))
		{
			const FPerson* T = World->GetEntities().FindPerson(H);
			if (!T || !T->IsStanding() || T->Civilization == City->Civilization) { continue; }
			FXWWorld* Sim = GetDemoMode() ? GetDemoMode()->GetSimWorldForDev() : nullptr;   // 预览要可写的世界（同人的战斗预览），不改状态
			const float Damage = Sim ? XWCombat::PreviewHit(*Sim, Shooter, H, 1.0f, /*bStrategy*/ false) : 0.0f;
			const float Health = XWCombat::GetHealth(*T, World->CombatParams);
			BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.CityStrikePreview"), TEXT("Damage"), XWText::Num(Damage)));
			BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.HitPreview"), TEXT("Name"), FText::FromString(T->Name), TEXT("From"), XWText::Num(Health), TEXT("To"), XWText::Num(FMath::Max(0.0f, Health - Damage))));
			BattlePreviewLines.Add(XWText::Str(TEXT("Demo.SkillsNotCounted")));
			break;
		}
		return;
	}
	if (PlaceEntry.bLeave)   // 出城（A-8d）
	{
		if (PlaceEntry.PlaceTiles.Contains(Hover)) { BattlePreviewLines.Add(XWText::Str(TEXT("Demo.LeaveHere"))); }
		return;
	}
	if (PlaceEntry.bWork)   // 耕…（E-7e）：这一格的产出；有人在耕写两人对调
	{
		if (!PlaceEntry.PlaceTiles.Contains(Hover)) { return; }
		const FCivilization* Civ = World->GetEntities().FindCivilization(City->Civilization);
		const FCivilizationProgress NoProgress;
		BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.WorkThis"), TEXT("Yields"), FText::FromString(XWData::FormatYields(FYieldTable::GetPlaceholder().ComputeTileYields(World->GetMap(), Hover, Civ ? &Civ->Progress : &NoProgress)))));
		for (const TPair<FPersonHandle, int32>& W : City->WorkAssignments)
		{
			const FPerson* Q = W.Value == Hover ? World->GetEntities().FindPerson(W.Key) : nullptr;
			if (Q && W.Key != PlaceEntry.Command.Issuer) { BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.SwapWorker"), TEXT("Name"), FText::FromString(Q->Name))); }
		}
		return;
	}
	if (PlaceEntry.PlaceTiles.Contains(Hover))
	{
		BattlePreviewLines.Add(XWText::Str(TEXT("Demo.CanPlaceHere")));
		if (PlaceEntry.PlaceWonder.IsNone())
		{
			TArray<FAdjacencyBreakdownEntry> Breakdown;
			const FYields Y = PreviewAdjacency(*World, PlaceEntry.PlaceDistrict, PlaceEntry.Command.City, Hover, &Breakdown);
			FString Sum;
			for (int32 I = 0; I < (int32)EYieldType::Num; ++I) { if (Y.Get((EYieldType)I) != 0.0f) { Sum += FString::Printf(TEXT("%s%s %+.0f"), Sum.IsEmpty() ? TEXT("") : TEXT(" · "), GetYieldName((EYieldType)I), Y.Get((EYieldType)I)); } }
			BattlePreviewLines.Add(Sum.IsEmpty() ? XWText::Str(TEXT("CityPanel.AdjacencyNone")) : XWText::Fmt(TEXT("CityPanel.Adjacency"), TEXT("Bonus"), FText::FromString(Sum)));
			for (const FAdjacencyBreakdownEntry& B : Breakdown)
			{
				if (B.Amount == 0.0f) { continue; }
				BattlePreviewLines.Add(FString::Printf(TEXT("  %s × %d → %s %+.1f"), GetAdjacencySourceName(B.Source), B.Count, GetYieldName(B.Yield), B.Amount));
			}
		}
		BattlePreviewLines.Append(PlacementWarnings(Hover));
		return;
	}
	if (World->GetGrid().GetDistance(City->CenterTile, Hover) > World->CityParams.WorkRadius) { return; }   // 工作范围（3 环）以内才说原因（用户定甲）
	FXWCommand C = PlaceEntry.Command;
	C.Tile = Hover;
	const FCommandResult Check = XWCommand::Check(*World, C);
	BattlePreviewLines.Add(XWText::Fmt(TEXT("Demo.CannotPlace"), TEXT("Reason"), FText::FromString(Check.bOk ? XWText::Str(TEXT("Demo.NotInObservation")) : Check.Text)));
}

void AXWDemoPlayerController::OnPlacementClick(int32 Tile)
{
	if (!bPlacing || Tile == INDEX_NONE) { return; }
	if (!PlaceEntry.PlaceTiles.Contains(Tile))
	{
		const AXWDemoGameMode* Mode = GetDemoMode();
		const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
		FXWCommand C = PlaceEntry.Command;
		C.Tile = Tile;
		const FCommandResult Check = World ? XWCommand::Check(*World, C) : FCommandResult();
		ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.CannotPlaceTile")), TEXT("Reason"), FText::FromString(Check.Text)), true);   // 不退出放置模式
		return;
	}
	const TArray<FString> Warnings = (PlaceEntry.bLeave || PlaceEntry.bAim || PlaceEntry.bWork) ? TArray<FString>() : PlacementWarnings(Tile);   // 出城、城出手没有后果要确认
	if (Warnings.Num() == 0) { IssuePlacement(Tile); return; }
	// 有后果：先确认（用户 2026-10-09 定甲）
	ClosePlaceConfirm();
	PlaceConfirmTile = Tile;
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	PlaceConfirmRoot = SNew(SXWConfirmDialog)
		.Title(XWText::Get(TEXT("Demo.PlaceConfirmTitle")))
		.Message(FText::FromString(FString::Join(Warnings, TEXT("\n"))))
		.ConfirmText(XWText::Get(TEXT("Demo.PlaceConfirmOk")))
		.OnConfirm_Lambda([WeakThis]() { if (WeakThis.IsValid()) { const int32 T = WeakThis->PlaceConfirmTile; WeakThis->ClosePlaceConfirm(); WeakThis->IssuePlacement(T); } })
		.OnCancel_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePlaceConfirm(); } });
	if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->AddViewportWidgetContent(PlaceConfirmRoot.ToSharedRef(), ZOrderCapitalConfirm); }
}

void AXWDemoPlayerController::ClosePlaceConfirm()
{
	RemoveWidget(PlaceConfirmRoot);
	PlaceConfirmTile = INDEX_NONE;
	PendingConfirm = nullptr;
	PendingConfirmText.Reset();
}

void AXWDemoPlayerController::OpenConfirm(const FText& Title, const FString& Message, const FText& OkText, TFunction<void()> OnOk)
{
	ClosePlaceConfirm();
	PendingConfirm = MoveTemp(OnOk);
	PendingConfirmText = Message;
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	PlaceConfirmRoot = SNew(SXWConfirmDialog)
		.Title(Title)
		.Message(FText::FromString(Message))
		.ConfirmText(OkText)
		.OnConfirm_Lambda([WeakThis]() { if (WeakThis.IsValid()) { TFunction<void()> F = MoveTemp(WeakThis->PendingConfirm); WeakThis->ClosePlaceConfirm(); if (F) { F(); } } })
		.OnCancel_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePlaceConfirm(); } });
	if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->AddViewportWidgetContent(PlaceConfirmRoot.ToSharedRef(), ZOrderCapitalConfirm); }
}

void AXWDemoPlayerController::IssuePlacement(int32 Tile)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCity* City = World ? World->GetCities().Find(PlaceEntry.Command.City.IsSet() ? PlaceEntry.Command.City : CityPanelData.City) : nullptr;   // 出城的指令不带城（A-8d）
	if (!City) { EndPlacement(); return; }
	FXWCommand C = PlaceEntry.Command;
	C.Tile = Tile;
	const FString Label = PlaceEntry.Label;
	const FCommandResult Result = Mode->IssuePlayerCommand(C, City->Civilization);
	ShowToast(FText::FromString(Result.bOk ? (PlaceEntry.bAim ? XWText::Str(TEXT("Demo.CityStruck")) : XWText::Fmt(PlaceEntry.bLeave ? TEXT("Demo.LeftCity") : PlaceEntry.bWork ? TEXT("Demo.WorkStarted") : TEXT("Demo.Queued"), TEXT("Name"), FText::FromString(Label.Left(Label.Find(TEXT(" · ")))))) : Result.Text), !Result.bOk);
	if (!Result.bOk) { return; }   // 没成：留在放置模式
	EndPlacement();
	Mode->RefreshViewForDev();
	RefreshCityPanel(true);
}

FString AXWDemoPlayerController::PlaceAtForDev(int32 Tile, bool bConfirm)
{
	if (!bPlacing) { return TEXT("not in placement mode (click a district or wonder with XW.City.Panel n first)"); }
	OnPlacementClick(Tile);
	if (PlaceConfirmRoot.IsValid())
	{
		if (!bConfirm) { return TEXT("confirm dialog shown (add confirm to click queue)"); }
		const int32 T = PlaceConfirmTile;
		ClosePlaceConfirm();
		IssuePlacement(T);
	}
	return bPlacing ? TEXT("still in placement mode (cannot place on this tile? see the hint bar)") : TEXT("queued, left placement mode");
}

// ---------------------------------------------------------------------------
// 顶栏（玩家介入 A-9a）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::RefreshTopBar()
{
	const double Now = FPlatformTime::Seconds();
	if (TopBarAt >= 0.0 && Now - TopBarAt < 0.5) { return; }   // 每 0.5 秒按世界重算
	TopBarAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { TopBarData = FXWTopBarData(); return; }
	XWTopBar::Build(*World, Civ, TopBarData);
	RefreshLeaderBar();   // 领袖条跟顶栏一起每 0.5 秒重算（E-4c）
}

// ---------------------------------------------------------------------------
// 星位图（玩家介入 A-9b）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenStarChart(int32 Tree)
{
	if (WebUI.IsValid()) { RefreshStarChart(true); WebUI->Call(TEXT("open"), FString::Printf(TEXT("\"stars\",%d"), Tree)); return; }   // 三维星位图（网页，L9c 界面统一更新 U7）；网页层关着才用旧面板
	if (!GEngine || !GEngine->GameViewport) { return; }
	RefreshStarChart(true);
	if (!StarChartData.bValid) { return; }
	if (!bStarChartOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		StarChartRoot = SNew(SXWStarChart)
			.DataGetter([WeakThis]() -> const FXWStarChartData* { return WeakThis.IsValid() ? &WeakThis->StarChartData : nullptr; })
			.FocusTree(Tree)
			.OnPick_Lambda([WeakThis](FName Id) { if (WeakThis.IsValid()) { WeakThis->OnStarPick(Id); } })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseStarChart(); } });
		GEngine->GameViewport->AddViewportWidgetContent(StarChartRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bStarChartOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();   // 焦点给星位图（Esc 关）；上面压着布告就先给布告
}

void AXWDemoPlayerController::CloseStarChart()
{
	if (!bStarChartOpen) { return; }
	bStarChartOpen = false;
	RemoveWidget(StarChartRoot);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::RefreshStarChart(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && StarChartAt >= 0.0 && Now - StarChartAt < 0.5) { return; }
	StarChartAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { StarChartData = FXWStarChartData(); return; }
	XWStarChart::Build(*World, Civ, StarChartData);
}

void AXWDemoPlayerController::OnStarPick(FName NodeId)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	FXWCommand C;
	C.Verb = ECommandVerb::SetResearch;
	C.Issuer = World->GetKingOf(Civ);
	C.Id = NodeId;
	const FProgressNode* Node = World->GetTrees().FindNode(NodeId);
	const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
	ShowToast(FText::FromString(Result.bOk ? XWText::Fmt(TEXT("Demo.Researching"), TEXT("Node"), FText::FromString(Node ? Node->DisplayName : NodeId.ToString())) : Result.Text), !Result.bOk);
	RefreshStarChart(true);
	TopBarAt = -1.0;
}

// ---------------------------------------------------------------------------
// 透镜（玩家介入 E-1）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::SetLens(EXWLens InLens)
{
	Lens = InLens;
	if (Lens == EXWLens::None) { LensData = FXWLensData(); ClearLensDrawing(); return; }
	RefreshLens(true);
}

void AXWDemoPlayerController::RefreshLens(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && LensAt >= 0.0 && Now - LensAt < 0.5) { return; }
	LensAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { LensData = FXWLensData(); ClearLensDrawing(); return; }
	XWLens::Build(*World, Civ, Lens, LensData);
	ApplyLens();
}

void AXWDemoPlayerController::ClearLensDrawing()
{
	if (!MapHighlights.IsValid()) { return; }
	for (const FName& Id : LensRingIds) { MapHighlights->ClearRange(Id); }
	LensRingIds.Reset();
	if (!bPlacing && !bCapitalPicking) { MapHighlights->TileFills.Reset(); MapHighlights->Markers.Reset(); }
}

void AXWDemoPlayerController::ApplyLens()
{
	if (!MapHighlights.IsValid() || bPlacing || bCapitalPicking) { return; }   // 放置模式、选首都自己占着填色
	ClearLensDrawing();
	if (Lens == EXWLens::None) { return; }
	MapHighlights->TileFills = LensData.Fills;
	MapHighlights->Markers = LensData.Markers;
	for (const FXWLensRing& R : LensData.Rings)
	{
		MapHighlights->SetRange(R.Id, R.Tiles, R.Color, /*bFill*/ false, 1.6f);
		LensRingIds.Add(R.Id);
	}
}

FString AXWDemoPlayerController::DescribeLensForDev()
{
	if (Lens != EXWLens::None) { RefreshLens(true); }
	FString S = FString::Printf(TEXT("Lens: %s | filled %d tiles / %d labels / %d rings / %d hover tiles"), GetLensId(Lens), LensData.Fills.Num(), LensData.Markers.Num(), LensData.Rings.Num(), LensData.Hover.Num());
	int32 Shown = 0;
	for (const FXWHighlightMarker& M : LensData.Markers)
	{
		if (++Shown > 12) { break; }
		S += FString::Printf(TEXT("\n  tile %d: %s"), M.Tile, *M.Label);
		if (const TArray<FString>* L = LensData.Hover.Find(M.Tile)) { S += TEXT(" | ") + FString::Join(*L, TEXT("; ")); }
	}
	return S;
}

// ---------------------------------------------------------------------------
// 献祭与神谕面板（玩家介入 D-6b）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenOraclePanel()
{
	if (!GEngine || !GEngine->GameViewport) { return; }
	if (WebUI.IsValid()) { WebUI->Call(TEXT("open"), TEXT("\"oracle\"")); return; }   // 神谕全屏页（网页，L9a-5）；网页层关着才用旧面板
	RefreshOraclePanel(true);
	if (!OracleData.bValid) { return; }
	if (!bOracleOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		OracleRoot = SNew(SXWOraclePanel)
			.DataGetter([WeakThis]() -> const FXWOraclePanelData* { return WeakThis.IsValid() ? &WeakThis->OracleData : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseOraclePanel(); } })
			.OnHost_Lambda([WeakThis](FString Key, int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnOracleHost(Key, Index); } })
			.OnLuxury_Lambda([WeakThis](FName Id) { if (WeakThis.IsValid()) { WeakThis->OnOracleLuxury(Id); } })
			.OnIssue_Lambda([WeakThis](int32 V, int32 O) { if (WeakThis.IsValid()) { WeakThis->OnOracleIssue(V, O); } });
		GEngine->GameViewport->AddViewportWidgetContent(OracleRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bOracleOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();   // 焦点给面板（Esc 关）；上面压着布告就先给布告
}

void AXWDemoPlayerController::CloseOraclePanel()
{
	if (!bOracleOpen) { return; }
	bOracleOpen = false;
	RemoveWidget(OracleRoot);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::RefreshOraclePanel(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && OracleAt >= 0.0 && Now - OracleAt < 0.5) { return; }
	OracleAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { OracleData = FXWOraclePanelData(); return; }
	XWOraclePanel::Build(*World, Civ, OracleSel, OracleData);
}

FString AXWDemoPlayerController::DescribeOraclePanelForDev()
{
	RefreshOraclePanel(true);
	FString S = OracleData.Header + TEXT("\n") + FString::Join(OracleData.OracleLines, TEXT("\n")) + TEXT("\n") + FString::Join(OracleData.RunLines, TEXT("\n"));
	if (!OracleData.Notice.IsEmpty()) { S += TEXT("\n") + OracleData.Notice; }
	for (int32 V = 0; V < OracleData.Victims.Num(); ++V)
	{
		const FXWOracleVictim& Row = OracleData.Victims[V];
		S += FString::Printf(TEXT("\n[%d] %s | host: %s"), V, *Row.Title, Row.HostNames.IsValidIndex(Row.HostIndex) ? *FString::Printf(TEXT("%s (%d / %d)"), *Row.HostNames[Row.HostIndex], Row.HostIndex, Row.HostNames.Num()) : TEXT("none"));
		for (int32 O = 0; O < Row.Options.Num(); ++O)
		{
			const FXWOracleOption& B = Row.Options[O];
			S += FString::Printf(TEXT("\n    (%d) %s · %s%s%s"), O, *B.Label, *B.Detail, B.bOracle ? TEXT(" / matches oracle") : TEXT(""), B.bEnabled ? TEXT(" | clickable") : *(TEXT(" | disabled: ") + B.Why));
		}
	}
	for (const FXWOracleLuxury& L : OracleData.Luxuries) { S += FString::Printf(TEXT("\nluxury %s (%s) x%d%s%s"), *L.Name, *L.Id.ToString(), L.Count, L.bChecked ? TEXT(" checked") : TEXT(""), L.bEnabled ? TEXT("") : TEXT(" disabled")); }
	return S;
}

void AXWDemoPlayerController::OnOracleHost(const FString& Key, int32 HostIndex)
{
	const FXWOracleVictim* V = OracleData.Victims.FindByPredicate([&Key](const FXWOracleVictim& X) { return X.Key == Key; });
	if (V && V->Hosts.IsValidIndex(HostIndex)) { OracleSel.Hosts.Add(Key, V->Hosts[HostIndex]); }
	RefreshOraclePanel(true);
}

void AXWDemoPlayerController::OnOracleLuxury(FName Id)
{
	if (OracleSel.Luxuries.Contains(Id)) { OracleSel.Luxuries.Remove(Id); }
	else
	{
		OracleSel.Luxuries.Add(Id);   // 献祭附带奇珍 L5b 删了，面板不再列奇珍
	}
	RefreshOraclePanel(true);
}

void AXWDemoPlayerController::OnOracleIssue(int32 VictimIndex, int32 OptionIndex)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !OracleData.Victims.IsValidIndex(VictimIndex) || !OracleData.Victims[VictimIndex].Options.IsValidIndex(OptionIndex)) { return; }
	const FXWOracleVictim V = OracleData.Victims[VictimIndex];
	const FXWOracleOption O = V.Options[OptionIndex];
	TArray<FName> Lux;
	for (const FXWOracleLuxury& L : OracleData.Luxuries) { if (L.bChecked) { Lux.Add(L.Id); } }
	const FXWCommand C = XWOraclePanel::MakeCommand(*World, V, O, Lux);
	const FString What = XWText::Fmt(TEXT("Demo.RitualWhat"), TEXT("Ritual"), FText::FromString(O.Label), TEXT("Victim"), FText::FromString(V.Title.Left(V.Title.Find(*XWText::Str(TEXT("Common.ParenOpen"))))));
	if (!V.bOwnPerson) { IssueOracleCommand(C, What); return; }
	// 本国的人：先确认（D-6c，用户定）
	FString Message = XWText::Fmt(TEXT("Demo.SacrificeOwn"), TEXT("Name"), FText::FromString(V.Title.Left(V.Title.Find(*XWText::Str(TEXT("Common.ParenOpen"))))));
	if (V.bProtagonist) { Message += TEXT("\n") + XWText::Str(TEXT("Demo.SacrificeProtagonist")); }
	if (V.bKing) { Message += TEXT("\n") + XWText::Str(TEXT("Demo.SacrificeKing")); }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	OpenConfirm(XWText::Get(TEXT("Demo.SacrificeOwnTitle")), Message, XWText::Get(TEXT("Demo.SacrificeOwnOk")),
		[WeakThis, C, What]() { if (WeakThis.IsValid()) { WeakThis->IssueOracleCommand(C, What); } });
}

void AXWDemoPlayerController::IssueOracleCommand(const FXWCommand& Command, const FString& What)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	const FCommandResult Result = Mode->IssuePlayerCommand(Command, Civ);
	ShowToast(FText::FromString(Result.bOk ? FString::Printf(TEXT("%s · %s"), *What, *Result.Text) : Result.Text), !Result.bOk);
	if (Result.bOk) { OracleSel.Luxuries.Reset(); }   // 奇珍跟着这一场献上了
	RefreshOraclePanel(true);
	TopBarAt = -1.0;
}

// ---------------------------------------------------------------------------
// 政令面板（玩家介入 E-3b）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenPolicyPanel(int32 Page)
{
	if (!GEngine || !GEngine->GameViewport) { return; }
	// 奏章页换成网页的全屏奏章（L9a-3）：所有入口（朝政入口、通知、下一个事件、开发命令）都走这里
	if (Page == 3 && WebUI.IsValid()) { WebUI->Call(TEXT("open"), TEXT("\"memorials\"")); return; }
	if (WebUI.IsValid()) { PolicySel.Page = 0; PolicySel.ReplaceHolder = FPersonHandle(); WebUI->Call(TEXT("open"), TEXT("\"regime\"")); return; }   // 体制与朝廷页（网页，L9a-8，一页看全）
	PolicySel.Page = FMath::Clamp(Page, 0, 3);
	PolicySel.ReplaceHolder = FPersonHandle();
	RefreshPolicyPanel(true);
	if (!PolicyData.bValid) { return; }
	if (!bPolicyOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		PolicyRoot = SNew(SXWPolicyPanel)
			.DataGetter([WeakThis]() -> const FXWPolicyPanelData* { return WeakThis.IsValid() ? &WeakThis->PolicyData : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePolicyPanel(); } })
			.OnPage_Lambda([WeakThis](int32 I) { if (WeakThis.IsValid()) { WeakThis->OnPolicyPage(I); } })
			.OnRegime_Lambda([WeakThis](int32 I) { if (WeakThis.IsValid()) { WeakThis->OnPolicyRegime(I); } })
			.OnMethod_Lambda([WeakThis](int32 L, int32 I) { if (WeakThis.IsValid()) { WeakThis->OnPolicyMethod(L, I); } })
			.OnOfficer_Lambda([WeakThis](int32 I) { if (WeakThis.IsValid()) { WeakThis->OnPolicyOfficer(I); } })
			.OnCandidate_Lambda([WeakThis](int32 I) { if (WeakThis.IsValid()) { WeakThis->OnPolicyCandidate(I); } })
			.OnMemorial_Lambda([WeakThis](int32 I, int32 Action) { if (WeakThis.IsValid()) { WeakThis->OnPolicyMemorial(I, Action); } });
		GEngine->GameViewport->AddViewportWidgetContent(PolicyRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bPolicyOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();   // 焦点给面板（Esc 关）；上面压着布告就先给布告
}

void AXWDemoPlayerController::ClosePolicyPanel()
{
	if (!bPolicyOpen) { return; }
	bPolicyOpen = false;
	RemoveWidget(PolicyRoot);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::RefreshPolicyPanel(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && PolicyAt >= 0.0 && Now - PolicyAt < 0.5) { return; }
	PolicyAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { PolicyData = FXWPolicyPanelData(); return; }
	XWPolicyPanel::Build(*World, Civ, PolicySel, PolicyData);
}

FString AXWDemoPlayerController::DescribePolicyPanelForDev()
{
	RefreshPolicyPanel(true);
	FString S = PolicyData.Header + FString::Printf(TEXT(" | page %s"), PolicyData.Page == 0 ? TEXT("polity") : PolicyData.Page == 1 ? TEXT("methods") : TEXT("church"));
	if (!PolicyData.PriceLine.IsEmpty()) { S += TEXT("\n") + PolicyData.PriceLine; }
	if (!PolicyData.Notice.IsEmpty()) { S += TEXT("\n") + PolicyData.Notice; }
	auto Print = [&S](const TArray<FXWPolicyChoice>& List)
	{
		for (const FXWPolicyChoice& C : List)
		{
			S += FString::Printf(TEXT("\n  %s%s | %s | '%s'%s"), C.bCurrent ? TEXT("★") : TEXT(""), *C.Title, *FString::Join(C.Lines, TEXT(" / ")), *C.Button, C.bEnabled ? TEXT(" clickable") : *(TEXT(" disabled: ") + C.Why));
		}
	};
	if (PolicyData.Page == 0)
	{
		if (!PolicyData.ReplaceTitle.IsEmpty()) { S += TEXT("\n") + PolicyData.ReplaceTitle; Print(PolicyData.Candidates); }
		S += TEXT("\n-- officers"); Print(PolicyData.Officers);
		S += TEXT("\n-- regimes"); Print(PolicyData.Regimes);
	}
	else if (PolicyData.Page == 1) { for (const FXWMethodGroupView& L : PolicyData.Methods) { S += TEXT("\n") + L.Title; Print(L.Choices); } }
	else
	{
		for (const FString& L : PolicyData.ChurchLines) { S += TEXT("\n") + L; }
		for (const FXWChurchSectView& V : PolicyData.Sects) { S += TEXT("\n") + V.Title + TEXT(" | ") + FString::Join(V.Lines, TEXT(" / ")); }
	}
	return S;
}

void AXWDemoPlayerController::OnPolicyMemorial(int32 Index, int32 Action)
{
	// 奏章页（第一版落地 L3c）：0 准（只阅的是阅）/ 1 驳 / 2 留中 / 3 看心声
	if (!PolicyData.Memorials.IsValidIndex(Index)) { return; }
	const FXWMemorialView M = PolicyData.Memorials[Index];
	FXWCommand C;
	C.Slot = M.Id;
	if (Action == 3) { C.Verb = ECommandVerb::ReadInner; }
	else
	{
		C.Verb = ECommandVerb::Rescript;
		C.Id = Action == 0 ? (M.bReadOnly ? FName(TEXT("Read")) : FName(TEXT("Approve"))) : Action == 1 ? FName(TEXT("Reject")) : FName(TEXT("Hold"));
	}
	IssuePolicyCommand(C, M.Title);
}

void AXWDemoPlayerController::OnPolicyPage(int32 Page)
{
	PolicySel.Page = FMath::Clamp(Page, 0, 3);
	PolicySel.ReplaceHolder = FPersonHandle();
	RefreshPolicyPanel(true);
}

void AXWDemoPlayerController::OnPolicyOfficer(int32 Index)
{
	PolicySel.ReplaceHolder = PolicyData.Officers.IsValidIndex(Index) ? PolicyData.Officers[Index].Person : FPersonHandle();   // -1 = 取消
	RefreshPolicyPanel(true);
}

void AXWDemoPlayerController::OnPolicyCandidate(int32 Index)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet() || !PolicyData.Candidates.IsValidIndex(Index)) { return; }
	const FXWPolicyChoice C = PolicyData.Candidates[Index];
	const FXWCommand Cmd = XWPolicyPanel::MakeReplaceCommand(*World, Civ, PolicySel.ReplaceHolder, C.Person);
	PolicySel.ReplaceHolder = FPersonHandle();
	IssuePolicyCommand(Cmd, XWText::Fmt(TEXT("Demo.ReplaceWhat"), TEXT("Name"), FText::FromString(C.Title)));
}

bool AXWDemoPlayerController::ClickPolicyChoiceForDev(const FString& IdOrName)
{
	RefreshPolicyPanel(true);
	auto Match = [&IdOrName](const FXWPolicyChoice& C) { return C.Id.ToString() == IdOrName || C.Title == IdOrName || C.Title.StartsWith(IdOrName + TEXT(" ")); };
	const int32 G = PolicyData.Regimes.IndexOfByPredicate(Match);
	if (PolicyData.Page == 0 && G != INDEX_NONE) { OnPolicyRegime(G); return true; }
	for (int32 L = 0; PolicyData.Page == 1 && L < PolicyData.Methods.Num(); ++L)   // 方略与圣训（5c；5e 起是第 2 页）：Id 或名字
	{
		const int32 I = PolicyData.Methods[L].Choices.IndexOfByPredicate([&IdOrName](const FXWPolicyChoice& C) { return C.Id.ToString() == IdOrName || C.Title == IdOrName; });
		if (I != INDEX_NONE) { OnPolicyMethod(L, I); return true; }
	}
	return false;
}

void AXWDemoPlayerController::OnPolicyRegime(int32 Index)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet() || !PolicyData.Regimes.IsValidIndex(Index)) { return; }
	const FXWPolicyChoice C = PolicyData.Regimes[Index];
	const FXWCommand Cmd = XWPolicyPanel::MakeRegimeCommand(*World, Civ, C.Id);
	const FString What = XWText::Fmt(TEXT("Demo.RegimeSwapWhat"), TEXT("Name"), FText::FromString(C.Title));
	if (!C.bConfirm) { IssuePolicyCommand(Cmd, What); return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);   // 换体制：冷却里加成停掉，先确认（5b）
	OpenConfirm(XWText::Get(TEXT("Demo.RegimeSwapTitle")),
		XWText::Fmt(TEXT("Demo.RegimeSwapConfirm"), TEXT("Name"), FText::FromString(C.Title), TEXT("Turns"), XWText::Int(World->RegimeParams.SwitchCooldownTurns)),
		XWText::Get(TEXT("Demo.RegimeSwapOk")),
		[WeakThis, Cmd, What]() { if (WeakThis.IsValid()) { WeakThis->IssuePolicyCommand(Cmd, What); } });
}

void AXWDemoPlayerController::OnPolicyMethod(int32 Layer, int32 Index)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet() || !PolicyData.Methods.IsValidIndex(Layer) || !PolicyData.Methods[Layer].Choices.IsValidIndex(Index)) { return; }
	const FXWPolicyChoice C = PolicyData.Methods[Layer].Choices[Index];
	const FXWCommand Cmd = XWPolicyPanel::MakeMethodCommand(*World, Civ, C.Id);
	const FString Name = C.Title;
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	OpenConfirm(XWText::Get(TEXT("Demo.MethodTitle")), XWText::Fmt(TEXT("Demo.MethodConfirm"), TEXT("Name"), FText::FromString(Name)), XWText::Get(TEXT("Demo.MethodOk")),
		[WeakThis, Cmd, Name]() { if (WeakThis.IsValid()) { WeakThis->IssuePolicyCommand(Cmd, XWText::Fmt(TEXT("Demo.MethodWhat"), TEXT("Name"), FText::FromString(Name))); } });
}

void AXWDemoPlayerController::IssuePolicyCommand(const FXWCommand& Command, const FString& What)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	const FCommandResult Result = Mode->IssuePlayerCommand(Command, Civ);
	ShowToast(FText::FromString(Result.bOk ? FString::Printf(TEXT("%s · %s"), *What, *Result.Text) : Result.Text), !Result.bOk);
	RefreshPolicyPanel(true);
	TopBarAt = -1.0;
}

// ---------------------------------------------------------------------------
// 领袖条与外交面板（玩家介入 E-4c）
// ---------------------------------------------------------------------------

const FSlateBrush* AXWDemoPlayerController::GetPortraitBrush(FPersonHandle Person)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
	if (!World || !Person.IsSet() || !GetWorld()) { return nullptr; }
	if (!IsValid(PortraitStudio))
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		PortraitStudio = GetWorld()->SpawnActor<AXWPortraitStudio>(AXWPortraitStudio::StaticClass(), FTransform::Identity, Params);
		if (!IsValid(PortraitStudio)) { return nullptr; }
	}
	return PortraitStudio->GetPortrait(*World, Person);
}

void AXWDemoPlayerController::RefreshLeaderBar()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { LeaderBarData = FXWLeaderBarData(); return; }
	XWDiploPanel::BuildLeaderBar(*World, Civ, LeaderBarData);
	CheckLeaderMoments(*World, Civ);   // 初次认识、被宣战（E-4d）
}

void AXWDemoPlayerController::OpenDiploPanel(FCivilizationHandle Target, const FString& Moment)
{
	if (!GEngine || !GEngine->GameViewport || !Target.IsSet()) { return; }
	DiploCiv = Target;
	if (const AXWDemoGameMode* M = GetDemoMode(); M && M->GetSimWorld())   // 对方开口说一句（E-4d）
	{
		DiploLine = XWLeaderLines::Pick(*M->GetSimWorld(), Moment, Target, XWYogStart::FindYogCivilization(*M->GetSimWorld()));
	}
	RefreshDiploPanel(true);
	if (!DiploData.bValid) { return; }
	if (WebUI.IsValid()) { WebUI->Call(TEXT("open"), TEXT("\"diplo\"")); WebUI->RefreshSoon(); return; }   // 外交页（网页，L9a-9）
	if (!bDiploOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		DiploRoot = SNew(SXWDiploPanel)
			.DataGetter([WeakThis]() -> const FXWDiploPanelData* { return WeakThis.IsValid() ? &WeakThis->DiploData : nullptr; })
			.PortraitGetter([WeakThis](FPersonHandle H) -> const FSlateBrush* { return WeakThis.IsValid() ? WeakThis->GetPortraitBrush(H) : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseDiploPanel(); } })
			.OnAction_Lambda([WeakThis](int32 I) { if (WeakThis.IsValid()) { WeakThis->OnDiploAction(I); } });
		GEngine->GameViewport->AddViewportWidgetContent(DiploRoot.ToSharedRef(), ZOrderPauseMenu - 5);
		bDiploOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();   // 焦点给面板（Esc 关）；上面压着布告就先给布告
}

void AXWDemoPlayerController::CloseDiploPanel()
{
	if (!bDiploOpen) { return; }
	bDiploOpen = false;
	RemoveWidget(DiploRoot);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::RefreshDiploPanel(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && DiploAt >= 0.0 && Now - DiploAt < 0.5) { return; }
	DiploAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Civ.IsSet()) { DiploData = FXWDiploPanelData(); return; }
	XWDiploPanel::Build(*World, Civ, DiploCiv, DiploData);
	DiploData.LeaderLine = DiploLine;
}

FString AXWDemoPlayerController::DescribeDiploPanelForDev()
{
	RefreshDiploPanel(true);
	RefreshLeaderBar();
	FString S = FString::Printf(TEXT("leader bar: %d"), LeaderBarData.Entries.Num());
	for (const FXWLeaderEntry& E : LeaderBarData.Entries) { S += TEXT("\n  ") + E.Tooltip; }
	if (IsValid(PortraitStudio)) { S += TEXT("\n") + PortraitStudio->Describe(); }
	if (DiploData.bValid) { S += TEXT("\n") + XWDiploPanel::Describe(DiploData); }
	return S;
}

void AXWDemoPlayerController::OnDiploAction(int32 Index)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	const TArray<FXWDiploAction>& List = Index >= 200 ? DiploData.DealAnswers : Index >= 100 ? DiploData.PeaceAnswers : DiploData.Actions;
	const int32 I = Index >= 200 ? Index - 200 : Index >= 100 ? Index - 100 : Index;
	if (!List.IsValidIndex(I)) { return; }
	const FXWDiploAction A = List[I];
	if (A.Verb == ECommandVerb::ProposeDeal) { OpenDealTable(DiploCiv, A.bFlag); return; }   // 交易 / 索要：开谈判桌（E-4d）
	if (Index >= 200) { OpenIncomingDeal(DiploCiv); return; }                              // 看交易（E-4d）
	const FXWCommand Cmd = XWDiploPanel::MakeCommand(*World, Civ, DiploCiv, A);
	const FString What = FString::Printf(TEXT("%s · %s"), *DiploData.Title, *A.Label);
	if (A.ConfirmText.IsEmpty()) { IssueDiploCommand(Cmd, What); return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);   // 宣战先确认（E-4c 用户定）
	OpenConfirm(FText::FromString(A.Label + XWText::Str(TEXT("Common.QuestionMark"))), A.ConfirmText, FText::FromString(A.Label),
		[WeakThis, Cmd, What]() { if (WeakThis.IsValid()) { WeakThis->IssueDiploCommand(Cmd, What); } });
}

void AXWDemoPlayerController::IssueDiploCommand(const FXWCommand& Command, const FString& What)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!Civ.IsSet()) { return; }
	const FCommandResult Result = Mode->IssuePlayerCommand(Command, Civ);
	ShowToast(FText::FromString(Result.bOk ? FString::Printf(TEXT("%s · %s"), *What, *Result.Text) : Result.Text), !Result.bOk);
	if (Result.bOk)   // 对方的反应（E-4d）
	{
		const TCHAR* Moment = Command.Verb == ECommandVerb::FormalWar || Command.Verb == ECommandVerb::SurpriseWar || Command.Verb == ECommandVerb::HolyWar ? TEXT("WeDeclaredWar")
			: Command.Verb == ECommandVerb::AcceptPeace ? TEXT("Reply.Accept") : Command.Verb == ECommandVerb::RejectPeace ? TEXT("Reply.Reject") : nullptr;
		if (Moment) { DiploLine = XWLeaderLines::Pick(*World, Moment, Command.TargetCiv, Civ); }
	}
	RefreshDiploPanel(true);
	RefreshLeaderBar();
	TopBarAt = -1.0;
}

// ---------------------------------------------------------------------------
// 谈判桌与领袖说话（玩家介入 E-4d）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenDealTable(FCivilizationHandle Partner, bool bDemand)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Yog = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Yog.IsSet() || !Partner.IsSet()) { return; }
	DealState = FXWDealTableState();
	DealState.Partner = Partner;
	DealState.bDemand = bDemand;
	DealState.LeaderLine = XWLeaderLines::Pick(*World, TEXT("Greeting"), Partner, Yog);
	ShowDealTable();
}

void AXWDemoPlayerController::OpenIncomingDeal(FCivilizationHandle Partner)
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Yog = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Yog.IsSet() || !XWDealTable::LoadIncoming(*World, Yog, Partner, DealState)) { ShowToast(XWText::Get(TEXT("Demo.NoIncomingDeal")), true); return; }
	ShowDealTable();
}

void AXWDemoPlayerController::ShowDealTable()
{
	if (!GEngine || !GEngine->GameViewport) { return; }
	RefreshDealTable(true);
	if (!DealData.bValid) { return; }
	if (WebUI.IsValid()) { bDealOpen = true; WebUI->Call(TEXT("open"), TEXT("\"deal\"")); WebUI->RefreshSoon(); return; }   // 网页谈判桌（L9a-9 补，用户定现在做）
	if (!bDealOpen)
	{
		TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
		DealRoot = SNew(SXWDealTable)
			.DataGetter([WeakThis]() -> const FXWDealTableData* { return WeakThis.IsValid() ? &WeakThis->DealData : nullptr; })
			.PortraitGetter([WeakThis](FPersonHandle H) -> const FSlateBrush* { return WeakThis.IsValid() ? WeakThis->GetPortraitBrush(H) : nullptr; })
			.OnClose_Lambda([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->CloseDealTable(); } })
			.OnAction_Lambda([WeakThis](int32 Code, int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnDealAction(Code, Index); } });
		GEngine->GameViewport->AddViewportWidgetContent(DealRoot.ToSharedRef(), ZOrderPauseMenu - 4);   // 压在外交面板上面
		bDealOpen = true;
		SetCameraLocked(true);
	}
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::TickBargain()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !GEngine || !GEngine->GameViewport) { CloseBargain(); return; }
	if (bBargainOpen)
	{
		XWBargainCard::Build(*World, BargainData.Person, BargainData);   // 回合过了（条件作废）就关
		if (!BargainData.bValid) { CloseBargain(); }
		return;
	}
	const FPersonHandle Pending = XWBargainCard::FindPending(*World, XWYogStart::FindYogCivilization(*World));
	if (!Pending.IsSet()) { return; }
	XWBargainCard::Build(*World, Pending, BargainData);
	if (!BargainData.bValid) { return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	BargainRoot = SNew(SXWBargainCard)
		.DataGetter([WeakThis]() -> const FXWBargainCardData* { return WeakThis.IsValid() ? &WeakThis->BargainData : nullptr; })
		.OnAnswer_Lambda([WeakThis](bool bAccept) { if (WeakThis.IsValid()) { WeakThis->AnswerBargain(bAccept); } });
	GEngine->GameViewport->AddViewportWidgetContent(BargainRoot.ToSharedRef(), ZOrderPauseMenu - 4);
	bBargainOpen = true;
	SetCameraLocked(true);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::AnswerBargain(bool bAccept)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FPerson* P = World ? World->GetEntities().FindPerson(BargainData.Person) : nullptr;
	if (Mode && P)
	{
		FXWCommand C;
		C.Verb = ECommandVerb::AnswerBargain;
		C.Target = BargainData.Person;
		C.bFlag = bAccept;
		const FCommandResult Result = Mode->IssuePlayerCommand(C, P->Civilization);
		if (!Result.Text.IsEmpty()) { ShowToast(FText::FromString(Result.Text), !Result.bOk); }
	}
	CloseBargain();
}

void AXWDemoPlayerController::CloseBargain()
{
	if (!bBargainOpen) { return; }
	bBargainOpen = false;
	RemoveWidget(BargainRoot);
	BargainData = FXWBargainCardData();
	SetCameraLocked(false);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::CloseDealTable()
{
	if (!bDealOpen) { return; }
	bDealOpen = false;
	RemoveWidget(DealRoot);
	RefreshDiploPanel(true);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::RefreshDealTable(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && DealAt >= 0.0 && Now - DealAt < 0.5) { return; }
	DealAt = Now;
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle Yog = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Yog.IsSet()) { DealData = FXWDealTableData(); return; }
	XWDealTable::Build(*World, Yog, DealState, DealData);
}

FString AXWDemoPlayerController::DescribeDealTableForDev()
{
	RefreshDealTable(true);
	return bDealOpen ? XWDealTable::Describe(DealData) : FString(TEXT("deal table is not open"));
}

void AXWDemoPlayerController::OnDealAction(int32 Code, int32 Index)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	FXWWorld* World = Mode ? Mode->GetSimWorldForDev() : nullptr;
	const FCivilizationHandle Yog = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	if (!World || !Yog.IsSet()) { return; }
	const FCivilizationHandle Partner = DealState.Partner;
	auto Line = [&](const TCHAR* Moment) { return XWLeaderLines::Pick(*World, Moment, Partner, Yog); };
	auto Answer = [&](bool bAccept) -> FCommandResult
	{
		FXWCommand C;
		C.Verb = ECommandVerb::AnswerDeal;
		C.TargetCiv = Partner;
		C.bFlag = bAccept;
		return Mode->IssuePlayerCommand(C, Yog);
	};
	switch (Code)
	{
	case 0: case 1: XWDealTable::AddFromPool(*World, Yog, DealState, Code == 0, Index); DealState.Note.Reset(); break;
	case 2: case 3: XWDealTable::RemoveAt(DealState, Code == 2, Index); DealState.Note.Reset(); break;
	case 12: DealState.Gives.Reset(); DealState.Wants.Reset(); DealState.Note.Reset(); break;
	case 10:   // 提交：对方当场按估价答（E-4a）
	{
		FXWCommand C;
		C.Verb = ECommandVerb::ProposeDeal;
		C.TargetCiv = Partner;
		C.Gives = DealState.Gives;
		C.Wants = DealState.Wants;
		C.bFlag = DealState.bDemand;
		const FCommandResult Proposed = Mode->IssuePlayerCommand(C, Yog);
		if (!Proposed.bOk) { DealState.Note = XWDealTable::DealWhy(XWDiplomacy::CanProposeDeal(*World, Yog, Partner, DealState.Gives, DealState.Wants, DealState.bDemand)); break; }
		FDealValuation V;
		const FCommandResult R = XWRules::AnswerDealNow(*World, Partner, Yog, V);
		if (R.bOk && V.bAccept)
		{
			ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.DealDone")), TEXT("Civ"), FText::FromString(DealData.TheirName)), false);
			DiploLine = Line(TEXT("Deal.Accept"));
			CloseDealTable();
			TopBarAt = -1.0;
			return;
		}
		DealState.LeaderLine = Line(TEXT("Deal.Reject"));
		DealState.Note = XWText::Str(DealState.bDemand ? TEXT("Demo.DemandRejected") : TEXT("Demo.DealRejected"));
		break;
	}
	case 11:   // 让这一交易更公平（E-4a 的还价）
	{
		TArray<FDealItem> G, W;
		FString Why;
		if (XWDiplomacy::MakeFairer(*World, Partner, Yog, DealState.Gives, DealState.Wants, DealState.bDemand, G, W, Why))
		{
			DealState.Gives = MoveTemp(G);
			DealState.Wants = MoveTemp(W);
			DealState.LeaderLine = Line(TEXT("Deal.Counter"));
		}
		else { DealState.LeaderLine = Line(TEXT("Deal.CannotMeet")); }
		DealState.Note = Why;
		break;
	}
	case 20: case 21:   // 答复别国提来的那份
	{
		const FCommandResult R = Answer(Code == 20);
		ShowToast(FText::FromString(R.bOk ? XWText::Fmt(Code == 20 ? TEXT("Demo.OfferAccepted") : TEXT("Demo.OfferRejected"), TEXT("Civ"), FText::FromString(DealData.TheirName)) : R.Text), !R.bOk);
		if (R.bOk) { DiploLine = Line(Code == 20 ? TEXT("Reply.Accept") : TEXT("Reply.Reject")); CloseDealTable(); TopBarAt = -1.0; return; }
		break;
	}
	case 22:   // 改一改再提：原来那份拒掉，翻成我方提议
		Answer(false);
		XWDealTable::Reverse(DealState);
		DealState.Note = XWText::Str(TEXT("Demo.OfferEdit"));
		break;
	default: break;
	}
	RefreshDealTable(true);
}

void AXWDemoPlayerController::CheckLeaderMoments(const FXWWorld& World, FCivilizationHandle Yog)
{
	// 初次认识、被宣战：自动打开那一国的外交面板（E-4d 用户定，照文明6）。读档、重开时现有的当见过
	const int32 ChronicleNum = World.GetChronicle().Num();
	if (LeaderWorld != &World)
	{
		LeaderWorld = &World;
		KnownLeaderCivs.Reset();
		for (const FXWLeaderEntry& E : LeaderBarData.Entries) { KnownLeaderCivs.Add(E.Civ); }
		SeenChronicle = ChronicleNum;
		return;
	}
	FCivilizationHandle Pop;
	FString Moment;
	for (const FXWLeaderEntry& E : LeaderBarData.Entries)
	{
		if (KnownLeaderCivs.Contains(E.Civ)) { continue; }
		KnownLeaderCivs.Add(E.Civ);
		Pop = E.Civ;
		Moment = TEXT("FirstMeet");
	}
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	for (int32 I = FMath::Clamp(SeenChronicle, 0, Entries.Num()); I < Entries.Num(); ++I)
	{
		if (Entries[I].Kind == EChronicleKind::WarDeclared && Entries[I].OtherCiv == Yog) { Pop = Entries[I].Civ; Moment = TEXT("TheyDeclaredWar"); }
	}
	SeenChronicle = ChronicleNum;
	if (Pop.IsSet() && !bCapitalPicking && !bDealOpen) { OpenDiploPanel(Pop, Moment); }
}

// ---------------------------------------------------------------------------
// 通知栏（玩家介入 A-9c）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::AddHappening(FXWHappening Happening)
{
	if (Happenings.ContainsByPredicate([&Happening](const FXWHappening& H) { return H.Key == Happening.Key; })) { return; }
	Happenings.Insert(MoveTemp(Happening), 0);   // 新的在上
}

void AXWDemoPlayerController::TickNotifications()
{
	const double Now = FPlatformTime::Seconds();
	if (NotifyAt >= 0.0 && Now - NotifyAt < 0.5) { return; }
	NotifyAt = Now;
	NotifyEntries.Reset();
	NotifyActions.Reset();
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const FCivilizationHandle CivHandle = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	const FCivilization* Civ = World ? World->GetEntities().FindCivilization(CivHandle) : nullptr;
	if (Civ) { KnownYogCiv = CivHandle; }   // 失败画面（E-9）：覆灭之后文明删了，靠这里记着的筛编年史
	if (!World || !Civ) { return; }
	const int32 Turn = World->GetCurrentTurn();

	// 世界换了（读档、重开）：现有的人、尤里卡、神迹都当见过
	const bool bNewWorld = World != LastNotifyWorld;
	if (bNewWorld)
	{
		LastNotifyWorld = World;
		Happenings.Reset();
		NotifyDismissed.Reset();
		NotifyKnownPeople = TSet<FPersonHandle>(Civ->People);
		NotifyKnownBoosts = Civ->Progress.AchievedBoosts;
		NotifySeenWonders.Reset();
	}
	// 有人诞生（犹格文明多了的人）
	for (FPersonHandle H : Civ->People)
	{
		if (NotifyKnownPeople.Contains(H)) { continue; }
		NotifyKnownPeople.Add(H);
		const FPerson* P = World->GetEntities().FindPerson(H);
		const FCity* City = World->GetCities().Find(World->GetCities().GetCityOf(H));
		FXWHappening Hp;
		Hp.Key = FString::Printf(TEXT("P|%s"), *H.ToString());
		const FString Shown = P ? XWFamily::GetDisplayName(*World, H) : FString(TEXT("?"));   // 重名加括号
		Hp.Text = City ? XWText::Fmt(TEXT("Demo.BornIn"), TEXT("Name"), FText::FromString(Shown), TEXT("City"), FText::FromString(City->Name)) : XWText::Fmt(TEXT("Demo.JoinedYog"), TEXT("Name"), FText::FromString(Shown));
		Hp.Turn = Turn;
		Hp.Person = H;
		Hp.City = World->GetCities().GetCityOf(H);
		AddHappening(MoveTemp(Hp));
	}
	// 尤里卡（本文明新达成的）
	for (const FName& Id : Civ->Progress.AchievedBoosts)
	{
		if (NotifyKnownBoosts.Contains(Id)) { continue; }
		NotifyKnownBoosts.Add(Id);
		const FProgressNode* Node = World->GetTrees().FindNode(Id);
		FXWHappening Hp;
		Hp.Key = TEXT("B|") + Id.ToString();
		Hp.Text = XWText::Fmt(TEXT("Demo.Eureka"), TEXT("Node"), FText::FromString(Node ? Node->DisplayName : Id.ToString()));
		Hp.Turn = Turn;
		Hp.bStar = true;
		AddHappening(MoveTemp(Hp));
		if (bNewWorld) { continue; }
		FXWNoticeArgs Args;   // 尤里卡弹卡（E-2）
		Args.Subject = Node ? Node->DisplayName : Id.ToString();
		Args.Other = Node ? Node->Boost.Describe() : FString();
		Args.Amount = World->ProgressParams.BoostDiscount * 100.0f;
		ShowNotice(TEXT("Notice.Eureka"), Args);
	}
	// 构筑神迹建成（全世界的，编年史转来的那份）
	for (const FWorldEvent& E : World->RecentEvents)
	{
		if (E.Kind != EWorldEventKind::Chronicle || E.ChronicleKind != (uint8)EChronicleKind::WonderBuilt) { continue; }
		const FString Key = FString::Printf(TEXT("W|%d|%s"), E.Turn, *E.Id.ToString());
		if (NotifySeenWonders.Contains(Key)) { continue; }
		NotifySeenWonders.Add(Key);
		if (bNewWorld) { continue; }
		const FCity* City = World->GetCities().Find(E.City);
		FXWHappening Hp;
		Hp.Key = Key;
		Hp.Text = XWText::Fmt(TEXT("Demo.WonderBuilt"), TEXT("City"), FText::FromString(City ? City->Name : FString(TEXT("?"))), TEXT("Wonder"), FText::FromString(E.OtherName));
		Hp.Turn = E.Turn;
		Hp.Tile = E.Tile;
		Hp.City = E.City;
		AddHappening(MoveTemp(Hp));
	}
	// 传教（E-6c1，读编年史「传教」）：犹格的人传完 / 被打断、别国的人对犹格的城传完 / 被打断，各一条
	{
		const TArray<FChronicleEntry>& Entries = World->GetChronicle().GetEntries();
		for (int32 I = Entries.Num() - 1; I >= 0 && Entries[I].Turn >= Turn - 2; --I)
		{
			const FChronicleEntry& C = Entries[I];
			if (C.Kind != EChronicleKind::Preached || (C.Civ != CivHandle && C.OtherCiv != CivHandle)) { continue; }
			const FString Key = FString::Printf(TEXT("M|%d|%s|%s|%d"), C.Turn, *C.Person.ToString(), *C.City.ToString(), C.Count);
			if (NotifySeenWonders.Contains(Key)) { continue; }   // 和构筑神迹共用一个「见过」集合：读档、重开时现有的当见过
			NotifySeenWonders.Add(Key);
			if (bNewWorld) { continue; }
			const bool bOurs = C.Civ == CivHandle;
			const FString Who = bOurs ? XWText::Fmt(TEXT("CraftPanel.Quoted"), TEXT("Name"), FText::FromString(C.SubjectName)) : XWText::Fmt(TEXT("Demo.CivPerson"), TEXT("Civ"), FText::FromString(C.CivName), TEXT("Name"), FText::FromString(C.SubjectName));
			FXWHappening Hp;
			Hp.Key = Key;
			Hp.Text = C.Count < 0 ? XWText::Fmt(TEXT("Demo.PreachInterrupted"), TEXT("Who"), FText::FromString(Who), TEXT("City"), FText::FromString(C.OtherName), TEXT("Reason"), FText::FromString(XWChronicle::DescribeId(C.Id)))
				: bOurs ? XWText::Fmt(TEXT("Demo.PreachDone"), TEXT("Who"), FText::FromString(Who), TEXT("City"), FText::FromString(C.OtherName), TEXT("Count"), XWText::Int(C.Count))
				: XWText::Fmt(TEXT("Demo.PreachedOnUs"), TEXT("Who"), FText::FromString(Who), TEXT("City"), FText::FromString(C.OtherName), TEXT("Count"), XWText::Int(C.Count));
			Hp.Turn = C.Turn;
			Hp.Person = bOurs ? C.Person : FPersonHandle();
			Hp.City = C.City;
			Hp.Tile = C.Tile;
			AddHappening(MoveTemp(Hp));
		}
	}
	// 哨石场报信（神的特色 · 格赫罗斯，L9a-14）：本国哨石场几步内新出现的敌人发一条，点了镜头移过去；一直在范围里不重复
	{
		TArray<XWGodSpecials::FWatchAlert> Alerts;
		XWGodSpecials::GetWatchAlerts(*World, CivHandle, Alerts);
		TSet<FPersonHandle> Near;
		for (const XWGodSpecials::FWatchAlert& A : Alerts)
		{
			Near.Add(A.Enemy);
			if (bNewWorld || NotifyWatchedEnemies.Contains(A.Enemy)) { continue; }
			FXWHappening Hp;
			Hp.Key = FString::Printf(TEXT("S|%s|%d"), *A.Enemy.ToString(), Turn);
			Hp.Text = XWText::Fmt(TEXT("Demo.WatchAlert"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(*World, A.Enemy)), TEXT("Steps"), XWText::Int(A.Steps));
			Hp.Turn = Turn;
			if (const FPerson* Enemy = World->GetEntities().FindPerson(A.Enemy)) { Hp.Tile = Enemy->TileIndex; }
			AddHappening(MoveTemp(Hp));
		}
		NotifyWatchedEnemies = MoveTemp(Near);
	}
	Happenings.RemoveAll([Turn](const FXWHappening& H) { return H.Turn < Turn - 2; });   // 3 回合后自动消失

	// 拼条目：先事件（挡的在前），再大事（新的在上）；最多 8 条
	TSet<FString> Present;
	CollectPlayerEvents(CachedEvents);
	CachedEventsAt = Now;
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	NotifyPutOffKeys.Reset();
	for (const FPlayerEvent& E : CachedEvents)
	{
		const FString Key = FString::Printf(TEXT("E|%s|%s"), *E.Kind.ToString(), *E.Text);
		Present.Add(Key);
		if (!E.bBlocking && NotifyDismissed.Contains(Key)) { continue; }
		FXWNotifyEntry& N = NotifyEntries.AddDefaulted_GetRef();
		N.Kind = E.bBlocking ? 0 : 1;
		N.Text = E.bPutOff ? E.Text + XWText::Str(TEXT("Demo.PutOffTag")) : E.Text;
		N.bDismissable = !E.bBlocking || !E.PutOffKey.IsEmpty();
		N.bPutOff = E.bBlocking && !E.PutOffKey.IsEmpty();   // 挡着、能先不管（B-d）
		N.Key = Key;
		if (N.bPutOff) { NotifyPutOffKeys.Add(Key, E.PutOffKey); }
		const FPlayerEvent Copy = E;
		NotifyActions.Add([WeakThis, Copy]() { if (WeakThis.IsValid()) { WeakThis->GoToEvent(Copy); } });
	}
	for (const FXWHappening& H : Happenings)
	{
		Present.Add(H.Key);
		if (NotifyDismissed.Contains(H.Key)) { continue; }
		FXWNotifyEntry& N = NotifyEntries.AddDefaulted_GetRef();
		N.Kind = 2;
		N.Text = H.Text;
		N.bDismissable = true;
		N.Key = H.Key;
		const FXWHappening Copy = H;
		NotifyActions.Add([WeakThis, Copy]()
		{
			if (!WeakThis.IsValid()) { return; }
			if (Copy.bStar) { WeakThis->OpenStarChart(3); return; }
			const AXWDemoGameMode* M = WeakThis->GetDemoMode();
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			const FPerson* P = W ? W->GetEntities().FindPerson(Copy.Person) : nullptr;
			if (P && P->IsOnMap()) { WeakThis->FocusCameraOnTile(P->TileIndex); WeakThis->SelectPerson(Copy.Person); return; }
			if (Copy.City.IsSet()) { WeakThis->SelectCity(Copy.City); if (const FCity* C = W ? W->GetCities().Find(Copy.City) : nullptr) { WeakThis->FocusCameraOnTile(C->CenterTile); } return; }
			if (Copy.Tile != INDEX_NONE) { WeakThis->FocusCameraOnTile(Copy.Tile); }
		});
	}
	if (NotifyEntries.Num() > 8) { NotifyEntries.SetNum(8); NotifyActions.SetNum(8); }
	for (auto It = NotifyDismissed.CreateIterator(); It; ++It) { if (!Present.Contains(It.Key())) { It.RemoveCurrent(); } }   // 那一条不在了：下次出现照样显示
}

FString AXWDemoPlayerController::DescribeStarChart()
{
	RefreshStarChart(true);
	FString S = StarChartData.Header;
	for (const FXWStarNode& N : StarChartData.Nodes)
	{
		S += FString::Printf(TEXT("\n  [%s ring %d %.0f deg] %s / %s / button '%s'%s"), GetProgressTreeName((EProgressTree)N.Tree), N.Depth, FMath::RadiansToDegrees(N.Angle), *N.Id.ToString(), *N.State, *N.Button, N.bEnabled ? TEXT("") : TEXT(" (disabled)"));
	}
	return S;
}

void AXWDemoPlayerController::TickResearchNotices()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	const bool bNewWorld = World != LastResearchWorld;   // 读档、重开：现有的当看过
	if (bNewWorld) { SeenResearchDone.Reset(); LastResearchWorld = World; }
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(*World);
	for (const FWorldEvent& E : World->RecentEvents)
	{
		if (E.Kind != EWorldEventKind::ResearchDone || !Civ.IsSet() || E.Civ != Civ) { continue; }
		const FString Key = FString::Printf(TEXT("%d|%s"), E.Turn, *E.Id.ToString());
		if (SeenResearchDone.Contains(Key)) { continue; }
		SeenResearchDone.Add(Key);
		if (bNewWorld) { continue; }
		const FProgressNode* Node = World->GetTrees().FindNode(E.Id);
		FXWNoticeArgs Args;
		Args.Subject = Node ? Node->DisplayName : E.Id.ToString();
		Args.Other = XWStarChart::DescribeUnlocks(*World, E.Id);
		ShowNotice(TEXT("Notice.ResearchDone"), Args);   // 研究完成弹卡（用户定甲）
		FXWHappening H;   // 通知栏也记一条（A-9c）
		H.Key = TEXT("R|") + Key;
		H.Text = XWText::Fmt(TEXT("Demo.ResearchDone"), TEXT("Node"), FText::FromString(Args.Subject));
		H.Turn = E.Turn;
		H.bStar = true;
		AddHappening(MoveTemp(H));
	}
}

FString AXWDemoPlayerController::DescribeCityPanel()
{
	RefreshCityPanel(true);
	return XWCityPanel::Describe(CityPanelData);
}

FCityHandle AXWDemoPlayerController::FindBannerAtMouse() const
{
	if (!MapLabels.IsValid()) { return FCityHandle(); }
	float MouseX = 0.0f, MouseY = 0.0f;
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || !GetMousePosition(MouseX, MouseY)) { return FCityHandle(); }
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
	const FVector2D Local(MouseX / Dpi, MouseY / Dpi);
	for (const TPair<FCityHandle, FSlateRect>& R : MapLabels->BannerRects)
	{
		if (R.Value.ContainsPoint(Local)) { return R.Key; }
	}
	return FCityHandle();
}

bool AXWDemoPlayerController::OpenMapMenu(int32 Tile, const FVector2f* At, bool bSend)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !MapLabels.IsValid() || !World->GetGrid().IsValidIndex(Tile) || !World->GetProtagonist().IsSet()) { return false; }
	float MouseX = 0.0f, MouseY = 0.0f;
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0) { return false; }
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
	if (At) { MouseX = At->X * Dpi; MouseY = At->Y * Dpi; }
	else if (!GetMousePosition(MouseX, MouseY)) { return false; }
	if (bSend)   // 「派人去」那一层（L9a-14 补，用户定 2 甲）
	{
		BuildSendMenu(*World, Tile, MapLabels->MenuItems);
		MapLabels->MenuHint = XWText::Str(TEXT("MapMenu.SendHint"));
		MapLabels->MenuTile = Tile;
		MapLabels->MenuAt = FVector2f(MouseX / Dpi, MouseY / Dpi);
		MapMenuTurn = World->GetCurrentTurn();
		return true;
	}
	// 亲临（神事 3）：能不能下照指令的检查（没到那一阶、冷却、这回合已经亲临过、精力不够），点不了的灰掉写原因
	FXWCommand C;
	C.Verb = ECommandVerb::YogPresence;
	C.Source = ECommandSource::Player;
	C.Issuer = World->GetProtagonist();
	C.Tile = Tile;
	FXWMapMenuItem Item;
	Item.Id = TEXT("Presence");
	Item.Label = XWText::Str(TEXT("MapMenu.Presence"));
	EEnergyKind Kind = EEnergyKind::Num;
	int32 Amount = 0;
	if (XWYogAbilities::GetCost(*World, C, Kind, Amount)) { Item.Note = XWText::Fmt(TEXT("MapMenu.Cost"), TEXT("Kind"), FText::FromString(GetEnergyKindName(Kind)), TEXT("Amount"), XWText::Int(Amount)); }
	const FCommandResult Check = XWCommand::Check(*World, C);
	Item.bEnabled = Check.bOk;
	Item.Why = Check.bOk ? FString() : Check.Text;
	FXWMapMenuItem Look;   // 看这一格（L9a-14 补，用户定 1 甲）：网页小卡
	Look.Id = TEXT("Look");
	Look.Label = XWText::Str(TEXT("MapMenu.Look"));
	FXWMapMenuItem Send;   // 派人去：同一处再开一层，列这一格合适的差遣敕令
	Send.Id = TEXT("Send");
	Send.Label = XWText::Str(TEXT("MapMenu.Send"));
	Send.Note = XWText::Str(TEXT("MapMenu.SendNote"));
	MapLabels->MenuItems = { Item, Look, Send };
	MapLabels->MenuHint = XWText::Str(TEXT("MapMenu.PresenceHint"));
	MapLabels->MenuTile = Tile;
	MapLabels->MenuAt = FVector2f(MouseX / Dpi, MouseY / Dpi);
	MapMenuTurn = World->GetCurrentTurn();
	return true;
}

void AXWDemoPlayerController::CloseMapMenu()
{
	if (!MapLabels.IsValid()) { return; }
	MapLabels->MenuItems.Reset();
	MapLabels->MenuItemRects.Reset();
	MapLabels->MenuTile = INDEX_NONE;
	MapMenuTurn = INDEX_NONE;
}

bool AXWDemoPlayerController::HandleMapMenuClick()
{
	if (!MapLabels.IsValid() || MapLabels->MenuItems.Num() == 0) { return false; }
	float MouseX = 0.0f, MouseY = 0.0f;
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::Max(1, SizeX), FMath::Max(1, SizeY))));
	FName Picked;
	if (SizeX > 0 && GetMousePosition(MouseX, MouseY))
	{
		const FVector2D Local(MouseX / Dpi, MouseY / Dpi);
		for (int32 I = 0; I < MapLabels->MenuItemRects.Num() && I < MapLabels->MenuItems.Num(); ++I)
		{
			if (MapLabels->MenuItemRects[I].ContainsPoint(Local) && MapLabels->MenuItems[I].bEnabled) { Picked = MapLabels->MenuItems[I].Id; }
		}
	}
	const int32 Tile = MapLabels->MenuTile;
	const FVector2f At = MapLabels->MenuAt;
	CloseMapMenu();
	if (!Picked.IsNone()) { PickMapMenuItem(Picked, Tile, At); }
	return true;
}

void AXWDemoPlayerController::PickMapMenuItem(FName Id, int32 Tile, FVector2f At)
{
	if (Id == TEXT("Send")) { OpenMapMenu(Tile, &At, true); return; }   // 派人去：同一处再开一层
	if (Id == TEXT("Look"))   // 看这一格：网页小卡开在菜单那里
	{
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::Max(1, SizeX), FMath::Max(1, SizeY))));
		LookTile = Tile;
		LookAt = SizeX > 0 && SizeY > 0 ? FVector2f(At.X * Dpi / SizeX, At.Y * Dpi / SizeY) : FVector2f(0.5f, 0.5f);
		if (WebUI.IsValid()) { WebUI->Call(TEXT("open"), TEXT("\"tile\"")); WebUI->RefreshSoon(); }
		return;
	}
	RunMapMenuItem(Id, Tile);
}

void AXWDemoPlayerController::RunMapMenuItem(FName Id, int32 Tile)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (const FString* Draft = MapMenuDispatch.Find(Id))   // 派人去的一项：开敕令页 / 探索页，那道差遣和这一格已经填好，挑人在页里（L9a-14 补）
	{
		if (WebUI.IsValid()) { WebUI->Call(TEXT("open"), *Draft); }
		return;
	}
	if (!World || Id != TEXT("Presence")) { return; }
	FXWCommand C;
	C.Verb = ECommandVerb::YogPresence;
	C.Source = ECommandSource::Player;
	C.Issuer = World->GetProtagonist();
	C.Tile = Tile;
	const FCommandResult Result = Mode->IssuePlayerCommand(C, XWYogStart::FindYogCivilization(*World));
	ShowToast(FText::FromString(Result.Text), !Result.bOk);
	Mode->RefreshViewForDev();
}

void AXWDemoPlayerController::BuildSendMenu(const FXWWorld& World, int32 Tile, TArray<FXWMapMenuItem>& OutItems)
{
	// 这一格上有什么，对应哪道差遣敕令（规则兜底的 `SendEdictDefs`）、拟令里要带什么。能不能下最后照敕令自己的检查（敕令页挑了人才算得出）；
	// 这里先按星点没点亮、冷却、精力把下不了的灰掉写原因
	OutItems.Reset();
	MapMenuDispatch.Reset();
	const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (!Civ.IsSet() || !King.IsSet()) { return; }
	const FHexGrid& Grid = World.GetGrid();
	const FHexOffset At = Grid.ToOffset(Tile);
	const FString TileName = XWText::Fmt(TEXT("MapMenu.TileName"), TEXT("Col"), XWText::Int(At.Col), TEXT("Row"), XWText::Int(At.Row));
	auto TileJson = [&Grid](int32 X) { const FHexOffset O = Grid.ToOffset(X); return FString::Printf(TEXT("[%d,%d]"), O.Col, O.Row); };
	auto JsonText = [](const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); };
	// 落脚格：这一格站不了（水、神迹本身、别国的城心）时挑挨着的一格陆地
	auto Foothold = [&World, &Grid](int32 X, TFunctionRef<bool(int32)> Bad)
	{
		if (!World.GetMap().GetTile(X).IsWater() && !Bad(X)) { return X; }
		TArray<int32> Near;
		Grid.GetNeighbors(X, Near);
		for (int32 N : Near) { if (!World.GetMap().GetTile(N).IsWater() && !Bad(N)) { return N; } }
		return X;
	};
	auto Add = [&](const TCHAR* EdictId, const FString& Fixed, const FString& What)
	{
		const FEdictDef* Def = XWEdicts::Find(FName(EdictId));
		if (!Def) { return; }
		FXWMapMenuItem Item;
		Item.Id = FName(*(FString(TEXT("Send.")) + EdictId));
		Item.Label = Def->DisplayName;
		Item.Note = What;
		FXWCommand Probe;
		Probe.Verb = ECommandVerb::IssueEdict;
		Probe.Id = Def->Id;
		Probe.Issuer = King;
		EEnergyKind Kind = EEnergyKind::Num;
		int32 Cost = 0;
		const int32 Cooldown = XWEdicts::GetCooldownLeft(World, Civ, *Def);
		if (!XWEdicts::IsUnlocked(World, Civ, *Def)) { Item.Why = XWText::Str(TEXT("Web.Edict.Locked")); }
		else if (Cooldown > 0) { Item.Why = XWText::Fmt(TEXT("Web.Edict.Cooldown"), TEXT("Turns"), XWText::Int(Cooldown)); }
		else if (XWAuthority::GetCost(World, Probe, Kind, Cost) && Kind != EEnergyKind::Num && XWAuthority::GetLeft(World, Kind) < Cost)
		{
			Item.Why = XWText::Fmt(TEXT("MapMenu.SendNoEnergy"), TEXT("Kind"), FText::FromString(GetEnergyKindName(Kind)), TEXT("Amount"), XWText::Int(Cost));
		}
		Item.bEnabled = Item.Why.IsEmpty();
		MapMenuDispatch.Add(Item.Id, FString::Printf(TEXT("\"edicts\",{\"id\":\"%s\",\"where\":\"%s\",\"fixed\":{%s}}"), EdictId, *JsonText(What + TEXT(" · ") + TileName), *Fixed));
		OutItems.Add(Item);
	};

	// 探索点：神迹是「闯神迹」，带神迹 Id；别的探索点走探索页（探索敕令在那里挑队）
	const FExploreSite* Site = XWExploration::FindSiteAt(World, Tile);
	if (Site && XWExploration::IsKnownBy(*Site, Civ) && !Site->bDone)
	{
		if (Site->Kind == EExploreSiteKind::Wonder && !Site->Landmark.IsNone())
		{
			const int32 Foot = Foothold(Tile, [&World, Site](int32 X) { return XWExploration::IsAt(World, *Site, X); });
			Add(TEXT("SendTrial"), FString::Printf(TEXT("\"Tiles\":[%s],\"Ids\":[\"%s\"]"), *TileJson(Foot), *Site->Landmark.ToString()), GetExploreSiteKindName(Site->Kind));
		}
		else
		{
			FXWMapMenuItem Item;
			Item.Id = TEXT("Send.ExploreSite");
			Item.Label = XWText::Str(TEXT("MapMenu.SendExploreSite"));
			Item.Note = GetExploreSiteKindName(Site->Kind);
			MapMenuDispatch.Add(Item.Id, FString::Printf(TEXT("\"explore\",%d"), Site->Id));
			OutItems.Add(Item);
		}
	}
	// 落叶之地：宝图在本国城里才派得了（探宝）
	for (const FLeafSite& Leaf : World.Exploration.Leaves)
	{
		if (Leaf.Tile != Tile || !Leaf.Map.IsSet()) { continue; }
		const FItemInstance* MapItem = World.Items.Find(Leaf.Map);
		const FCity* Holder = MapItem && MapItem->Where.Place == EItemPlace::City ? World.GetCities().Find(MapItem->Where.City) : nullptr;
		if (Holder && Holder->Civilization == Civ) { Add(TEXT("SendExplore"), FString::Printf(TEXT("\"Tiles\":[%s]"), *TileJson(Tile)), XWText::Str(TEXT("MapLabel.Site.Leaf"))); }
	}
	// 城：交战中的城出征，别的别国城传教
	const FCityHandle CityHandle = World.GetCities().GetTileOwner(Tile);
	const FCity* City = World.GetCities().Find(CityHandle);
	const bool bForeignCity = City && City->Civilization.IsSet() && City->Civilization != Civ;
	if (bForeignCity)
	{
		if (XWRelations::IsAtWar(World.GetEntities(), Civ, City->Civilization))
		{
			Add(TEXT("SendExpedition"), FString::Printf(TEXT("\"Tiles\":[%s],\"Ids\":[\"Expedition_%d_%d\"]"), *TileJson(City->CenterTile), World.GetCurrentTurn(), City->CenterTile), City->Name);
		}
		else
		{
			const int32 Center = City->CenterTile;
			const int32 Foot = Foothold(Center, [Center](int32 X) { return X == Center; });
			Add(TEXT("Preach"), FString::Printf(TEXT("\"Tiles\":[%s],\"TargetCity\":\"%d.%d\""), *TileJson(Foot), CityHandle.Index, CityHandle.Generation), City->Name);   // 传教（L9c 派遣树合进「传教」）
		}
	}
	// 本国的城（L9c 第 11 行界面）：城心驻守；城的地块耕地、建改良；有区域的格当专家
	const bool bOwnCity = City && City->Civilization == Civ;
	if (bOwnCity)
	{
		const FString CityJson = FString::Printf(TEXT("\"TargetCity\":\"%d.%d\""), CityHandle.Index, CityHandle.Generation);
		if (Tile == City->CenterTile) { Add(TEXT("SendGarrison"), FString::Printf(TEXT("\"Tiles\":[%s],%s"), *TileJson(Tile), *CityJson), City->Name); }
		else if (!World.GetMap().GetTile(Tile).IsWater())
		{
			Add(TEXT("AssignTile"), FString::Printf(TEXT("\"Tiles\":[%s],%s"), *TileJson(Tile), *CityJson), City->Name);
			Add(TEXT("SendImprove"), FString::Printf(TEXT("\"Tiles\":[%s],%s"), *TileJson(Tile), *CityJson), City->Name);
		}
		if (World.GetDistricts().GetDistrictAt(Tile).IsSet()) { Add(TEXT("AssignSpecialist"), FString::Printf(TEXT("\"Tiles\":[%s],%s"), *TileJson(Tile), *CityJson), City->Name); }
	}
	// 没探明的地方：自动探索往这边走（L9c 第 11 行界面）
	if (const FCivilizationKnowledge* Known = World.GetKnowledge(Civ); Known && !Known->IsExplored(Tile))
	{
		Add(TEXT("SendScout"), FString::Printf(TEXT("\"Tiles\":[%s]"), *TileJson(Tile)), XWText::Str(TEXT("MapMenu.SendUnknown")));
	}
	// 人：交战中的别国人站在这里出征；倒下的本国人救人
	bool bEnemy = false, bDowned = false;
	for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Tile))
	{
		const FPerson* O = World.GetEntities().FindPerson(H);
		if (!O) { continue; }
		if (O->Civilization == Civ && O->IsIncapacitated()) { bDowned = true; }
		else if (O->Civilization.IsSet() && O->Civilization != Civ && O->IsStanding() && XWRelations::IsAtWar(World.GetEntities(), Civ, O->Civilization)) { bEnemy = true; }
	}
	if (bEnemy && !bForeignCity) { Add(TEXT("SendExpedition"), FString::Printf(TEXT("\"Tiles\":[%s],\"Ids\":[\"Expedition_%d_%d\"]"), *TileJson(Tile), World.GetCurrentTurn(), Tile), XWText::Str(TEXT("MapMenu.SendEnemy"))); }
	if (bDowned) { Add(TEXT("SendRescue"), FString::Printf(TEXT("\"Tiles\":[%s]"), *TileJson(Tile)), XWText::Str(TEXT("MapMenu.SendDowned"))); }
	// 空地：没有城占着的陆地建城（到了地方建不了，规则兜底会就近再挑）
	if (!World.GetMap().GetTile(Tile).IsWater() && !CityHandle.IsSet() && !Site) { Add(TEXT("SendFoundCity"), FString::Printf(TEXT("\"Tiles\":[%s]"), *TileJson(Tile)), XWText::Str(TEXT("MapMenu.SendLand"))); }

	if (OutItems.Num() == 0)
	{
		FXWMapMenuItem None;
		None.Id = TEXT("Send.None");
		None.Label = XWText::Str(TEXT("MapMenu.Send"));
		None.bEnabled = false;
		None.Why = XWText::Str(TEXT("MapMenu.SendNothing"));
		OutItems.Add(None);
	}
}

bool AXWDemoPlayerController::OpenMapMenuForDev(int32 Tile, bool bPick, FName Item)
{
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::Max(1, SizeX), FMath::Max(1, SizeY))));
	const FVector2f At(SizeX * 0.55f / Dpi, SizeY * 0.55f / Dpi);
	const bool bSendItem = Item.ToString().StartsWith(TEXT("Send."));
	if (!OpenMapMenu(Tile, &At, bSendItem)) { return false; }
	if (!Item.IsNone())   // 点名点哪一项（L9a-14 补：Look、Send、Send.<敕令>）；点不了的照样不点
	{
		const FXWMapMenuItem* Found = MapLabels->MenuItems.FindByPredicate([Item](const FXWMapMenuItem& X) { return X.Id == Item; });
		if (!Found || !Found->bEnabled) { return true; }
		CloseMapMenu();
		PickMapMenuItem(Item, Tile, At);
		return true;
	}
	if (bPick && MapLabels->MenuItems.Num() > 0 && MapLabels->MenuItems[0].bEnabled)
	{
		const FName Id = MapLabels->MenuItems[0].Id;
		CloseMapMenu();
		RunMapMenuItem(Id, Tile);
	}
	return true;
}

void AXWDemoPlayerController::TickPresenceHighlight()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World || !MapHighlights.IsValid()) { return; }
	const int32 Center = World->YogAbilities.PresenceTile;
	if (Center == PresenceLitTile) { return; }
	PresenceLitTile = Center;
	static const FName PresenceId(TEXT("Presence"));
	if (Center == INDEX_NONE) { MapHighlights->ClearRange(PresenceId); return; }
	TArray<int32> Disk, Lit;
	World->GetGrid().GetSpiral(Center, 8, Disk);   // 亲临半径在能力表（现在 3），这里多取一圈再按 `IsPresentAt` 筛
	for (int32 T : Disk) { if (World->GetGrid().IsValidIndex(T) && XWYogAbilities::IsPresentAt(*World, T)) { Lit.Add(T); } }
	MapHighlights->SetRange(PresenceId, Lit, XWHighlightColors::Presence, /*bFill*/ true, 2.4f);
}

void AXWDemoPlayerController::TickMapLabels()
{
	if (!MapLabels.IsValid()) { return; }
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
	MapLabels->Viewer = XWYogStart::FindYogCivilization(*World);
	// 选中的人能俘获的：同一格倒下的、身边投降的敌人（`XWCaptives::CanCapture`，第一版落地 L9a-12）
	MapLabels->Captures.Reset();
	if (const FPerson* Me = SelectedPerson.IsSet() ? World->GetEntities().FindPerson(SelectedPerson) : nullptr; Me && Me->IsOnMap())
	{
		World->GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (H == SelectedPerson || !P.IsOnMap() || P.Civilization == Me->Civilization || World->GetGrid().GetDistance(P.TileIndex, Me->TileIndex) > 1) { return; }
			if (XWCaptives::CanCapture(*World, SelectedPerson, H) == ECaptureResult::Ok) { MapLabels->Captures.Emplace(H, P.TileIndex); }
		});
	}
	const double Now = FPlatformTime::Seconds();
	MapLabels->Floats.RemoveAll([Now](const FXWFloatText& F) { return Now - F.Start > SXWMapLabelLayer::FloatSeconds; });
	// 右键菜单过了回合、换了世界就收；亲临那一片跟着世界亮、灭（L9a-14）
	if (MapLabels->MenuItems.Num() > 0 && (World != LastLabelWorld || World->GetCurrentTurn() != MapMenuTurn)) { CloseMapMenu(); }
	if (World != LastLabelWorld) { PresenceLitTile = INDEX_NONE - 1; }   // 读档后重设一次
	TickPresenceHighlight();

	// 世界换了（读档、重开）：现有的事件都当看过，不一下子飘一大片
	const bool bNewWorld = World != LastLabelWorld;
	if (bNewWorld) { SeenEventAmounts.Reset(); LastLabelWorld = World; }
	const FCivilizationKnowledge* Knowledge = MapLabels->Viewer.IsSet() ? World->GetKnowledge(MapLabels->Viewer) : nullptr;
	for (const FWorldEvent& E : World->RecentEvents)
	{
		const bool bHit = E.Kind == EWorldEventKind::Attacked || E.Kind == EWorldEventKind::CityAttacked;
		const bool bDomain = E.Kind == EWorldEventKind::DomainDeployed || E.Kind == EWorldEventKind::DomainRetracted;   // 第 4 步 4e-2a
		if (!bHit && !bDomain && E.Kind != EWorldEventKind::Downed && E.Kind != EWorldEventKind::Executed && E.Kind != EWorldEventKind::Rescued && E.Kind != EWorldEventKind::Evaded) { continue; }
		const FString Key = FString::Printf(TEXT("%d|%d|%s|%s|%s|%s"), E.Turn, (int32)E.Kind, *E.Person.ToString(), *E.Other.ToString(), *E.City.ToString(), *E.Id.ToString());
		const float* Seen = SeenEventAmounts.Find(Key);
		const float Amount = bHit ? E.Amount : 1.0f;
		if (Seen && *Seen >= Amount) { continue; }   // 看过了（挨打合并过的只飘多出来的那部分）
		const float Delta = Amount - (Seen ? *Seen : 0.0f);
		SeenEventAmounts.Add(Key, Amount);
		if (bNewWorld || !Knowledge) { continue; }
		// 在哪一格：人站的格；城防挨打是那座城的市中心
		int32 Tile = INDEX_NONE;
		if (E.Kind == EWorldEventKind::CityAttacked)
		{
			if (const FCity* City = World->GetCities().Find(E.City)) { Tile = City->CenterTile; }
		}
		else if (const FPerson* P = World->GetEntities().FindPerson(E.Person); P && P->IsOnMap()) { Tile = P->TileIndex; }
		if (Tile == INDEX_NONE || !Knowledge->IsVisible(Tile)) { continue; }   // 只飘犹格文明正看得见的（用户 2026-10-09 定甲）
		FXWFloatText& F = MapLabels->Floats.AddDefaulted_GetRef();
		F.Tile = Tile;
		F.Start = Now;
		switch (E.Kind)
		{
		case EWorldEventKind::Downed:   F.Text = XWText::Str(TEXT("Demo.FloatDowned")); F.Color = XWColors::CinnabarHi; break;
		case EWorldEventKind::Executed: F.Text = XWText::Str(TEXT("Demo.FloatExecuted")); F.Color = XWColors::CinnabarHi; break;
		case EWorldEventKind::Rescued:  F.Text = XWText::Str(TEXT("Demo.FloatRescued")); F.Color = XWColors::GoldHi; break;
		case EWorldEventKind::Evaded:   F.Text = XWText::Str(TEXT("Demo.FloatEvaded")); F.Color = XWColors::Paper; break;
		case EWorldEventKind::DomainDeployed:
		case EWorldEventKind::DomainRetracted:
		{
			const FSignatureSkillDef* Domain = XWSignatureSkills::Find(E.Id);
			F.Text = XWText::Fmt(E.Kind == EWorldEventKind::DomainDeployed ? TEXT("Demo.FloatDomainDeployed") : TEXT("Demo.FloatDomainRetracted"),
				TEXT("Name"), FText::FromString(Domain ? Domain->Name : E.Id.ToString()));
			F.Color = E.Kind == EWorldEventKind::DomainDeployed ? XWColors::GoldHi : XWColors::Paper;
			break;
		}
		default:                        F.Text = FString::Printf(TEXT("-%.0f"), Delta); F.Color = XWColors::CinnabarHi; break;
		}
	}
	if (MapLabels->Floats.Num() > 16) { MapLabels->Floats.RemoveAt(0, MapLabels->Floats.Num() - 16); }   // 一次最多飘十几条，多了只留最新的
}

void AXWDemoPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (WebUI.IsValid()) { WebUI->Tick(DeltaTime); }
	if (WebShell.IsValid()) { WebShell->Tick(); }   // 显示模式确认倒数（L9a-15）
	if (WebWizard.IsValid()) { WebWizard->Tick(); }   // 网页开局向导：发起生成、重建 3D 预览
	// 地图心声气泡（L9a-2）：心声打开那一下飘一阵，开着时每回合开始再飘一次；大面板开着时收掉
	if (VoiceBubbles.IsValid())
	{
		const AXWDemoGameMode* Mode = GetDemoMode();
		const FXWWorld* W = Mode ? Mode->GetSimWorld() : nullptr;
		const bool bOn = W && XWYogAbilities::IsInnerVoiceOn(*W);
		const int32 Turn = W ? W->GetCurrentTurn() : -1;
		if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get()) { VoiceBubbles->SetPersistent(Settings->GetVoiceBubbleMode() == 1); }   // 设置「心声气泡：一直」（L9a-15）
		if (bOn && (!bVoiceWasOn || Turn != VoiceBurstTurn) && !IsHotkeyBlocked()) { VoiceBubbles->Burst(); VoiceBurstTurn = Turn; }
		else if ((!bOn && bVoiceWasOn) || (IsHotkeyBlocked() && VoiceBubbles->IsActive())) { VoiceBubbles->Clear(); }
		bVoiceWasOn = bOn;
	}

	// 切语言或重读文字表后重建界面（日语版 T-3）：放在 Tick 里，避开设置面板自己的按钮回调
	if (!bInSetup && TurnBarRoot.IsValid() && BuiltTextRevision != XWText::GetRevision()) { RebuildForLanguage(); }

	if (bInSetup)
	{
		// 开局设置：Esc = 返回主菜单；→ 不推进回合
		if (WasInputKeyJustPressed(EKeys::Escape))
		{
			if (AXWDemoGameMode* Mode = GetDemoMode())
			{
				Mode->ReturnToFrontEnd();
			}
		}
		return;
	}

	UpdateMapPointer();   // 鼠标选格（A-4b）：弹窗、菜单开着时它自己清掉悬停
	TickCapitalPick();    // 选首都（A-4c）：开场播完自动进入，建好首都退出
	TickChildPick();      // 亚当孕育第一人（A-4d）：布告关掉后亚当说话，再弹选人卡
	TickUnitControl(DeltaTime);   // 选人与移动（A-6a）：右键单击下令、路径预览
	TickMapLabels();              // 飘字（A-6c）
	RefreshPersonPanel(false);    // 人物面板（A-7a）
	RefreshCityPanel(false);      // 城市面板（A-8a）
	TickBargain();                // 讨价还价卡（重做落地 1f-3）
	RefreshTopBar();              // 顶栏（A-9a）
	if (bStarChartOpen) { RefreshStarChart(false); }   // 星位图（A-9b）
	if (bOracleOpen) { RefreshOraclePanel(false); }    // 献祭与神谕（D-6b）
	if (bPolicyOpen) { RefreshPolicyPanel(false); }    // 政令（E-3b）
	if (bDiploOpen) { RefreshDiploPanel(false); }      // 外交（E-4c）
	if (bDealOpen) { RefreshDealTable(false); }        // 谈判桌（E-4d）
	if (Lens != EXWLens::None) { RefreshLens(false); }  // 透镜（E-1）
	TickResearchNotices();        // 研究完成弹卡（A-9b）
	TickNotifications();          // 通知栏（A-9c）

	// ⚠️⚠️ 布告开着时同样走 Slate（UIOnly），Esc 被卡片自己吃掉 ——
	//    ⭐ 这一句还顺带**停了回合输入**（→ / F5 / F9 / Y 全在后面）
	if (bNoticeOpen || bStoryOpen)   // 剧情（开场页、对话）同样挡回合输入
	{
		return;
	}

	// ⚠️ 菜单打开时键盘走 Slate（UIOnly），Esc 由菜单自己处理，这里收不到
	if (bPauseMenuOpen)
	{
		return;
	}

	if (WasInputKeyJustPressed(EKeys::Escape))
	{
		if (!WebPage.IsEmpty() && WebUI.IsValid()) { WebUI->Call(TEXT("close"), TEXT("\"\"")); return; }   // 网页的整页面板（L9a-3 起）先关
		if (MapLabels.IsValid() && MapLabels->MenuItems.Num() > 0) { CloseMapMenu(); return; }   // 右键菜单（L9a-14）
		if (bPlacing) { EndPlacement(); return; }   // 先退出放置模式（A-8b）
		if (PersonAim != 0) { PersonAim = 0; ShowToast(XWText::Get(TEXT("Demo.AimCancelled")), false); return; }   // 再退出「移动」「攻击」选目标
		if (SelectedPerson.IsSet() || ViewedPerson.IsSet()) { SelectPerson(FPersonHandle()); return; }   // 先取消选中（A-6a；网页上看的别国的人一起，L9a-6）
		if (MapLabels.IsValid() && MapLabels->SelectedCity.IsSet()) { SelectCity(FCityHandle()); if (MapHighlights.IsValid()) { MapHighlights->Selected = INDEX_NONE; } return; }   // 选中的城也先取消（A-6c）
		OpenPauseMenu();
		return;
	}

	// ⭐ F5 快速存档 / F9 快速读档（MF.7 加的临时入口，MF.8 用户定保留）
	if (WasInputKeyJustPressed(EKeys::F5))
	{
		if (AXWDemoGameMode* Mode = GetDemoMode())
		{
			if (Mode->IsModelThinking())   // 大模型这回合还没下完，不让存（AI g2）
			{
				ShowToast(XWText::Get(TEXT("Demo.SaveWhileThinking")), true);
				return;
			}
			if (Mode->IsYogStartPending())   // 开局没做完，不让存（A-4a）
			{
				ShowToast(XWText::Get(TEXT("Demo.SaveBeforeStart")), true);
				return;
			}
			const bool bOk = Mode->SaveGameTo(XWSaveFile::GetSlotPath(XWSaveFile::QuickSlot));
			ShowToast(bOk ? XWText::Get(TEXT("Demo.QuickSaved"))
				: XWText::Get(TEXT("Demo.QuickSaveFailed")), !bOk);
		}
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F9))
	{
		if (AXWDemoGameMode* Mode = GetDemoMode())
		{
			const bool bOk = Mode->LoadGameFrom(XWSaveFile::GetSlotPath(XWSaveFile::QuickSlot));
			ShowToast(bOk ? XWText::Get(TEXT("Demo.QuickLoaded"))
				: XWText::Get(TEXT("Demo.QuickLoadFailed")), !bOk);
		}
		return;
	}

	// ⭐⭐ L：布告日志（NB.2，用户定：只要快捷键，不动暂停菜单）
	//    ⚠️ 面板开着时键盘走 Slate，再按 L 关掉由面板自己处理
	if (WasInputKeyJustPressed(EKeys::L))
	{
		if (WebUI.IsValid())   // 网页日志页（L9a-13）：开着再按 L 关（网页那边收到 L 也只会关）；别的整页开着时不开
		{
			if (WebPage == TEXT("log")) { WebUI->Call(TEXT("close"), TEXT("\"\"")); }
			else if (WebPage.IsEmpty()) { WebUI->Call(TEXT("open"), TEXT("\"log\"")); }
			return;
		}
		ToggleNoticeLog();
		return;
	}

	// ⭐ Y：地块产出图标显隐（对应文明6 那个产出图标开关）
	if (WasInputKeyJustPressed(EKeys::Y))
	{
		if (YieldLayer.IsValid())
		{
			YieldLayer->ToggleShowing();
		}
		if (ResourceLayer.IsValid())
		{
			ResourceLayer->ToggleShowing();
		}
		return;
	}

	// V：心声开关（L5f 规则、L9a-2 接上；免费）。有面板或选格模式开着时不触发
	if (WasInputKeyJustPressed(EKeys::V))
	{
		if (!IsHotkeyBlocked()) { HandleWebAction(TEXT("voice"), FString()); }
		return;
	}

	// 快捷键（E-8b）：T 星位图 · P 政令 · R 信条 · K 外交 · C 首都 · N 下一个没命令的人；有面板或选格模式开着时不触发
	for (const FKey& Key : { EKeys::T, EKeys::P, EKeys::R, EKeys::K, EKeys::C, EKeys::N })
	{
		if (!WasInputKeyJustPressed(Key)) { continue; }
		if (IsHotkeyBlocked()) { return; }
		bool bOk = false;
		const FString Note = HandleHotkey(Key.GetFName(), bOk);
		if (!bOk && !Note.IsEmpty()) { ShowToast(FText::FromString(Note), true); }
		return;
	}

	if (WasInputKeyJustPressed(EKeys::Enter))   // 同回合条按钮（A-5）；→ 只管镜头（E-8b 用户定）
	{
		PressTurnButton();
	}
}

bool AXWDemoPlayerController::IsHotkeyBlocked() const
{
	return !WebPage.IsEmpty() || bStarChartOpen || bOracleOpen || bPolicyOpen || bDiploOpen || bDealOpen || bPromoteOpen || bTrialOpen || bCraftOpen || bNoticeLogOpen || bGameOverOpen
		|| bCapitalPicking || bChildPickOpen || bCapitalConfirmOpen || bPlacing || PendingConfirm != nullptr;
}

FString AXWDemoPlayerController::HandleHotkey(FName Key, bool& bOutOk)
{
	bOutOk = false;
	if (IsHotkeyBlocked()) { return XWText::Str(TEXT("Demo.HotkeyBlocked")); }
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return XWText::Str(TEXT("Demo.RewindNoGame")); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	if (Key == FName(TEXT("T")))
	{
		OpenStarChart(3);
		bOutOk = bStarChartOpen;
		return bOutOk ? XWText::Str(TEXT("Demo.HotkeyStar")) : XWText::Str(TEXT("Demo.HotkeyStarBlocked"));
	}
	if (Key == FName(TEXT("P")) || Key == FName(TEXT("R")))
	{
		const bool bMethods = Key == FName(TEXT("R"));
		OpenPolicyPanel(bMethods ? 1 : 0);
		bOutOk = bPolicyOpen;
		return bOutOk ? XWText::Str(bMethods ? TEXT("Demo.HotkeyMethods") : TEXT("Demo.HotkeyPolicy")) : XWText::Str(TEXT("Demo.HotkeyPolicyBlocked"));
	}
	if (Key == FName(TEXT("K")))
	{
		RefreshLeaderBar();
		if (LeaderBarData.Entries.Num() == 0) { return XWText::Str(TEXT("Demo.HotkeyNoCiv")); }
		const FCivilizationHandle Target = LeaderBarData.Entries[0].Civ;   // 领袖条上第一个；面板里照旧能换
		OpenDiploPanel(Target);
		bOutOk = bDiploOpen;
		const FCivilization* Civ = World->GetEntities().FindCivilization(Target);
		return bOutOk ? XWText::Fmt(TEXT("Demo.HotkeyDiplo"), TEXT("Civ"), FText::FromString(Civ ? Civ->Name : FString(TEXT("?")))) : XWText::Str(TEXT("Demo.HotkeyDiploBlocked"));
	}
	if (Key == FName(TEXT("C")))
	{
		const FCityHandle Capital = World->GetCities().GetCapitalOf(Yog);
		const FCity* City = World->GetCities().Find(Capital);
		if (!City) { return XWText::Str(TEXT("Demo.HotkeyNoCapital")); }
		SelectCity(Capital);
		FocusCameraOnTile(City->CenterTile);
		bOutOk = true;
		return XWText::Fmt(TEXT("Demo.HotkeyCapital"), TEXT("City"), FText::FromString(City->Name));
	}
	if (Key == FName(TEXT("N")))   // 在「有人没命令」的名单里轮着挑：从当前选中的那个往后
	{
		CollectPlayerEvents(CachedEvents);
		TArray<FPersonHandle> Idle;
		for (const FPlayerEvent& E : CachedEvents) { if (E.Kind == FName(TEXT("Idle")) && E.Person.IsSet()) { Idle.AddUnique(E.Person); } }
		if (Idle.Num() == 0) { return XWText::Str(TEXT("Demo.HotkeyNoIdle")); }
		const int32 At = Idle.IndexOfByKey(SelectedPerson);
		const int32 Pick = At == INDEX_NONE ? 0 : (At + 1) % Idle.Num();
		const FPerson* P = World->GetEntities().FindPerson(Idle[Pick]);
		SelectPerson(Idle[Pick]);
		if (P && P->IsOnMap()) { FocusCameraOnTile(P->TileIndex); }
		bOutOk = true;
		return XWText::Fmt(TEXT("Demo.HotkeyIdle"), TEXT("Name"), FText::FromString(P ? XWFamily::GetDisplayName(*World, Idle[Pick]) : FString(TEXT("?"))), TEXT("Count"), XWText::Int(Idle.Num()), TEXT("Index"), XWText::Int(Pick + 1));
	}
	return XWText::Str(TEXT("Demo.HotkeyUnknown"));
}

void AXWDemoPlayerController::OpenPauseMenu()
{
	if (OpenWebPause()) { return; }   // 网页暂停菜单（L9a-15）
	if (bPauseMenuOpen || !PauseMenuRoot.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	bPauseMenuOpen = true;
	PauseMenu->ResetToMainPage();
	GEngine->GameViewport->AddViewportWidgetContent(PauseMenuRoot.ToSharedRef(), ZOrderPauseMenu);

	SetCameraLocked(true);

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(PauseMenu);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	bShowMouseCursor = true;
}

void AXWDemoPlayerController::ClosePauseMenu()
{
	if (CloseWebPause()) { return; }
	if (!bPauseMenuOpen)
	{
		return;
	}

	bPauseMenuOpen = false;
	if (GEngine && GEngine->GameViewport && PauseMenuRoot.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(PauseMenuRoot.ToSharedRef());
	}

	SetCameraLocked(false);
	SetGameInputMode();
}

void AXWDemoPlayerController::SetGameInputMode()
{
	// 与 AXWMapCameraPawn 松开右键时恢复的模式一致
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	bShowMouseCursor = true;
}

void AXWDemoPlayerController::SetCameraLocked(bool bLocked)
{
	if (AXWMapCameraPawn* CameraPawn = Cast<AXWMapCameraPawn>(GetPawn()))
	{
		CameraPawn->bInputLocked = bLocked;
	}
}

void AXWDemoPlayerController::ShowToast(const FText& Text, bool bError)
{
	ToastText = Text;
	bToastError = bError;
	ToastUntil = FPlatformTime::Seconds() + ToastSeconds;
}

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
		UE_LOG(LogTemp, Warning, TEXT("[XWNotice] Notice not in the table: %s"), *NoticeId);
		ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.NoticeMissing")), TEXT("Id"), FText::FromString(NoticeId)), true);
		return;
	}

	// ⭐⭐ NB.2：`Once` 问的是**本局弹过没有**，而日志跟着存档走 ——
	//    ⚠️ 所以读档后屏障那条**不会再弹**（NB.1 时会）。
	AXWDemoGameMode* Mode = GetDemoMode();
	if (Def->bOnce && Mode != nullptr && Mode->HasShownNotice(NoticeId))
	{
		return;
	}

	// ⭐ 三档都进日志 —— ⚠️ 含 `Toast` 与 `Silent`：
	//    ⭐⭐ `Silent` 的**唯一出口**就是日志，不记就真的等于没发生过。
	if (Mode != nullptr)
	{
		FXWNoticeRecord Record;
		// ⚠️ 调用方显式给了回合就用它（NB.3 编年史补记旧事会用到）
		Record.Turn     = (Args.Turn != 0) ? Args.Turn : Mode->GetCurrentTurn();
		Record.NoticeId = NoticeId;
		Record.Subject  = Args.Subject;
		Record.Other    = Args.Other;
		Record.Amount   = Args.Amount;
		Record.Count    = Args.Count;
		Mode->AddNoticeRecord(Record);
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
		UE_LOG(LogTemp, Log, TEXT("[XWNotice] (silent) %s"), *Body.ToString());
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

	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);

	// ⭐ 每条现建一个控件：⚠️ 文字直接传进去，不走属性 lambda ——
	//    队列头会变，绑 lambda 反而要多操心生命周期。
	const FPendingNotice& Current = NoticeQueue[0];
	const int32 Ordinal = NoticeBatchTotal - NoticeQueue.Num() + 1;

	NoticeRoot = SNew(SXWNoticeCard)
		.Title(Current.Title)
		.Body(Current.Body)
		.Index(Ordinal)
		.Total(NoticeBatchTotal)
		.OnDismiss_Lambda([WeakThis]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->DismissCurrentNotice();
			}
		});

	GEngine->GameViewport->AddViewportWidgetContent(NoticeRoot.ToSharedRef(), ZOrderNotice);
	bNoticeOpen = true;

	SetCameraLocked(true);

	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(NoticeRoot);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	bShowMouseCursor = true;
}

void AXWDemoPlayerController::DismissCurrentNotice()
{
	if (!bNoticeOpen)
	{
		return;
	}

	if (GEngine && GEngine->GameViewport && NoticeRoot.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(NoticeRoot.ToSharedRef());
	}
	NoticeRoot.Reset();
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

	// ⭐ 底下可能还压着日志面板或暂停菜单 —— ⚠️ 交给它统一处理
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::ToggleNoticeLog()
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	// --- 关 ---
	if (bNoticeLogOpen)
	{
		if (NoticeLogRoot.IsValid())
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(NoticeLogRoot.ToSharedRef());
		}
		NoticeLogRoot.Reset();
		bNoticeLogOpen = false;
		RestoreInputAfterNotice();
		return;
	}

	// --- 开 ---
	const AXWDemoGameMode* Mode = GetDemoMode();
	if (Mode == nullptr)
	{
		return;
	}

	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);

	// ⭐ 每次现建 —— ⚠️ 日志会变（又弹了新的、读了别的档），
	//    ⭐⭐ 现建就不会出现「打开时还是上次那份」。
	// 编年史页（C2）：按犹格文明（玩家）的视角，局里没有犹格文明时全部
	TArray<FChronicleEntry> Chronicle;
	if (const FXWWorld* Sim = Mode->GetSimWorld())
	{
		const FCivilizationHandle Viewer = XWChronicle::FindPlayerCiv(*Sim);
		for (const FChronicleEntry& E : Sim->GetChronicle().GetEntries())
		{
			if (XWChronicle::IsVisibleTo(E, Viewer)) { Chronicle.Add(E); }
		}
	}

	// 剧情页（A-3f3）：全部文明的剧情记录都给（用户定：别国的剧情玩家也看得到）
	TArray<FXWStoryLogRow> Stories;
	if (const FXWWorld* Sim = Mode->GetSimWorld())
	{
		for (const FStoryRecord& R : Sim->StoryState.Records)
		{
			FXWStoryLogRow& Row = Stories.AddDefaulted_GetRef();
			Row.Turn = R.Turn;
			Row.Civ = R.CivName;
			Row.bYog = R.Civ.IsSet() && Sim->IsPlayerControlled(R.Civ);
			Row.Summary = R.Summary;
			Row.Choices = XWStoryEngine::DescribeChoices(*Sim, R);
			Row.Status = R.bAwaitingPlayer ? 2 : R.bAwaitingModel ? 4 : R.bByPlayer ? 1 : R.bByModel ? 3 : 0;
			Row.Reason = R.ModelReason;
		}
	}

	NoticeLogRoot = SNew(SXWNoticeLog)
		.Records(Mode->GetNoticeLog())
		.Chronicle(MoveTemp(Chronicle))
		.Stories(MoveTemp(Stories))
		.InitialTab(NoticeLogTab)
		.OnTabChanged_Lambda([WeakThis](int32 Tab)
		{
			if (WeakThis.IsValid()) { WeakThis->NoticeLogTab = Tab; }
		})
		.OnClose_Lambda([WeakThis]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->ToggleNoticeLog();
			}
		});

	GEngine->GameViewport->AddViewportWidgetContent(NoticeLogRoot.ToSharedRef(), ZOrderNoticeLog);
	bNoticeLogOpen = true;

	SetCameraLocked(true);
	RestoreInputAfterNotice();
}

void AXWDemoPlayerController::RestoreInputAfterNotice()
{
	// ⚠️⚠️ 不能一关掉就直接恢复游戏输入 —— ⭐ 底下可能还压着别的模态：
	//    布告卡片 / 日志面板 / 暂停菜单。⚠️ 直接放开的话那一个会失去焦点，
	//    ⭐⭐ 表现是「面板还在，但键盘不理它」。
	TSharedPtr<SWidget> Focus;
	if (bNoticeOpen && NoticeRoot.IsValid())
	{
		Focus = NoticeRoot;
	}
	else if (bStoryOpen && StoryRoot.IsValid())
	{
		Focus = StoryRoot;
	}
	else if (bCapitalConfirmOpen && CapitalConfirm.IsValid())   // 选首都的确认卡（A-4c）
	{
		Focus = CapitalConfirm->GetFocusTarget();
	}
	else if (bChildPickOpen && ChildPicker.IsValid())   // 亚当之子选人卡（A-4d）
	{
		Focus = ChildPicker->GetFocusTarget();
	}
	else if (bStarChartOpen && StarChartRoot.IsValid())   // 星位图（A-9b）
	{
		Focus = StarChartRoot;
	}
	else if (bOracleOpen && OracleRoot.IsValid())   // 献祭与神谕（D-6b）
	{
		Focus = OracleRoot;
	}
	else if (bPolicyOpen && PolicyRoot.IsValid())   // 政令（E-3b）
	{
		Focus = PolicyRoot;
	}
	else if (bPromoteOpen && PromoteRoot.IsValid())   // 晋升弹窗（E-6b）
	{
		Focus = PromoteRoot;
	}
	else if (bTrialOpen && TrialRoot.IsValid())   // 闯关弹窗（E-6c2）
	{
		Focus = TrialRoot;
	}
	else if (bCraftOpen && CraftRoot.IsValid())   // 打造弹窗（E-7f）
	{
		Focus = CraftRoot;
	}
	else if (bGameOverOpen && GameOverRoot.IsValid())   // 失败画面（E-9）
	{
		Focus = GameOverRoot;
	}
	else if (bDealOpen && DealRoot.IsValid())   // 谈判桌（E-4d，压在外交面板上面）
	{
		Focus = DealRoot;
	}
	else if (bDiploOpen && DiploRoot.IsValid())   // 外交（E-4c）
	{
		Focus = DiploRoot;
	}
	else if (bNoticeLogOpen && NoticeLogRoot.IsValid())
	{
		Focus = NoticeLogRoot;
	}
	else if (bPauseMenuOpen && PauseMenu.IsValid())
	{
		Focus = PauseMenu;
	}

	if (Focus.IsValid())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Focus);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		bShowMouseCursor = true;
		return;
	}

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
		UE_LOG(LogTemp, Warning, TEXT("[XW.Story] Story not in the table: %s"), *StoryId);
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
	TSharedPtr<SWidget>& Root = bAdvisor ? AdvisorRoot : StoryRoot;
	RemoveWidget(Root);
	if (Queue.Num() == 0 || !GEngine || !GEngine->GameViewport) { return; }

	if (bAdvisor && (bStoryOpen || StoryQueue.Num() > 0)) { return; }   // 顾问等开场页、对话播完再出（A-3d：新手指引开关还没定）
	if (!TurnBarRoot.IsValid()) { return; }   // 局内界面还没搭（主菜单读档时等玩家选的剧情先于 EnterGame 弹）：排着，BuildGameHud 搭完再出，免得落到 Slate 页上

	FStorySession& Session = Queue[0];
	const FStoryDef* Story = XWStory::FindStory(Session.Id);
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const bool bTutorialOff = Story && Story->bTutorial && Mode && !Mode->IsTutorialOn();   // 新手指引关着：属于指引的不播（A-3d）
	if (!Story || !World || !Story->Pages.IsValidIndex(Session.Page) || bTutorialOff)   // 剧情表重读后没了这段 / 这一页，或者没有世界
	{
		Queue.RemoveAt(0);
		if (Queue.Num() > 0) { ShowStoryPage(bAdvisor); return; }
		if (!bAdvisor) { bStoryOpen = false; RestoreInputAfterNotice(); }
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

	if (!bAdvisor && WebUI.IsValid())   // 网页剧情页（L9a-13，用户定 C1 乙全屏视觉小说）：页面数据给话题 story，选了回 story.choose
	{
		WebStory = MakeShared<FJsonObject>();
		WebStory->SetBoolField(TEXT("valid"), true);
		WebStory->SetStringField(TEXT("id"), Story->Id);
		WebStory->SetStringField(TEXT("kind"), Story->Kind == EStoryKind::Opening ? TEXT("Opening") : TEXT("Dialog"));
		WebStory->SetBoolField(TEXT("main"), Story->Layer == EStoryLayer::Main);
		WebStory->SetBoolField(TEXT("ending"), Story->Layer == EStoryLayer::Ending);
		WebStory->SetStringField(TEXT("title"), Story->Title);
		WebStory->SetStringField(TEXT("speaker"), XWStory::GetSpeakerName(*World, *Story, Page, Session.Binding));
		WebStory->SetStringField(TEXT("body"), XWStory::FormatText(*World, Page.Text, Session.Binding));
		TArray<TSharedPtr<FJsonValue>> Opts;
		for (const FText& O : Options) { Opts.Add(MakeShared<FJsonValueString>(O.ToString())); }
		WebStory->SetArrayField(TEXT("options"), Opts);
		WebStory->SetStringField(TEXT("cont"), Continue.ToString());
		const FString Image = Story->Kind == EStoryKind::Opening ? Page.Image : XWStory::GetSpeakerPortrait(Page);
		WebStory->SetStringField(TEXT("image"), Image.IsEmpty() ? FString() : TEXT("story/") + Image);
		WebStory->SetNumberField(TEXT("page"), Session.Page + 1);
		WebStory->SetNumberField(TEXT("total"), Story->Pages.Num());
		WebStory->SetNumberField(TEXT("serial"), ++WebStorySerial);
		bStoryOpen = true;
		SetCameraLocked(true);
		WebUI->Call(TEXT("open"), TEXT("\"story\""));
		WebUI->RefreshSoon();
		return;
	}
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	Root = SNew(SXWStoryView)
		.Kind(Story->Kind)
		.Speaker(FText::FromString(XWStory::GetSpeakerName(*World, *Story, Page, Session.Binding)))
		.Body(FText::FromString(XWStory::FormatText(*World, Page.Text, Session.Binding)))
		.Options(Options)
		.ContinueText(Continue)
		.Image(Story->Kind == EStoryKind::Opening ? Page.Image : XWStory::GetSpeakerPortrait(Page))
		.PageIndex(Session.Page + 1)
		.PageTotal(Story->Pages.Num())
		.OnChoose_Lambda([WeakThis, bAdvisor](int32 Index) { if (WeakThis.IsValid()) { WeakThis->OnStoryChoose(bAdvisor, Index); } })
		.OnSkip_Lambda([WeakThis, bAdvisor]() { if (WeakThis.IsValid()) { WeakThis->EndStory(bAdvisor); } });

	if (bAdvisor)
	{
		GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), ZOrderAdvisor);   // 不挡操作：不改输入
		return;
	}
	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), ZOrderStory);
	bStoryOpen = true;
	SetCameraLocked(true);
	if (!bNoticeOpen)   // 布告开着时焦点留给布告，关了再回到这里（RestoreInputAfterNotice）
	{
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(Root);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
		bShowMouseCursor = true;
	}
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
			UE_LOG(LogTemp, Display, TEXT("[XW.Story] %s chose \"%s\": effect \"%s\" not applied until A-3g"), *Session.Id, *Option.Text, *Effect.Text);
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
	RemoveWidget(bAdvisor ? AdvisorRoot : StoryRoot);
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
			if (!Mode->GetSimWorld()->GetKingOf(Record->Civ).IsSet() && Record->Roles.Num() > 0) { Command.Issuer = Record->Roles[0].Person; }   // 还没有王（律令之前）：由这段的主角色下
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
	if (!bAdvisor)
	{
		bStoryOpen = false;
		RestoreInputAfterNotice();
		if (AdvisorQueue.Num() > 0 && !AdvisorRoot.IsValid()) { ShowStoryPage(true); }   // 等着的顾问可以出了（A-3d）
	}
}

void AXWDemoPlayerController::ShowAwaitingStories()
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return; }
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

// ---------------------------------------------------------------------------
// 网页主界面（第一版落地 L9a-2）：右侧朝政入口、世界动向（通知栏）、结束回合缎带、心声圆钮走网页；
// 这里给网页局内界面的状态（话题 hud），收网页的「界面动作」
// ---------------------------------------------------------------------------

TSharedPtr<FJsonObject> AXWDemoPlayerController::BuildWebHud() const
{
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	// 大面板、选首都、选格开着时网页主界面收起（同原来的朝政入口、通知栏）
	O->SetBoolField(TEXT("hidden"), !TopBarData.bValid || IsHotkeyBlocked() || bBargainOpen || bStoryOpen);
	O->SetBoolField(TEXT("cityPanel"), CityPanelData.bValid && !SelectedPerson.IsSet() && MapLabels.IsValid() && MapLabels->SelectedCity.IsSet());
	O->SetBoolField(TEXT("personPanel"), GetWebPerson().IsSet());   // 网页人物卡在左下（含看的别国的人，L9a-6）
	O->SetBoolField(TEXT("leaderBar"), LeaderBarData.Entries.Num() > 0);
	O->SetNumberField(TEXT("memoPending"), TopBarData.MemorialsPending);
	O->SetNumberField(TEXT("memoUrgent"), TopBarData.MemorialsUrgent);
	O->SetStringField(TEXT("oracle"), TopBarData.Oracle);
	O->SetStringField(TEXT("policy"), TopBarData.Policy);
	O->SetStringField(TEXT("turnButton"), GetTurnButtonText().ToString());
	O->SetStringField(TEXT("warn"), TopBarData.MemorialsUrgent > 0
		? FText::FormatNamed(XWText::Get(TEXT("GameUI.UrgentWarn")), TEXT("Count"), FText::AsNumber(TopBarData.MemorialsUrgent)).ToString() : FString());
	O->SetBoolField(TEXT("voice"), World && XWYogAbilities::IsInnerVoiceOn(*World));
	TArray<TSharedPtr<FJsonValue>> Events;
	for (const FXWNotifyEntry& E : NotifyEntries)
	{
		const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
		V->SetNumberField(TEXT("kind"), E.Kind);
		V->SetStringField(TEXT("text"), E.Text);
		V->SetStringField(TEXT("key"), E.Key);
		V->SetBoolField(TEXT("dismissable"), E.bDismissable);
		V->SetBoolField(TEXT("putOff"), E.bPutOff);
		Events.Add(MakeShared<FJsonValueObject>(V));
	}
	O->SetArrayField(TEXT("events"), Events);
	// 透镜与左下小地图（L9c，2026-11-01 用户提）：开着的透镜；地形一格一个字母，本国疆域、城、镜头看着的那一块
	O->SetStringField(TEXT("lens"), GetLensId(Lens));
	O->SetBoolField(TEXT("yieldOn"), YieldLayer.IsValid() && YieldLayer->IsShowing());
	const FCivilizationHandle Civ = World ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
	const FCivilizationKnowledge* Known = World && Civ.IsSet() ? World->GetKnowledge(Civ) : nullptr;
	if (World && Known)
	{
		const FHexGrid& Grid = World->GetGrid();
		const int32 W = Grid.GetWidth(), H = Grid.GetHeight();
		FString Cells, Own;
		Cells.Reserve(W * H);
		Own.Reserve(W * H);
		for (int32 Row = 0; Row < H; ++Row)
		{
			for (int32 Col = 0; Col < W; ++Col)
			{
				const int32 T = Grid.ToIndex(FHexOffset{ Col, Row });
				TCHAR Ch = TEXT('u');
				if (Known->IsExplored(T))
				{
					const FTile& Tile = World->GetMap().GetTile(T);
					Ch = Tile.Terrain == ETerrainType::Ocean ? TEXT('w') : Tile.IsWater() ? TEXT('s')
						: Tile.Elevation == EElevationType::Mountains ? TEXT('m') : Tile.Elevation == EElevationType::Hills ? TEXT('h')
						: Tile.Feature == EFeatureType::Forest || Tile.Feature == EFeatureType::Rainforest ? TEXT('f')
						: Tile.Terrain == ETerrainType::Desert ? TEXT('d') : Tile.Terrain == ETerrainType::Tundra || Tile.Terrain == ETerrainType::Snow ? TEXT('t')
						: Tile.Terrain == ETerrainType::Plains ? TEXT('p') : TEXT('g');
				}
				Cells.AppendChar(Ch);
				const FCity* City = World->GetCities().Find(World->GetCities().GetTileOwner(T));
				Own.AppendChar(City && City->Civilization == Civ ? TEXT('1') : TEXT('0'));
			}
		}
		const TSharedRef<FJsonObject> Mini = MakeShared<FJsonObject>();
		Mini->SetNumberField(TEXT("w"), W);
		Mini->SetNumberField(TEXT("h"), H);
		Mini->SetStringField(TEXT("cells"), Cells);
		Mini->SetStringField(TEXT("own"), Own);
		TArray<TSharedPtr<FJsonValue>> Cities;
		TArray<FCityHandle> All;
		World->GetCities().GetAllCities(All);
		for (FCityHandle CH : All)
		{
			const FCity* City = World->GetCities().Find(CH);
			if (!City || !Known->IsExplored(City->CenterTile)) { continue; }
			const FHexOffset Off = Grid.ToOffset(City->CenterTile);
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetNumberField(TEXT("x"), Off.Col);
			E->SetNumberField(TEXT("y"), Off.Row);
			E->SetBoolField(TEXT("own"), City->Civilization == Civ);
			Cities.Add(MakeShared<FJsonValueObject>(E));
		}
		Mini->SetArrayField(TEXT("cities"), Cities);
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		const int32 Center = SizeX > 0 ? PickTileAtScreen(FVector2D(SizeX * 0.5f, SizeY * 0.5f)) : INDEX_NONE;
		if (Center != INDEX_NONE)   // 镜头看着的那一块：按屏幕中心那一格框一块（宽 22、高 14 格，近似）
		{
			const FHexOffset C0 = Grid.ToOffset(Center);
			TArray<TSharedPtr<FJsonValue>> View;
			for (const int32 V : { C0.Col - 11, C0.Row - 7, 22, 14 }) { View.Add(MakeShared<FJsonValueNumber>(V)); }
			Mini->SetArrayField(TEXT("view"), View);
		}
		O->SetObjectField(TEXT("minimap"), Mini);
	}
	return O;
}

void AXWDemoPlayerController::HandleWebAction(const FString& Name, const FString& Arg)
{
	AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	UE_LOG(LogTemp, Display, TEXT("[XW.Web] action %s %s"), *Name, Name == TEXT("shell.key") ? TEXT("(hidden)") : *Arg);   // 密钥不进日志
	if (Name == TEXT("memorials")) { OpenPolicyPanel(3); }
	else if (Name == TEXT("regime")) { OpenPolicyPanel(0); }
	else if (Name == TEXT("oracle")) { OpenOraclePanel(); }
	else if (Name == TEXT("stars")) { OpenStarChart((int32)EProgressTree::Num); }
	else if (Name == TEXT("diplo"))
	{
		bool bOk = false;
		const FString Note = HandleHotkey(FName(TEXT("K")), bOk);
		if (!bOk && !Note.IsEmpty()) { ShowToast(FText::FromString(Note), true); }
	}
	else if (Name == TEXT("king"))
	{
		if (World && World->GetProtagonist().IsSet()) { SelectPerson(World->GetProtagonist()); }
	}
	else if (Name == TEXT("edicts")) { if (WebUI.IsValid()) { WebUI->Call(TEXT("open"), TEXT("\"edicts\"")); } }   // 敕令全屏页（网页，L9a-4）
	// 左下小地图的透镜（L9c）：地图 / 改良 / 信仰 / 岗位换透镜；产出、资源两层开关
	else if (Name == TEXT("lens"))
	{
		if (Arg == TEXT("Yield") || Arg == TEXT("Resource")) { if (YieldLayer.IsValid()) { YieldLayer->ToggleShowing(); } if (ResourceLayer.IsValid()) { ResourceLayer->ToggleShowing(); } }
		else { SetLens(Arg == TEXT("Improve") ? EXWLens::Improve : Arg == TEXT("Faith") ? EXWLens::Faith : Arg == TEXT("Posts") ? EXWLens::Posts : EXWLens::None); }
		if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
	}
	else if (Name == TEXT("minimap"))   // 点小地图：镜头飞过去（参数「列 行」）
	{
		FString A, B;
		if (World && Arg.Split(TEXT(" "), &A, &B))
		{
			const int32 T = World->GetGrid().ToIndex(FHexOffset{ FCString::Atoi(*A), FCString::Atoi(*B) });
			if (World->GetGrid().IsValidIndex(T)) { FocusCameraOnTile(T); }
		}
	}
	else if (Name == TEXT("endturn")) { PressTurnButton(); }
	else if (Name == TEXT("page")) { WebPage = Arg; }
	else if (Name == TEXT("stars.pick")) { OnStarPick(FName(*Arg)); }   // 星位图：准这一颗（SetResearch）
	else if (Name == TEXT("stars.dir") && World)   // 星位图：定志向「星河下标 星座 Id」（星座空 = 取消）
	{
		FString A, B;
		if (!Arg.Split(TEXT(" "), &A, &B)) { A = Arg; }
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(*World);
		FXWCommand C;
		C.Verb = ECommandVerb::SetStarDirection;
		C.Issuer = World->GetKingOf(Civ);
		C.Slot = FCString::Atoi(*A);
		C.Id = B.IsEmpty() ? NAME_None : FName(*B);
		const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
		if (!Result.bOk) { ShowToast(FText::FromString(Result.Text), true); }
		RefreshStarChart(true);
	}
	else if (Name == TEXT("market.buyer"))   // 集市页换买家（「下标.代数」）
	{
		FString A, B;
		MarketBuyer = Arg.Split(TEXT("."), &A, &B) ? FPersonHandle(FCString::Atoi(*A), FCString::Atoi(*B)) : FPersonHandle();
	}   // 网页的整页面板开了 / 关了（L9a-3）：开着时挡快捷键、主界面收起
	// 人物卡与人物页（L9a-6）：按钮、槽照 Slate 人物面板的序号走同一条路（选目标、弹窗、确认卡都在那里）
	else if (Name == TEXT("person.act")) { if (SelectedPerson.IsSet()) { OnPersonPanelAction(FCString::Atoi(*Arg)); } }
	else if (Name == TEXT("person.slot"))
	{
		FString A, B;
		if (GetWebPerson().IsSet() && Arg.Split(TEXT(" "), &A, &B)) { OnPersonPanelSlot(FCString::Atoi(*A), FCString::Atoi(*B)); }
	}
	else if (Name == TEXT("person.pick"))   // 族谱、关系图点人：本国活着的人选中他；别的只看
	{
		FString A, B;
		const FPersonHandle H = Arg.Split(TEXT("."), &A, &B) ? FPersonHandle(FCString::Atoi(*A), FCString::Atoi(*B)) : FPersonHandle();
		const FPerson* P = World ? World->GetEntities().FindPerson(H) : nullptr;
		if (P && P->Civilization == XWYogStart::FindYogCivilization(*World)) { SelectPerson(H); }
		else if (P) { SelectPerson(FPersonHandle()); ViewedPerson = H; RefreshPersonPanel(true); }
	}
	else if (Name == TEXT("person.close")) { SelectPerson(FPersonHandle()); }
	// 城市页（L9a-7）：按钮照 Slate 城市面板的序号走同一条路（放置、瞄准、确认框、打造弹窗都在那里）
	else if (Name == TEXT("city.entry")) { OnCityPanelEntry(FCString::Atoi(*Arg)); }
	else if (Name == TEXT("city.close")) { SelectCity(FCityHandle()); }
	// 外交页（L9a-9）：按钮照 Slate 外交面板的序号（0 起指令、100 起答议和、200 起看交易）；点左列换国
	else if (Name == TEXT("diplo.act")) { OnDiploAction(FCString::Atoi(*Arg)); if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }
	// 谈判桌（L9a-9 补）：参数「代码 序号」，和 Slate 谈判桌同一套代码
	else if (Name == TEXT("deal.act"))
	{
		FString A, B;
		if (!Arg.Split(TEXT(" "), &A, &B)) { A = Arg; B = TEXT("0"); }
		RefreshDealTable(true);
		OnDealAction(FCString::Atoi(*A), FCString::Atoi(*B));
		if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
	}
	else if (Name == TEXT("story.choose")) { OnStoryChoose(false, FCString::Atoi(*Arg)); if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }   // 剧情页（L9a-13）：-1 = 继续
	else if (Name == TEXT("tile.close")) { LookTile = INDEX_NONE; if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }   // 「看这一格」小卡关了（L9a-14 补）
	else if (Name == TEXT("ending.load")) { CloseGameOver(); OpenLoadPage(); if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }   // 结束画面（L9a-13）
	else if (Name == TEXT("ending.menu")) { if (Mode) { Mode->ReturnToFrontEnd(); } }
	else if (Name == TEXT("ending.stay")) { CloseGameOver(); if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }   // 留下来看地图：回合已经不能再过
	else if (Name == TEXT("story.skip")) { EndStory(false); if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }
	else if (Name == TEXT("deal.close")) { CloseDealTable(); if (WebUI.IsValid()) { WebUI->RefreshSoon(); } }
	else if (Name == TEXT("diplo.pick"))
	{
		FString A, B;
		if (Arg.Split(TEXT("."), &A, &B)) { OpenDiploPanel(FCivilizationHandle(FCString::Atoi(*A), FCString::Atoi(*B))); }
	}
	// 体制与朝廷页（L9a-8）：参数「页 序号」，先切到 Slate 体制面板的那一页再走原来的处理（确认框、换人都在那里）
	else if (Name.StartsWith(TEXT("regime.")))
	{
		TArray<FString> P;
		Arg.ParseIntoArray(P, TEXT(" "));
		const int32 Page = P.Num() > 0 ? FCString::Atoi(*P[0]) : 0, A = P.Num() > 1 ? FCString::Atoi(*P[1]) : -1, B = P.Num() > 2 ? FCString::Atoi(*P[2]) : -1;
		if (PolicySel.Page != Page) { PolicySel.Page = Page; if (Page != 0) { PolicySel.ReplaceHolder = FPersonHandle(); } }
		RefreshPolicyPanel(true);
		if (Name == TEXT("regime.regime")) { OnPolicyRegime(A); }
		else if (Name == TEXT("regime.method")) { OnPolicyMethod(A, B); }
		else if (Name == TEXT("regime.officer")) { OnPolicyOfficer(A); }
		else if (Name == TEXT("regime.candidate")) { OnPolicyCandidate(A); }
		if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
	}
	else if (Name == TEXT("voice"))
	{
		// 心声开关（免费，L5f）：和 V 键同一条路
		IssueKingCommand(ECommandVerb::SetInnerVoice, !(World && XWYogAbilities::IsInnerVoiceOn(*World)));
	}
	else if (Name == TEXT("notify") || Name == TEXT("dismiss"))
	{
		const int32 I = NotifyEntries.IndexOfByPredicate([&Arg](const FXWNotifyEntry& E) { return E.Key == Arg; });
		if (I == INDEX_NONE) { return; }
		if (Name == TEXT("notify"))
		{
			if (NotifyActions.IsValidIndex(I)) { TFunction<void()> A = NotifyActions[I]; A(); }
			return;
		}
		if (const FString* PutOffKey = NotifyPutOffKeys.Find(Arg)) { PutOffEvent(*PutOffKey); return; }   // 先不管（B-d）
		NotifyDismissed.Add(Arg, World ? World->GetCurrentTurn() : 0);
		NotifyAt = -1.0;
		TickNotifications();
	}
	else if (HandleShellWebAction(Name, Arg)) {}   // 外壳与弹窗（L9a-15）
	else { UE_LOG(LogTemp, Warning, TEXT("[XW.Web] unknown action %s"), *Name); }
}
