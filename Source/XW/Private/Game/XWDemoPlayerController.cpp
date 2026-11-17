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
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "World/Observation.h"

namespace
{
	// 视口里的层级：地图文字层贴着地图最底下，心声气泡、低语在其上；提示条最上（暂停菜单里保存后也要看得见）。
	// 面板、布告、剧情、暂停菜单都是 C3 的页（`UI/C3/`），层级归它们自己的宿主
	constexpr int32 ZOrderYieldLayer = 5;
	constexpr int32 ZOrderHighlightLayer = 4;   // 地图高亮压在产出图标之下（A-4b）
	constexpr int32 ZOrderMapBanner = 3;        // 城市横幅压在地图高亮之下：邻格的路径回合数、倒计时、飘字不被它盖住（A-6 验收）
	constexpr int32 ZOrderHud = 10;
	constexpr int32 ZOrderVoiceBubbles = 8;     // 地图心声气泡（L9a-2）：城市横幅、产出图标之上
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
	StartSetupWizard();   // 开局向导（C3 第 24 步）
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

	// 面板、常驻层、布告、剧情、暂停菜单都是 C3 的页（`UI/C3/`，第 1 ~ 25 步）；这里只搭地图上的几层与提示条
	bGameHudBuilt = true;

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
					Px = XWFisheye::RenderToDisplay(Px, FVector2D(SizeX, SizeY));   // 鱼眼（画风重做）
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
	XWC3NewGame::Close();   // C3 第 24 步
	Wizard.Reset();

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
		if (Mode->IsFreshStart() && Mode->GetSimWorld() && Mode->GetSimWorld()->bStoryEngine)   // 剧情关着时开场也不播（2026-11-04）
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
	// 鱼眼（画风重做）：屏幕上看到的点是渲染图里另一点，先换回去再反投影
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	const FVector2D Px = XWFisheye::DisplayToRender(ScreenPx, FVector2D(SizeX, SizeY));
	if (!Renderer || !DeprojectScreenPositionToWorld(Px.X, Px.Y, Origin, Direction)) { return INDEX_NONE; }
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
	if (bClick)
	{
		MapHighlights->Selected = Tile;
		if (Tile != INDEX_NONE) { OnTileClicked.Broadcast(Tile); }
	}
	return Tile;
}

