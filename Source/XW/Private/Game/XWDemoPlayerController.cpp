// Copyright Epic Games, Inc. All Rights Reserved.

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

namespace
{
	// 视口里的层级：地图文字层贴着地图最底下，心声气泡、低语在其上；提示条最上（暂停菜单里保存后也要看得见）。
	// 面板、布告、剧情、暂停菜单都是 C3 的页（`UI/C3/`），层级归它们自己的宿主
	constexpr int32 ZOrderYieldLayer = 5;
	constexpr int32 ZOrderHighlightLayer = 4;   // 地图高亮压在产出图标之下
	constexpr int32 ZOrderMapBanner = 3;        // 城市横幅压在地图高亮之下：邻格的路径回合数、倒计时、飘字不被它盖住
	constexpr int32 ZOrderHud = 10;
	constexpr int32 ZOrderVoiceBubbles = 8;     // 地图心声气泡：城市横幅、产出图标之上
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

	// 进关卡时应用界面缩放（设置里存的值）；语言同理
	if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->ApplyUIScale();
		Settings->ApplyLanguage();
		Settings->ApplyLLM();   // 大模型照设置开关，连同用哪边、地址（控制台 XW.LLM.On 能临时切）
	}

	// 挂哪套界面等 GameMode 通知（EnterSetup / EnterGame）。
	//    若 GameMode 的 BeginPlay 先跑完了，这里补一次。
	if (const AXWDemoGameMode* Mode = GetDemoMode())
	{
		if (Mode->IsInSetup() && !bInSetup)
		{
			EnterSetup();
		}
		else if (Mode->IsWorldReady() && !bGameHudBuilt)
		{
			EnterGame();
		}
	}
}

void AXWDemoPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveWidget(WhisperRoot);
	RemoveWidget(ToastRoot);
	RemoveWidget(YieldLayerRoot);
	RemoveWidget(ResourceLayerRoot);
	RemoveWidget(HighlightLayerRoot);
	RemoveWidget(MapLabelRoot);
	RemoveWidget(MapBannerRoot);
	YieldLayer.Reset();
	ResourceLayer.Reset();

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
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport || bInSetup)
	{
		return;
	}

	UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
	if (!Session)
	{
		return;
	}

	bInSetup = true;

	SetCameraLocked(true);
	SetGameInputMode();
	StartSetupWizard();   // 开局向导
}

// ---------------------------------------------------------------------------
// 一局进行中
// ---------------------------------------------------------------------------

// 搭地块产出图标层与地块资源标记层
void AXWDemoPlayerController::BuildTileIconLayers(TWeakObjectPtr<AXWDemoPlayerController> WeakThis)
{
	// --- 地块产出图标：铺满视口，压在 HUD 之下（开发命令 XW.TileIcons 切显隐）--------------------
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
			const AXWDemoGameMode* Mode = WeakThis->GetDemoMode();   // 跟着战争迷雾走：只显示犹格文明探索过的格
			return Mode ? Mode->GetFogViewer() : FCivilizationHandle();
		});
	GEngine->GameViewport->AddViewportWidgetContent(YieldLayerRoot.ToSharedRef(), ZOrderYieldLayer);

	// --- 地块资源标记：与产出层同一层级、同一个视角 ----------
	//
	// 只画视角文明看得见的资源；自由视角画全部。取值同样全走 lambda 现取。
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
			const AXWDemoGameMode* Mode = WeakThis->GetDemoMode();   // 跟着战争迷雾走：只显示犹格文明探索过的格
			return Mode ? Mode->GetFogViewer() : FCivilizationHandle();
		});
	GEngine->GameViewport->AddViewportWidgetContent(ResourceLayerRoot.ToSharedRef(), ZOrderYieldLayer);
}

