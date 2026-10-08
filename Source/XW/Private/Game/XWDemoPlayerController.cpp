// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWDemoPlayerController.h"

#include "World/Chronicle.h"
#include "World/XWWorld.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"

#include "Game/XWDemoGameMode.h"
#include "Game/XWGameUserSettings.h"
#include "Game/XWSaveFile.h"
#include "Game/XWSessionSubsystem.h"
#include "Look/XWLookSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "Render/XWMapCameraPawn.h"
#include "UI/SXWGameUI.h"
#include "UI/SXWNoticeCard.h"
#include "UI/SXWNoticeLog.h"
#include "UI/SXWNewGameWizard.h"
#include "UI/SXWTileYieldLayer.h"
#include "UI/SXWTileResourceLayer.h"
#include "UI/SXWViewpointBar.h"
#include "UI/XWStyle.h"

namespace
{
	// 视口里的层级：产出图标贴着地图最底下，回合条 / 向导在其上，暂停菜单再盖上去；
	// 提示条最上（暂停菜单里保存后也要看得见）
	constexpr int32 ZOrderYieldLayer = 5;
	constexpr int32 ZOrderHud = 10;
	constexpr int32 ZOrderPauseMenu = 100;
	// ⭐ 布告压在暂停菜单之上（NB.1）—— ⚠️ 当前唯一触发点是开局，两者碰不到一起
	constexpr int32 ZOrderNotice = 150;
	// ⭐ 日志面板压在布告之下（NB.2）—— ⚠️ 日志开着时收不到 L，也碰不到
	constexpr int32 ZOrderNoticeLog = 140;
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
	RemoveWidget(ToastRoot);
	RemoveWidget(NoticeRoot);
	RemoveWidget(NoticeLogRoot);
	RemoveWidget(YieldLayerRoot);
	RemoveWidget(ResourceLayerRoot);
	RemoveWidget(ViewpointBarRoot);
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
}

// ---------------------------------------------------------------------------
// 一局进行中
// ---------------------------------------------------------------------------