FString AXWDemoPlayerController::DescribePointerAt(const FVector2D* ViewportPx) const
{
	FString Out = FString::Printf(TEXT("Pick-blocking switches: notice %d / story %d / menu %d / right button held %d / mouse shown %d | choosing capital %d"),
		bNoticeOpen, bStoryOpen, bPauseMenuOpen, IsInputKeyDown(EKeys::RightMouseButton), (bool)bShowMouseCursor, bCapitalPicking);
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
	const bool bBlocked = bNoticeOpen || bStoryOpen || bPauseMenuOpen || IsInputKeyDown(EKeys::RightMouseButton) || !bShowMouseCursor;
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

AXWDemoPlayerController::FCapitalTileInfo AXWDemoPlayerController::DescribeTileForCapital(int32 Tile) const
{
	FCapitalTileInfo Info;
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

	// 透镜：只亮 5 处候选城址各半径 `CandidateSight` 的那几片（2.0 落地 B1-3，世界构造第六、七节），里面能建首都的格按城址分分 5 档，不能建的不上色
	XWYogStart::RecommendSites(*World, World->YogStartParams.RecommendedSites, CapitalSites);
	TSet<int32> Lit;
	XWYogStart::GetCandidateAreas(*World, CapitalSites, Lit);
	struct FScored { int32 Tile; float Score; };
	TArray<FScored> Scored;
	for (int32 Tile : Lit)
	{
		if (XWYogStart::WhyNotSite(*World, Tile).IsEmpty()) { Scored.Add({ Tile, XWCivBirth::ScoreCitySite(Tile, *World) }); }
	}
	Scored.Sort([](const FScored& A, const FScored& B) { return A.Score != B.Score ? A.Score < B.Score : A.Tile < B.Tile; });
	MapHighlights->TileFills.Reset();
	for (int32 I = 0; I < Scored.Num(); ++I) { MapHighlights->TileFills.Add(Scored[I].Tile, CapitalBands[FMath::Min(4, I * 5 / FMath::Max(1, Scored.Num()))]); }

	// 推荐城址：金色描边 + 名次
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
	CapitalPickedTile = INDEX_NONE;
	CapitalClickHandle = OnTileClicked.AddUObject(this, &AXWDemoPlayerController::OnCapitalTileClicked);
	PlayStory(TEXT("Advisor.PickCapital"));   // 犹格说一句（新手指引关着就不说）
	{
		// C3 第 24 步（24-12 甲）：说明、候选卡、键位是 C3 的一层；地图上的亮片与标号在这里
		FXWC3CapitalHost C3;
		C3.GetSites = [WeakThis](TArray<FXWC3CapitalSite>& Out)
		{
			if (!WeakThis.IsValid()) { return; }
			for (int32 I = 0; I < WeakThis->CapitalSites.Num(); ++I)
			{
				const FCapitalTileInfo Info = WeakThis->DescribeTileForCapital(WeakThis->CapitalSites[I]);
				FXWC3CapitalSite S;
				S.Tile = WeakThis->CapitalSites[I]; S.Rank = I + 1; S.Score = Info.Score;
				S.Terrain = Info.Terrain; S.Yields = Info.Yields; S.Resource = Info.Resource; S.Water = Info.Water;
				Out.Add(S);
			}
		};
		C3.WhyNot = [WeakThis](int32 Tile, const FString& Name) -> FString
		{
			const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const FXWWorld* W = M ? M->GetSimWorld() : nullptr;
			if (!W) { return FString(TEXT("-")); }
			if (Name.IsEmpty()) { return XWText::Str(TEXT("UI.Capital.NeedName")); }
			const EYogStartResult R = XWYogStart::CheckFound(*W, Tile, Name);
			return R == EYogStartResult::Ok ? FString() : FString(GetYogStartResultName(R));
		};
		C3.SuggestName = [WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M && M->GetSimWorld() ? XWYogStart::SuggestCityName(*M->GetSimWorld()) : FString(); };
		C3.Found = [WeakThis](int32 Tile, const FString& Name)
		{
			AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			const EYogStartResult R = M ? M->FoundYogCapital(Tile, Name) : EYogStartResult::NoCivilization;
			if (R != EYogStartResult::Ok && WeakThis.IsValid()) { WeakThis->ShowToast(FText::FromString(GetYogStartResultName(R)), true); }
		};
		C3.Focus = [WeakThis](int32 Tile) { if (WeakThis.IsValid()) { WeakThis->FocusCameraOnTile(Tile); if (WeakThis->MapHighlights.IsValid()) { WeakThis->MapHighlights->Selected = Tile; } } };
		C3.BackToSetup = [WeakThis]()   // 24-6 甲：照「新游戏」的路子重开开局设置，参数留着
		{
			if (!WeakThis.IsValid()) { return; }
			WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]()
			{
				if (!WeakThis.IsValid()) { return; }
				if (UXWSessionSubsystem* Session = WeakThis->GetGameInstance() ? WeakThis->GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr) { Session->RequestSetup(); }
				UGameplayStatics::OpenLevel(WeakThis.Get(), FName(XWMaps::Game));
			});
		};
		XWC3Capital::Begin(C3);
	}
	UE_LOG(LogTemp, Display, TEXT("[XW] Choose capital: %d buildable tiles, %d recommended"), Scored.Num(), CapitalSites.Num());
}

void AXWDemoPlayerController::EndCapitalPick()
{
	if (!bCapitalPicking) { return; }
	bCapitalPicking = false;
	XWC3Capital::End();   // C3 第 24 步
	CapitalPickedTile = INDEX_NONE;
	OnTileClicked.Remove(CapitalClickHandle);
	if (MapHighlights.IsValid())
	{
		MapHighlights->TileFills.Reset();
		MapHighlights->Markers.Reset();
		MapHighlights->Selected = INDEX_NONE;
	}
	CapitalSites.Reset();
	ApplyLens();   // 透镜（E-1）
}