// 搭地图高亮层与地图文字层（城市横幅、倒计时与飘字）
void AXWDemoPlayerController::BuildHighlightAndLabelLayers(TWeakObjectPtr<AXWDemoPlayerController> WeakThis)
{
	// --- 地图高亮层：悬停、选中、范围、逐格上色 ---------------------------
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
	OnTileClicked.AddUObject(this, &AXWDemoPlayerController::OnMapTileClicked);   // 左键选人

	// 地图文字层：城市横幅一层压在高亮之下，倒下倒计时与飘字一层在上面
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
}

// 搭神迹低语那一层
void AXWDemoPlayerController::BuildWhisperLayer(TWeakObjectPtr<AXWDemoPlayerController> WeakThis)
{
	// --- 神迹的低语：发光的字浮在模型头顶上 30 厘米，跟着镜头走；淡入 1 秒、停 2.6 秒、淡出 1 秒 --------------------
	{
		auto WhisperAlpha = [WeakThis]() -> float
		{
			if (!WeakThis.IsValid()) { return 0.0f; }
			const float T = static_cast<float>(FPlatformTime::Seconds() - WeakThis->WhisperStart);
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
					Px = XWFisheye::RenderToDisplay(Px, FVector2D(SizeX, SizeY));   // 鱼眼
					const float Dpi = FMath::Max(0.1f, GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(SizeX, SizeY)));
					return FSlateRenderTransform(FVector2f(static_cast<float>(Px.X) / Dpi - 320.0f, static_cast<float>(Px.Y) / Dpi - 56.0f));
				})
				[
					Glow
				]
			];
		GEngine->GameViewport->AddViewportWidgetContent(WhisperRoot.ToSharedRef(), ZOrderHud + 1);
	}
}

// 搭提示条
void AXWDemoPlayerController::BuildToastLayer(TWeakObjectPtr<AXWDemoPlayerController> WeakThis)
{
	// --- 提示条：上方居中，平时隐藏 --------------------------------------------
	ToastRoot =
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.0f, 80.0f, 0.0f, 0.0f))   // 顶栏高 66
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
}

// 搭地图心声气泡层
void AXWDemoPlayerController::BuildVoiceBubbleLayer(TWeakObjectPtr<AXWDemoPlayerController> WeakThis)
{
	// --- 地图心声气泡：地图标记之上、Slate 界面之下；跟着镜头每帧挪 ---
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
}

void AXWDemoPlayerController::BuildGameHud()
{
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);

	BuildTileIconLayers(WeakThis);

	BuildHighlightAndLabelLayers(WeakThis);

	// 面板、常驻层、布告、剧情、暂停菜单都是 C3 的页（`UI/C3/`）；这里只搭地图上的几层与提示条
	bGameHudBuilt = true;

	BuildWhisperLayer(WeakThis);

	BuildToastLayer(WeakThis);

	BuildVoiceBubbleLayer(WeakThis);

	// 搭界面之前排着的剧情（主菜单读档）现在出；换语言重搭时也重出一遍
	if (StoryQueue.Num() > 0) { ShowStoryPage(false); }
	else if (AdvisorQueue.Num() > 0) { ShowStoryPage(true); }
	ShowNextNotice();   // 搭界面之前排着的布告（局内界面搭好才出）

	BuiltTextRevision = XWText::GetRevision();
}

void AXWDemoPlayerController::RemoveGameHud()
{
	bGameHudBuilt = false;
	RemoveWidget(VoiceRoot);
	VoiceBubbles.Reset();
	RemoveWidget(YieldLayerRoot);
	RemoveWidget(ResourceLayerRoot);
	RemoveWidget(HighlightLayerRoot);
	RemoveWidget(MapBannerRoot);
	RemoveWidget(MapLabelRoot);
	RemoveWidget(WhisperRoot);
	RemoveWidget(ToastRoot);
	YieldLayer.Reset();
	ResourceLayer.Reset();
	bPauseMenuOpen = false;
}

