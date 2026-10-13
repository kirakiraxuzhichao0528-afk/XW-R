// Copyright Epic Games, Inc. All Rights Reserved.

#include "Frontend/XWFrontGameMode.h"
#include "Core/XWData.h"
#include "UI/SXWMainMenu.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

#include "Game/XWSessionSubsystem.h"
#include "Game/XWGameUserSettings.h"
#include "Look/XWLookSubsystem.h"
#include "UI/SXWMainMenu.h"
#include "UI/XWWidgets.h"
#include "Core/XWText.h"

// ============================================================================
// AXWFrontGameMode
// ============================================================================

AXWFrontGameMode::AXWFrontGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AXWFrontPlayerController::StaticClass();
}

void AXWFrontGameMode::BeginPlay()
{
	Super::BeginPlay();

	if (UXWLookSubsystem* Looks = GetWorld()->GetSubsystem<UXWLookSubsystem>())
	{
		Looks->SetLook(XWLooks::Default);
	}
}

// ============================================================================
// AXWFrontPlayerController
// ============================================================================

AXWFrontPlayerController::AXWFrontPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
	bShowMouseCursor = true;

	// ⚠️ 否则没有 Pawn 时相机管理器会把视角拉回控制器自己
	bAutoManageActiveCameraTarget = false;
}

void AXWFrontPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// MF.3：进关卡时应用界面缩放（设置里存的值）；JP-1：语言同理
	if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->ApplyUIScale();
		Settings->ApplyLanguage();
	}

	if (!IsLocalController())
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.Name = TEXT("XWFrontCamera");
	BackgroundCamera = GetWorld()->SpawnActor<ACameraActor>(
		FVector(0.0f, 0.0f, CameraHeight), FRotator(CameraPitch, 0.0f, 0.0f), Params);
	if (BackgroundCamera)
	{
		BackgroundCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		SetViewTarget(BackgroundCamera);
	}

	TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);

	if (GEngine && GEngine->GameViewport)
	{
		BuildMenu();

		// MF.8：从游戏关卡退回来时带的提示（读档失败的原因）
		UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
		if (Session && MainMenu.IsValid())
		{
			MainMenu->ShowNotice(Session->ConsumeFrontEndNotice());

			// ER-6-10D D-0：从游戏关卡带回来的数据表错误（编辑器里直接运行关卡时查出的）
			const TArray<FString> DataErrors = Session->ConsumeFrontEndDataErrors();
			if (DataErrors.Num() > 0) { MainMenu->ShowDataErrors(DataErrors); }
		}
	}

	FInputModeUIOnly Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	if (MainMenu.IsValid())
	{
		// ⭐ 键盘焦点给主菜单，Esc 才收得到
		Mode.SetWidgetToFocus(MainMenu);
	}
	SetInputMode(Mode);
}

void AXWFrontPlayerController::BuildMenu()
{
	if (!GEngine || !GEngine->GameViewport) { return; }
	TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);
	RootWidget =
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(MainMenu, SXWMainMenu)
			.OnNewGame_Lambda([WeakThis]()
			{
				if (WeakThis.IsValid()) { WeakThis->StartNewGame(); }
			})
			.OnLoadSave_Lambda([WeakThis](const FString& SavePath)
			{
				if (WeakThis.IsValid()) { WeakThis->LoadGame(SavePath); }
			})
			.OnOpenCharacterMaker_Lambda([WeakThis]()
			{
				if (WeakThis.IsValid()) { WeakThis->OpenCharacterMaker(); }
			})
			.OnQuit_Lambda([WeakThis]()
			{
				if (WeakThis.IsValid())
				{
					UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false);
				}
			})
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.0f, 0.0f, 28.0f, 20.0f))
		[
			SNew(SXWVersionLabel)
			.Visibility(EVisibility::HitTestInvisible)
		];
	GEngine->GameViewport->AddViewportWidgetContent(RootWidget.ToSharedRef(), 10);
	BuiltTextRevision = XWText::GetRevision();
}

/** ER-6-10D D-0：开局前统一检查数据表；有错就弹错误列表，返回 false（不开局） */
static bool PassDataCheck(const TSharedPtr<SXWMainMenu>& MainMenu)
{
	TArray<FString> Errors;
	if (XWData::CheckAll(Errors) == 0) { return true; }
	if (MainMenu.IsValid()) { MainMenu->ShowDataErrors(Errors); }
	return false;
}