void AXWDemoPlayerController::OnCapitalTileClicked(int32 Tile)
{
	if (!bCapitalPicking || !GEngine || !GEngine->GameViewport) { return; }
	// C3 第 24 步：只有候选出卡；别的格提示不能建的原因
	if (XWC3Capital::OnTileClicked(Tile)) { CapitalPickedTile = Tile; return; }
	const FCapitalTileInfo Info = DescribeTileForCapital(Tile);
	ShowToast(FText::FromString(Info.WhyNot.IsEmpty() ? XWText::Str(TEXT("Capital.OnlyCandidates")) : Info.WhyNot), true);
}

void AXWDemoPlayerController::ConfirmCapitalForDev(const FString& Name)
{
	// 开发命令：在上一次左键出卡的那处候选建都（同候选卡的「在此建都」）
	if (!bCapitalPicking || CapitalPickedTile == INDEX_NONE) { return; }
	AXWDemoGameMode* Mode = GetDemoMode();
	const int32 At = CapitalPickedTile;
	const FString Use = Name.IsEmpty() && Mode && Mode->GetSimWorld() ? XWYogStart::SuggestCityName(*Mode->GetSimWorld()) : Name;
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
	if (XWC3Capital::IsActive())   // C3 第 24 步：数字键 1 ~ 5 切换候选
	{
		const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		for (int32 I = 0; I < 5; ++I) { if (WasInputKeyJustPressed(Digits[I])) { XWC3Capital::ShowSite(I); } }
	}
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
	const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(*World);
	if (Yog.IsSet())
	{
		TArray<FPlayerEvent> FromWorld;
		XWPlayerEvents::Collect(*World, Yog, FromWorld);
		Out.Append(FromWorld);
	}
	Out.StableSort([](const FPlayerEvent& A, const FPlayerEvent& B) { return A.bBlocking && !B.bBlocking; });
}

void AXWDemoPlayerController::GoToEvent(const FPlayerEvent& Event)
{
	if (Event.Tile != INDEX_NONE) { FocusCameraOnTile(Event.Tile); }
	if (Event.Kind == TEXT("Story")) { ShowAwaitingStories(); }                         // 剧情：再弹出来
	else if ((Event.Kind == TEXT("Idle") || Event.Kind == TEXT("Downed")) && Event.Person.IsSet()) { SelectPerson(Event.Person); }   // 轮到出手（A-6b）、有人没命令（A-7c）、自己人倒下（B-d）：选中他
	else if ((Event.Kind == TEXT("Starving") || Event.Kind == TEXT("Production")) && Event.City.IsSet()) { SelectCity(Event.City); }   // 饿肚子（B-d）、生产队列空了（A-8a）：选中那座城
	else if (Event.Kind == TEXT("Research")) { XWC3Stars::Open(); }   // 研究空了：打开星位图（C3 第 18 步）
	else if (Event.Kind == TEXT("YogCapital") && bCapitalPicking) { FocusNextCapitalSite(); }   // 选首都：镜头对到推荐城址
	ShowToast(FText::FromString(Event.Text));
}