void AXWDemoPlayerController::RebuildForLanguage()
{
	const bool bPause = bPauseMenuOpen;
	// 布告、剧情、结局不动
	RemoveGameHud();
	BuildGameHud();
	if (bPause) { OpenPauseMenu(); }
}

void AXWDemoPlayerController::EnterGame()
{
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport || bGameHudBuilt)
	{
		return;
	}

	bInSetup = false;
	XWC3NewGame::Close();   // 开局向导
	Wizard.Reset();

	BuildGameHud();

	SetCameraLocked(false);
	SetGameInputMode();

	// --- 开局剧本 ---------------------------------------------
	//
	// ⚠️ 必须判**是不是真开局** —— `EnterGame()` 读档进来也会调
	//    （`XWDemoGameMode.cpp` 的 `BeginPlay` 读档分支），
	//    不分辨的话**每次读档都会把屏障那条重弹一遍**。
	//
	// 播什么在剧情表里：触发点「开局」上的剧情（开场、布告……），按表里的先后
	if (const AXWDemoGameMode* Mode = GetDemoMode())
	{
		if (Mode->IsFreshStart() && Mode->GetSimWorld() && Mode->GetSimWorld()->bStoryEngine)   // 剧情关着时开场也不播
		{
			PlayTriggerStories(TEXT("GameStart"));
		}
	}
}

// ---------------------------------------------------------------------------
// 每帧、热键、暂停菜单、输入与提示条（地图上的事在 XWDemoPlayerControllerMap.cpp，布告与剧情在 XWDemoPlayerControllerNotices.cpp）
// ---------------------------------------------------------------------------

// 地图心声气泡每帧的收放
void AXWDemoPlayerController::TickVoiceBubbles()
{
	if (VoiceBubbles.IsValid())
	{
		const AXWDemoGameMode* Mode = GetDemoMode();
		const FXWWorld* W = Mode ? Mode->GetSimWorld() : nullptr;
		const bool bOn = W && XWYogAbilities::IsInnerVoiceOn(*W);
		const int32 Turn = W ? W->GetCurrentTurn() : -1;
		if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get()) { VoiceBubbles->SetPersistent(Settings->GetVoiceBubbleMode() == 1); }   // 设置「心声气泡：一直」
		if (bOn && (!bVoiceWasOn || Turn != VoiceBurstTurn) && !IsHotkeyBlocked()) { VoiceBubbles->Burst(); VoiceBurstTurn = Turn; }
		else if ((!bOn && bVoiceWasOn) || (IsHotkeyBlocked() && VoiceBubbles->IsActive())) { VoiceBubbles->Clear(); }
		bVoiceWasOn = bOn;
	}
}

// F5 快速存档：大模型没答完、开局没做完时不让存
void AXWDemoPlayerController::QuickSave()
{
	if (AXWDemoGameMode* Mode = GetDemoMode())
	{
		if (Mode->IsModelThinking())   // 大模型这回合还没下完，不让存
		{
			ShowToast(XWText::Get(TEXT("Demo.SaveWhileThinking")), true);
			return;
		}
		if (Mode->IsYogStartPending())   // 开局没做完，不让存
		{
			ShowToast(XWText::Get(TEXT("Demo.SaveBeforeStart")), true);
			return;
		}
		const bool bOk = Mode->SaveGameTo(XWSaveFile::GetSlotPath(XWSaveFile::QuickSlot));
		ShowToast(bOk ? XWText::Get(TEXT("Demo.QuickSaved"))
			: XWText::Get(TEXT("Demo.QuickSaveFailed")), !bOk);
	}
}

void AXWDemoPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	XWC3Shell::Tick();   // 显示模式确认倒数
	if (Wizard.IsValid()) { Wizard->Tick(); }   // 开局向导：发起生成、重建 3D 预览
	// 地图心声气泡：心声打开那一下飘一阵，开着时每回合开始再飘一次；大面板开着时收掉
	TickVoiceBubbles();

	// 切语言或重读文字表后重建界面：放在 Tick 里，避开设置面板自己的按钮回调
	if (!bInSetup && bGameHudBuilt && BuiltTextRevision != XWText::GetRevision()) { RebuildForLanguage(); }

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

	UpdateMapPointer();   // 鼠标选格：弹窗、菜单开着时它自己清掉悬停
	TickCapitalPick();    // 选首都：开场播完自动进入，建好首都退出
	TickUnitControl(DeltaTime);   // 选人与移动：右键单击下令、路径预览
	TickMapLabels();              // 飘字
	if (Lens != EXWLens::None) { RefreshLens(false); }  // 透镜
	TickResearchNotices();        // 研究完成弹卡

	// 布告开着时同样走 Slate（UIOnly），Esc 被卡片自己吃掉 ——
	//    这一句还顺带**停了回合输入**（→ / F5 / F9 全在后面）
	if (bNoticeOpen || bStoryOpen)   // 剧情（开场页、对话）同样挡回合输入
	{
		return;
	}

	// 菜单打开时键盘走 Slate（UIOnly），Esc 由菜单自己处理，这里收不到
	if (bPauseMenuOpen)
	{
		if (!XWC3ShellPages::IsPauseOpen()) { ClosePauseMenu(); }   // 暂停菜单被 Esc 关掉了：这里收尾
		return;
	}

	if (WasInputKeyJustPressed(EKeys::Escape))
	{
		if (XWC3Capital::HandleEscape()) { return; }   // 选首都时关候选卡 / 问回不回地图设置
		if (SelectedPerson.IsSet()) { SelectPerson(FPersonHandle()); return; }   // 先取消选中
		if (MapLabels.IsValid() && MapLabels->SelectedCity.IsSet()) { SelectCity(FCityHandle()); if (MapHighlights.IsValid()) { MapHighlights->Selected = INDEX_NONE; } return; }   // 选中的城也先取消
		OpenPauseMenu();
		return;
	}

	// F5 快速存档 / F9 快速读档
	if (WasInputKeyJustPressed(EKeys::F5))
	{
		QuickSave();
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

	// L：编年史。有面板或选格模式开着时不触发
	if (WasInputKeyJustPressed(EKeys::L))
	{
		if (!IsHotkeyBlocked()) { ToggleNoticeLog(); }
		return;
	}

	// 格子上的产出、资源图标：玩家没有入口，只有开发命令 XW.TileIcons（ToggleTileIcons）

	// 快捷键：T 星位图 · P / R 教廷 · K 外交 · C 首都 · N 下一个没命令的人；有面板或选格模式开着时不触发
	for (const FKey& Key : { EKeys::T, EKeys::P, EKeys::R, EKeys::K, EKeys::C, EKeys::N })
	{
		if (!WasInputKeyJustPressed(Key)) { continue; }
		if (IsHotkeyBlocked()) { return; }
		bool bOk = false;
		const FString Note = HandleHotkey(Key.GetFName(), bOk);
		if (!bOk && !Note.IsEmpty()) { ShowToast(FText::FromString(Note), true); }
		return;
	}

	if (WasInputKeyJustPressed(EKeys::Enter))   // 同回合条按钮；→ 只管镜头
	{
		PressTurnButton();
	}
}

bool AXWDemoPlayerController::IsHotkeyBlocked() const
{
	return bGameOverOpen || bCapitalPicking;
}