void AXWDemoPlayerController::EnterGame()
{
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport || TurnBarRoot.IsValid())
	{
		return;
	}

	bInSetup = false;
	RemoveWidget(WizardRoot);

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
			return WeakThis.IsValid() ? WeakThis->GetViewpointCivilization() : FCivilizationHandle();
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
			return WeakThis.IsValid() ? WeakThis->GetViewpointCivilization() : FCivilizationHandle();
		});
	GEngine->GameViewport->AddViewportWidgetContent(ResourceLayerRoot.ToSharedRef(), ZOrderYieldLayer);

	// --- 视角切换条：左上角 ---------------------------------------------------
	ViewpointBarRoot =
		SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(24.0f, 24.0f, 0.0f, 0.0f))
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
		];
	GEngine->GameViewport->AddViewportWidgetContent(ViewpointBarRoot.ToSharedRef(), ZOrderHud);

	// --- 回合条：右下角 ------------------------------------------------------
	TurnBarRoot =
		SNew(SBox)
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.0f, 0.0f, 32.0f, 32.0f))
		[
			SNew(SXWTurnBar)
			.Turn_Lambda([WeakThis]()
			{
				const AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				return Mode ? Mode->GetCurrentTurn() : 0;
			})
			.OnNextTurn_Lambda([WeakThis]()
			{
				if (AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr)
				{
					Mode->StepTurn();
				}
			})
		];
	GEngine->GameViewport->AddViewportWidgetContent(TurnBarRoot.ToSharedRef(), ZOrderHud);

	// --- 提示条：上方居中，平时隐藏 --------------------------------------------
	ToastRoot =
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.0f, 36.0f, 0.0f, 0.0f))
		.Visibility_Lambda([WeakThis]()
		{
			return (WeakThis.IsValid() && FPlatformTime::Seconds() < WeakThis->ToastUntil)
				? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
			.Padding(FMargin(24.0f, 10.0f))
			[
				SNew(STextBlock)
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.Text_Lambda([WeakThis]() { return WeakThis.IsValid() ? WeakThis->ToastText : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([WeakThis]()
				{
					return FSlateColor((WeakThis.IsValid() && WeakThis->bToastError) ? XWColors::CinnabarHi : XWColors::GoldHi);
				})
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(ToastRoot.ToSharedRef(), ZOrderToast);

	// --- 暂停菜单：建好但先不挂 ----------------------------------------------
	PauseMenuRoot =
		SAssignNew(PauseMenu, SXWPauseMenu)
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
				WeakThis->ShowToast(NSLOCTEXT("XWDemo", "SaveWhileThinking", "大模型思考中，稍后再存"), true);
				return false;
			}
			const bool bOk = Mode && Mode->SaveManual(ExistingPath, Name);
			if (bOk)
			{
				WeakThis->ShowToast(FText::Format(NSLOCTEXT("XWDemo", "Saved", "已保存：{0}"), FText::FromString(Name)));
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
				WeakThis->ShowToast(NSLOCTEXT("XWDemo", "Loaded", "已读取存档"));
			}
			else
			{
				WeakThis->ShowToast(NSLOCTEXT("XWDemo", "LoadFailedInGame", "读档失败：存档已损坏或不兼容"), true);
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

	SetCameraLocked(false);
	SetGameInputMode();

	// --- ⭐⭐ 开局剧本（NB.1）---------------------------------------------
	//
	// ⚠️⚠️ 必须判**是不是真开局** —— ⭐ `EnterGame()` 读档进来也会调
	//    （`XWDemoGameMode.cpp` 的 `BeginPlay` 读档分支），
	//    ⚠️ 不分辨的话**每次读档都会把屏障那条重弹一遍**。
	//
	// 弹什么在剧情表里：触发点「开局」上的布告，按表里的先后（A-3b）
	if (const AXWDemoGameMode* Mode = GetDemoMode())
	{
		if (Mode->IsFreshStart())
		{
			PlayTriggerNotices(TEXT("开局"));
		}
	}
}

void AXWDemoPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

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

	// ⚠️⚠️ 布告开着时同样走 Slate（UIOnly），Esc 被卡片自己吃掉 ——
	//    ⭐ 这一句还顺带**停了回合输入**（→ / F5 / F9 / Y 全在后面）
	if (bNoticeOpen)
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
				ShowToast(NSLOCTEXT("XWDemo", "SaveWhileThinking", "大模型思考中，稍后再存"), true);
				return;
			}
			const bool bOk = Mode->SaveGameTo(XWSaveFile::GetSlotPath(XWSaveFile::QuickSlot));
			ShowToast(bOk ? NSLOCTEXT("XWDemo", "QuickSaved", "已快速存档（F9 读取）")
				: NSLOCTEXT("XWDemo", "QuickSaveFailed", "快速存档失败"), !bOk);
		}
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F9))
	{
		if (AXWDemoGameMode* Mode = GetDemoMode())
		{
			const bool bOk = Mode->LoadGameFrom(XWSaveFile::GetSlotPath(XWSaveFile::QuickSlot));
			ShowToast(bOk ? NSLOCTEXT("XWDemo", "QuickLoaded", "已快速读档")
				: NSLOCTEXT("XWDemo", "QuickLoadFailed", "快速读档失败：没有快速存档，或存档不兼容"), !bOk);
		}
		return;
	}

	// ⭐⭐ L：布告日志（NB.2，用户定：只要快捷键，不动暂停菜单）
	//    ⚠️ 面板开着时键盘走 Slate，再按 L 关掉由面板自己处理
	if (WasInputKeyJustPressed(EKeys::L))
	{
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

	if (WasInputKeyJustPressed(EKeys::Right))
	{
		if (AXWDemoGameMode* Mode = GetDemoMode())
		{
			Mode->StepTurn();
		}
	}
}

void AXWDemoPlayerController::OpenPauseMenu()
{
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
		UE_LOG(LogTemp, Warning, TEXT("[XWNotice] 布告表里没有这条：%s"), *NoticeId);
		ShowToast(FText::Format(
			NSLOCTEXT("XWDemo", "NoticeMissing", "布告表里没有：{0}"), FText::FromString(NoticeId)), true);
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
		UE_LOG(LogTemp, Log, TEXT("[XWNotice]（静默）%s"), *Body.ToString());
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
	FXWNoticeText::Get().FindByWhen(FString(TEXT("编年史.")) + GetChronicleKindName(Entry.Kind), Defs);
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

void AXWDemoPlayerController::PlayTriggerNotices(const FString& Trigger)
{
	TArray<const FXWNoticeDef*> Defs;
	FXWNoticeText::Get().FindByWhen(Trigger, Defs);
	TArray<FString> Ids;
	for (const FXWNoticeDef* Def : Defs) { Ids.Add(Def->Id); }   // 先拷 Id：弹的过程中剧情表若被重读，指针会失效
	for (const FString& Id : Ids)
	{
		ShowNotice(Id);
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

	NoticeLogRoot = SNew(SXWNoticeLog)
		.Records(Mode->GetNoticeLog())
		.Chronicle(MoveTemp(Chronicle))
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