void AXWDemoPlayerController::IssueKingCommand(ECommandVerb Verb, bool bFlag)
{
	// 王的指令（第一版落地 L3a；现在只有 V 键的心声开关）：走指令层，进指令日志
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
	if (Mode->IsYogStartPending() && Events.Num() > 0 && Events[0].bBlocking)   // 2.0 Z2：只有开局挡人，之后托管替玩家办
	{
		GoToEvent(Events[0]);
		return;
	}
	if (XWC3Hud::IsOpen()) { XWC3Hud::PressEndYear(); return; }   // C3 10b：结束这一年（有突发不走、该开临世出进入提醒）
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

void AXWDemoPlayerController::SelectPerson(FPersonHandle Person)
{
	SelectedPerson = Person;
	PathPreviewTile = INDEX_NONE;
	RefreshSelectionHighlights();
}

uint32 AXWDemoPlayerController::GetPanelStamp() const
{
	// 世界只经指令层改（C0-08）：回合 + 指令条数就能看出世界变没变；大模型答回来补跑规则时看「在不在答」
	const AXWDemoGameMode* Mode = GetDemoMode();
	const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
	uint32 H = World ? HashCombine(GetTypeHash(World->GetCurrentTurn()), GetTypeHash(World->CommandLog.Num())) : 0;
	H = HashCombine(H, GetTypeHash(Mode && Mode->IsModelThinking()));
	// 界面这一头：选中的人与城、开着的透镜
	H = HashCombine(H, GetTypeHash(SelectedPerson));
	H = HashCombine(H, GetTypeHash(MapLabels.IsValid() ? MapLabels->SelectedCity : FCityHandle()));
	H = HashCombine(H, GetTypeHash((uint8)Lens));
	return H;
}

// ---------------------------------------------------------------------------
// 失败画面（玩家介入 E-9）
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::OpenGameOver(bool bAwakening)
{
	// C3 第 25 步（25-9 甲）：新结局页；bAwakening 不再分画面
	(void)bAwakening;
	if (bGameOverOpen) { return; }
	bGameOverOpen = true;
	XWC3Ending::Open(NAME_None, false);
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
	RefreshBattleHighlights(*World, *P);   // 攻击范围、交战区域（A-6b）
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
	if (City.IsSet())   // 开城市面板、外交走 C3 的右键菜单与链接（第 11、13、17 步）
	{
		SelectCity(City);
		return;
	}
	SelectCity(FCityHandle());
	SelectPerson(FindOwnPersonAt(Tile));   // 点到自己人就选他；点别处取消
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
		if (RightDrag < 3.0f && XWC3Hud::IsOpen() && !bCapitalPicking) { XWC3Hud::OnMapRightClick(RightPressTile); }   // C3 第 11 步：常驻层开着时右键出地图菜单（XWC3Menus）、或取消选目标（11-8 甲）
		else if (RightDrag < 3.0f && RightPressTile != INDEX_NONE && SelectedPerson.IsSet() && !bCapitalPicking) { OrderSelectedTo(RightPressTile); }
		RightPressTile = INDEX_NONE;
	}
	if (SelectedPerson.IsSet() && FPlatformTime::Seconds() - SelectionRefreshedAt > 0.5)   // 人走了、回合过了：范围跟着变
	{
		RefreshSelectionHighlights();
		PathPreviewTile = INDEX_NONE;
	}
	UpdatePathPreview();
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

	// 交战区域（米白细轮廓）：交战里的城与人站的格（出手顺序看 C3 第 19 步观战）
	const int32 Z = XWBattleState::FindZoneOf(World, SelectedPerson);
	if (Z != INDEX_NONE)
	{
		const FBattleZone& Zone = World.BattleZones[Z];
		TArray<int32> ZoneTiles;
		for (int32 I = 0; I < Zone.Order.Num(); ++I)
		{
			if (const FCityHandle CityHandle = Zone.CityAt(I); CityHandle.IsSet())
			{
				if (const FCity* City = World.GetCities().Find(CityHandle)) { ZoneTiles.AddUnique(City->CenterTile); }
				continue;
			}
			const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
			if (P && P->IsOnMap()) { ZoneTiles.AddUnique(P->TileIndex); }
		}
		MapHighlights->SetRange(BattleZoneId, ZoneTiles, XWHighlightColors::Zone, /*bFill*/ false, 1.4f);
	}
	else { MapHighlights->ClearRange(BattleZoneId); }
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
	if (!C) { MapHighlights->ClearRange(CityTerritoryId); return; }
	SelectPerson(FPersonHandle());   // 选城就不选人
	MapHighlights->Selected = C->CenterTile;
	MapHighlights->SetRange(CityTerritoryId, C->OwnedTiles, XWHighlightColors::Selected, /*bFill*/ false, 1.4f);
}