FString AXWDemoPlayerController::HandleHotkey(FName Key, bool& bOutOk)
{
	bOutOk = false;
	if (IsHotkeyBlocked()) { return XWText::Str(TEXT("Demo.HotkeyBlocked")); }
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	if (!World) { return XWText::Str(TEXT("Demo.RewindNoGame")); }
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	if (Key == FName(TEXT("T")))   // 星位图
	{
		XWC3Stars::Open();
		bOutOk = true;
		return XWText::Str(TEXT("Demo.HotkeyStar"));
	}
	if (Key == FName(TEXT("P")) || Key == FName(TEXT("R")))   // 教廷（R 键也开这一页）
	{
		XWC3Regime::Open(0);
		bOutOk = true;
		return XWText::Str(TEXT("Demo.HotkeyPolicy"));
	}
	if (Key == FName(TEXT("K")))   // 外交：选接触过的第一国，页里能换
	{
		const FCivObservation Obs = XWObserve::ObserveCivilization(*World, Yog);
		if (Obs.Others.Num() == 0) { return XWText::Str(TEXT("Demo.HotkeyNoCiv")); }
		const FCivilizationHandle Target = Obs.Others[0].Handle;
		XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Nations, Target);
		bOutOk = true;
		const FCivilization* Civ = World->GetEntities().FindCivilization(Target);
		return XWText::Fmt(TEXT("Demo.HotkeyDiplo"), TEXT("Civ"), FText::FromString(Civ ? Civ->Name : FString(TEXT("?"))));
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
	// 暂停菜单
	RegisterShellHost();
	XWC3ShellPages::OpenPause();
	if (!bPauseMenuOpen) { bPauseMenuOpen = true; SetCameraLocked(true); }   // 开着时回合输入、快捷键都停（PlayerTick）
}

void AXWDemoPlayerController::RegisterShellHost()
{
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	FXWC3ShellHost Host;
	Host.bInGame = true;
	Host.Resume = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePauseMenu(); } };
	Host.GetTurn = [WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M ? M->GetCurrentTurn() : 0; };
	Host.SaveBlocked = [WeakThis]() -> FString
	{
		const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
		if (Mode && Mode->IsModelThinking()) { return XWText::Str(TEXT("UI.Shell.SaveBlockedThinking")); }   // 大模型这回合还没下完
		if (Mode && Mode->IsYogStartPending()) { return XWText::Str(TEXT("UI.Shell.SaveBlockedStart")); }   // 开局没做完
		return FString();
	};
	Host.Save = [WeakThis](const FString& ExistingPath, const FString& Name) -> FString
	{
		AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
		if (!Mode) { return XWText::Str(TEXT("SavePage.SaveFailed")); }
		if (Mode->IsModelThinking()) { return XWText::Str(TEXT("UI.Shell.SaveBlockedThinking")); }
		if (Mode->IsYogStartPending()) { return XWText::Str(TEXT("UI.Shell.SaveBlockedStart")); }
		if (!Mode->SaveManual(ExistingPath, Name)) { return XWText::Str(TEXT("SavePage.SaveFailed")); }
		WeakThis->ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.Saved")), TEXT("Name"), FText::FromString(Name)));
		return FString();
	};
	// ⚠️ 读档、回主菜单会拆掉局内界面：不在按钮回调里当场做，放到下一帧
	Host.Load = [WeakThis](const FString& Path)
	{
		if (!WeakThis.IsValid()) { return; }
		WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis, Path]()
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (!Mode) { return; }
			if (Mode->LoadGameFrom(Path)) { WeakThis->ClosePauseMenu(); WeakThis->ShowToast(XWText::Get(TEXT("Demo.Loaded"))); }   // 失败时菜单不关
			else { WeakThis->ShowToast(XWText::Get(TEXT("Demo.LoadFailedInGame")), true); }
		});
	};
	Host.SetTutorial = [WeakThis](bool bOn) { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->SetTutorialOn(bOn); } };
	Host.ToFront = [WeakThis]()
	{
		if (!WeakThis.IsValid()) { return; }
		WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->ReturnToFrontEnd(); } });
	};
	Host.Quit = [WeakThis]() { if (WeakThis.IsValid()) { UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false); } };
	XWC3Shell::SetHost(Host);
}

void AXWDemoPlayerController::ClosePauseMenu()
{
	XWC3ShellPages::ClosePause();
	if (bPauseMenuOpen) { bPauseMenuOpen = false; SetCameraLocked(false); SetGameInputMode(); }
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