void AXWFrontPlayerController::StartNewGame()
{
	if (bStarting || !PassDataCheck(MainMenu))
	{
		return;
	}
	bStarting = true;

	// ⭐ MF.5：开局向导搬进了游戏关卡 —— 这里只置「开局设置」标记，切过去后由 L_XWGame 显示向导
	//    会话里的开局配置不重置：上次在向导里调过的参数保留
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UXWSessionSubsystem* Session = GameInstance->GetSubsystem<UXWSessionSubsystem>())
		{
			Session->RequestSetup();
		}
	}

	OpenGameLevel(FText::GetEmpty());
}

void AXWFrontPlayerController::LoadGame(const FString& SavePath)
{
	if (bStarting || SavePath.IsEmpty() || !PassDataCheck(MainMenu))
	{
		return;
	}
	bStarting = true;

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UXWSessionSubsystem* Session = GameInstance->GetSubsystem<UXWSessionSubsystem>())
		{
			Session->RequestLoad(SavePath);
		}
	}

	OpenGameLevel(XWText::Get(TEXT("Front.LoadingSave")));
}

void AXWFrontPlayerController::OpenCharacterMaker()
{
	if (bStarting)
	{
		return;
	}
	bStarting = true;

	// ⚠️ 刻意**不置任何会话标记** —— ⭐ 捏人台与一局游戏无关，
	//    不生成世界、不跑回合。置了标记反而会让捏完回来时多一个脏状态。
	OpenLevelDeferred(XWMaps::MakerStage,
		XWText::Get(TEXT("Front.EnteringMaker")));
}

void AXWFrontPlayerController::OpenLevelDeferred(const TCHAR* LevelName, const FText& LoadingText)
{
	// ⭐ 先让「正在进入……」画出来一帧，下一帧再切关卡 ——
	//    OpenLevel 会卡住画面约 1 秒，不先给反馈看起来像点了没反应
	if (MainMenu.IsValid())
	{
		MainMenu->ShowLoading(LoadingText);
	}

	TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);
	const FName Target(LevelName);
	GetWorldTimerManager().SetTimerForNextTick([WeakThis, Target]()
	{
		if (WeakThis.IsValid())
		{
			UGameplayStatics::OpenLevel(WeakThis.Get(), Target);
		}
	});
}

void AXWFrontPlayerController::OpenGameLevel(const FText& LoadingText)
{
	OpenLevelDeferred(XWMaps::Game, LoadingText);
}

void AXWFrontPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RootWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RootWidget.ToSharedRef());
	}
	RootWidget.Reset();
	MainMenu.Reset();

	// ⚠️ 界面缩放写在 CDO 上，编辑器内退出游戏要还原，否则留在编辑器进程里
	UXWGameUserSettings::RestoreEditorUIScale();
	UXWGameUserSettings::RestoreEditorLanguage();

	Super::EndPlay(EndPlayReason);
}

void AXWFrontPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 切语言或重读文字表后重建主菜单（日语版 T-3）：放在 Tick 里，避开设置页自己的按钮回调；正在切关卡时不动
	if (RootWidget.IsValid() && !bStarting && BuiltTextRevision != XWText::GetRevision() && GEngine && GEngine->GameViewport)
	{
		const bool bSettings = MainMenu.IsValid() && MainMenu->IsOnSettingsPage();
		GEngine->GameViewport->RemoveViewportWidgetContent(RootWidget.ToSharedRef());
		RootWidget.Reset();
		MainMenu.Reset();
		BuildMenu();
		if (MainMenu.IsValid())
		{
			if (bSettings) { MainMenu->ShowSettingsPage(); }
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetWidgetToFocus(MainMenu);
			SetInputMode(Mode);
		}
	}

	if (BackgroundCamera)
	{
		CurrentYaw = FMath::Fmod(CurrentYaw + YawDegreesPerSecond * DeltaSeconds, 360.0f);
		BackgroundCamera->SetActorRotation(FRotator(CameraPitch, CurrentYaw, 0.0f));
	}
}