// ---------------------------------------------------------------------------
// 透镜（玩家介入 E-1）
// ---------------------------------------------------------------------------

bool AXWDemoPlayerController::ToggleTileIcons()
{
	if (YieldLayer.IsValid()) { YieldLayer->ToggleShowing(); }
	if (ResourceLayer.IsValid()) { ResourceLayer->ToggleShowing(); }
	return YieldLayer.IsValid() && YieldLayer->IsShowing();
}

void AXWDemoPlayerController::SetLens(EXWLens InLens)
{
	Lens = InLens;
	if (Lens == EXWLens::None) { LensData = FXWLensData(); ClearLensDrawing(); return; }
	RefreshLens(true);
}

void AXWDemoPlayerController::RefreshLens(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	const uint32 Stamp = GetPanelStamp();
	if (!bForce && LensAt >= 0.0 && LensStamp == Stamp) { return; }
	LensAt = Now;
	LensStamp = Stamp;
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
	if (!bCapitalPicking) { MapHighlights->TileFills.Reset(); MapHighlights->Markers.Reset(); }
}

void AXWDemoPlayerController::ApplyLens()
{
	if (!MapHighlights.IsValid() || bCapitalPicking) { return; }   // 选首都自己占着填色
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
		Args.Other = XWProgress::DescribeUnlocksLine(*World, E.Id);   // C3 第 18 步（18-1 甲）搬进 XWCore 的说明
		if (!XWC3Hud::IsOpen()) { ShowNotice(TEXT("Notice.ResearchDone"), Args); }   // 研究完成弹卡（用户定甲）；C3 第 21 步：新常驻层开着时不弹（21-2 甲）
	}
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
	MapLabels->Lens = Lens;   // 地上的标照透镜收起（C3 第 26 步 O18）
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
	// 亲临那一片跟着世界亮、灭（L9a-14）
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
	XWC3Shell::Tick();   // C3 第 23 步：显示模式确认倒数
	if (Wizard.IsValid()) { Wizard->Tick(); }   // 开局向导（C3 第 24 步）：发起生成、重建 3D 预览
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

	UpdateMapPointer();   // 鼠标选格（A-4b）：弹窗、菜单开着时它自己清掉悬停
	TickCapitalPick();    // 选首都（A-4c）：开场播完自动进入，建好首都退出
	TickUnitControl(DeltaTime);   // 选人与移动（A-6a）：右键单击下令、路径预览
	TickMapLabels();              // 飘字（A-6c）
	if (Lens != EXWLens::None) { RefreshLens(false); }  // 透镜（E-1）
	TickResearchNotices();        // 研究完成弹卡（A-9b）

	// ⚠️⚠️ 布告开着时同样走 Slate（UIOnly），Esc 被卡片自己吃掉 ——
	//    ⭐ 这一句还顺带**停了回合输入**（→ / F5 / F9 / Y 全在后面）
	if (bNoticeOpen || bStoryOpen)   // 剧情（开场页、对话）同样挡回合输入
	{
		return;
	}

	// ⚠️ 菜单打开时键盘走 Slate（UIOnly），Esc 由菜单自己处理，这里收不到
	if (bPauseMenuOpen)
	{
		if (!XWC3ShellPages::IsPauseOpen()) { ClosePauseMenu(); }   // 暂停菜单被 Esc 关掉了：这里收尾（C3 第 23 步）
		return;
	}

	if (WasInputKeyJustPressed(EKeys::Escape))
	{
		if (XWC3Capital::HandleEscape()) { return; }   // C3 第 24 步：选首都时关候选卡 / 问回不回地图设置
		if (SelectedPerson.IsSet()) { SelectPerson(FPersonHandle()); return; }   // 先取消选中（A-6a）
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

	// L：编年史（原布告日志 NB.2 的入口；C3 第 16 步）。有面板或选格模式开着时不触发
	if (WasInputKeyJustPressed(EKeys::L))
	{
		if (!IsHotkeyBlocked()) { ToggleNoticeLog(); }
		return;
	}

	// 格子上的产出、资源图标：2026-11-07 用户定玩家不再能开（原 Y 键删了），只留开发命令 XW.TileIcons（ToggleTileIcons）

	// V：心声开关（L5f 规则、L9a-2 接上；免费）。有面板或选格模式开着时不触发
	if (WasInputKeyJustPressed(EKeys::V))
	{
		if (!IsHotkeyBlocked())
		{
			const AXWDemoGameMode* Mode = GetDemoMode();
			const FXWWorld* World = Mode ? Mode->GetSimWorld() : nullptr;
			IssueKingCommand(ECommandVerb::SetInnerVoice, !(World && XWYogAbilities::IsInnerVoiceOn(*World)));
		}
		return;
	}

	// 快捷键（E-8b）：T 星位图 · P / R 教廷 · K 外交 · C 首都 · N 下一个没命令的人；有面板或选格模式开着时不触发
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
	if (Key == FName(TEXT("T")))   // C3 第 18 步星位图
	{
		XWC3Stars::Open();
		bOutOk = true;
		return XWText::Str(TEXT("Demo.HotkeyStar"));
	}
	if (Key == FName(TEXT("P")) || Key == FName(TEXT("R")))   // C3 第 14 步教廷（圣训页 2026-11-08 删，R 键也开这一页）
	{
		XWC3Regime::Open(0);
		bOutOk = true;
		return XWText::Str(TEXT("Demo.HotkeyPolicy"));
	}
	if (Key == FName(TEXT("K")))   // C3 第 17 步外交：选接触过的第一国，页里照旧能换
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
	// C3 第 23 步（23-1 甲）：暂停菜单
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	FXWC3ShellHost Host;
	Host.bInGame = true;
	Host.Resume = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePauseMenu(); } };
	Host.GetTurn = [WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M ? M->GetCurrentTurn() : 0; };
	Host.SaveBlocked = [WeakThis]() -> FString
	{
		const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
		if (Mode && Mode->IsModelThinking()) { return XWText::Str(TEXT("UI.Shell.SaveBlockedThinking")); }   // 大模型这回合还没下完（AI g2）
		if (Mode && Mode->IsYogStartPending()) { return XWText::Str(TEXT("UI.Shell.SaveBlockedStart")); }   // 开局没做完（A-4a）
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
	Host.GetLook = [WeakThis]()
	{
		const UWorld* World = WeakThis.IsValid() ? WeakThis->GetWorld() : nullptr;
		const UXWLookSubsystem* Looks = World ? World->GetSubsystem<UXWLookSubsystem>() : nullptr;
		return Looks ? (int32)Looks->GetCurrentLook() : -1;
	};
	Host.SelectLook = [WeakThis](int32 Look)   // 光照与天空挪进设置 · 画面（23-7 甲）：记进这一局的配置
	{
		AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
		if (Mode && Look >= 0 && Look < (int32)EXWLook::Num) { Mode->SetRunningLook((EXWLook)Look); }
	};
	Host.SetTutorial = [WeakThis](bool bOn) { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->SetTutorialOn(bOn); } };
	Host.ToFront = [WeakThis]()
	{
		if (!WeakThis.IsValid()) { return; }
		WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->ReturnToFrontEnd(); } });
	};
	Host.Quit = [WeakThis]() { if (WeakThis.IsValid()) { UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false); } };
	XWC3Shell::SetHost(Host);
	XWC3ShellPages::OpenPause();
	if (!bPauseMenuOpen) { bPauseMenuOpen = true; SetCameraLocked(true); }   // 开着时回合输入、快捷键都停（PlayerTick）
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
	// 原布告日志页（L9a-13）随网页层删了（C3 第 26 步）：L 键开编年史（第 16 步）；布告记录照旧在游戏模式的布告日志里（进存档）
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
