// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWDemoPlayerController.h"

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
#include "UI/SXWNewGameWizard.h"
#include "UI/SXWTileYieldLayer.h"
#include "UI/SXWViewpointBar.h"
#include "UI/XWStyle.h"

namespace
{
	// 视口里的层级：产出图标贴着地图最底下，回合条 / 向导在其上，暂停菜单再盖上去；
	// 提示条最上（暂停菜单里保存后也要看得见）
	constexpr int32 ZOrderYieldLayer = 5;
	constexpr int32 ZOrderHud = 10;
	constexpr int32 ZOrderPauseMenu = 100;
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

	// MF.3：进关卡时应用界面缩放（设置里存的值）
	if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->ApplyUIScale();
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
	RemoveWidget(YieldLayerRoot);
	RemoveWidget(ViewpointBarRoot);
	YieldLayer.Reset();
	if (bPauseMenuOpen)
	{
		RemoveWidget(PauseMenuRoot);
	}
	PauseMenuRoot.Reset();
	PauseMenu.Reset();

	// ⚠️ 界面缩放写在 CDO 上，编辑器内退出游戏要还原，否则留在编辑器进程里
	UXWGameUserSettings::RestoreEditorUIScale();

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
				if (WeakThis.IsValid())
				{
					WeakThis->SetViewpointCivilization(Civ);
				}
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

	// ⭐ Y：地块产出图标显隐（对应文明6 那个产出图标开关）
	if (WasInputKeyJustPressed(EKeys::Y))
	{
		if (YieldLayer.IsValid())
		{
			YieldLayer->ToggleShowing();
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
