// Copyright Epic Games, Inc. All Rights Reserved.

#include "Frontend/XWFrontGameMode.h"
#include "Core/XWData.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

#include "Game/XWSessionSubsystem.h"
#include "Game/XWSaveFile.h"
#include "HAL/IConsoleManager.h"
#include "Game/XWGameUserSettings.h"
#include "Look/XWLookSubsystem.h"
#include "UI/SXWWorkshopPage.h"
#include "UI/XWWidgets.h"
#include "Core/XWText.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWShellPages.h"
#include "UI/C3/XWC3Shell.h"
#include "Game/XWGameLog.h"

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

	FInputModeUIOnly Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	if (GEngine && GEngine->GameViewport)
	{
		BuildVersionLabel();
		OpenMenu();

		// MF.8：从游戏关卡退回来时带的提示（读档失败的原因）；ER-6-10D D-0：带回来的数据表错误（编辑器里直接运行关卡时查出的）
		if (UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr)
		{
			const FText Notice = Session->ConsumeFrontEndNotice();
			if (!Notice.IsEmpty()) { UE_LOG(LogXW, Warning, TEXT("[XW.Front] notice: %s"), *Notice.ToString()); XWC3Shell::ShowNotice(XWText::Get(TEXT("UI.Shell.LoadFailed")), Notice); }   // 第 97 问乙 d
			const TArray<FString> DataErrors = Session->ConsumeFrontEndDataErrors();
			if (DataErrors.Num() > 0) { XWC3Shell::ShowDataErrors(DataErrors); }
		}
	}
}

void AXWFrontPlayerController::BuildVersionLabel()
{
	if (!GEngine || !GEngine->GameViewport) { return; }
	RootWidget =
		SNew(SOverlay)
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
static bool PassDataCheck()
{
	TArray<FString> Errors;
	if (XWData::CheckAll(Errors) == 0) { return true; }
	XWC3Shell::ShowDataErrors(Errors);
	return false;
}

// ---------------------------------------------------------------------------
// 主菜单（C3 第 23 步）
// ---------------------------------------------------------------------------

void AXWFrontPlayerController::OpenMenu()
{
	TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);
	FXWC3ShellHost C3;
	// 开局、读档会切关卡：放到下一帧（不在按钮回调里拆界面）
	C3.NewGame = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->StartNewGame(); } }); } };
	C3.Load = [WeakThis](const FString& Path) { if (WeakThis.IsValid()) { WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis, Path]() { if (WeakThis.IsValid()) { WeakThis->LoadGame(Path); } }); } };
	C3.Workshop = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenWorkshop(); } };
	C3.Quit = [WeakThis]() { if (WeakThis.IsValid()) { UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false); } };
	XWC3Shell::SetHost(C3);
	XWC3Shell::SyncGuideVariable();
	XWC3ShellPages::OpenMainMenu();
	bShowMouseCursor = true;
}

void AXWFrontPlayerController::OpenWorkshop()
{
	// 工坊不重做（23-11 甲）：新主菜单直接把 Slate 工坊页推到整页层，关掉时重开主菜单
	TSharedPtr<SXWLayerHost> LayerHost = SXWLayerHost::Get(true);
	if (!LayerHost.IsValid()) { return; }
	TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);
	TSharedRef<SXWWorkshopPage> Page = SNew(SXWWorkshopPage)
		.OnOpenCharacterMaker_Lambda([WeakThis]()   // 切关卡会拆界面：放到下一帧
		{
			if (WeakThis.IsValid()) { WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->OpenCharacterMaker(); } }); }
		})
		.OnClose_Lambda([WeakThis]()
		{
			if (WeakThis.IsValid()) { WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (WeakThis.IsValid() && !WeakThis->bStarting) { XWC3ShellPages::OpenMainMenu(); } }); }
		});
	LayerHost->Push(SXWLayerHost::ELayer::Page,
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(900.0f)
			.HeightOverride(520.0f)
			[
				Page
			]
		]);
	if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetKeyboardFocus(Page, EFocusCause::SetDirectly); }
}

void AXWFrontPlayerController::StartNewGame()
{
	if (bStarting || !PassDataCheck())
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
	if (bStarting || SavePath.IsEmpty() || !PassDataCheck())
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
	XWC3Shell::ShowLoading(LoadingText);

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
	XWC3ShellPages::CloseMainMenu();   // 视口跨关卡留着，主菜单（与工坊页）别带进游戏关卡

	// ⚠️ 界面缩放写在 CDO 上，编辑器内退出游戏要还原，否则留在编辑器进程里
	UXWGameUserSettings::RestoreEditorUIScale();
	UXWGameUserSettings::RestoreEditorLanguage();

	Super::EndPlay(EndPlayReason);
}

void AXWFrontPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	XWC3Shell::Tick();   // 显示模式确认倒数

	// 切语言或重读文字表后重建版本号（日语版 T-3；主菜单自己会重拼）；正在切关卡时不动
	if (RootWidget.IsValid() && !bStarting && BuiltTextRevision != XWText::GetRevision() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RootWidget.ToSharedRef());
		RootWidget.Reset();
		BuildVersionLabel();
	}

	if (BackgroundCamera)
	{
		CurrentYaw = FMath::Fmod(CurrentYaw + YawDegreesPerSecond * DeltaSeconds, 360.0f);
		BackgroundCamera->SetActorRotation(FRotator(CameraPitch, CurrentYaw, 0.0f));
	}
}

// 开发命令：前台不点鼠标直接读档（截图核对常驻层用，11-20）。不带名字 = 最新一份能读的
static FAutoConsoleCommandWithWorldAndArgs GXWFrontLoad(TEXT("XW.Front.Load"), TEXT("Front menu: load a save without clicking (for screenshots). Usage: XW.Front.Load [slot name]; no name = the latest loadable save"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AXWFrontPlayerController* PC = World ? Cast<AXWFrontPlayerController>(World->GetFirstPlayerController()) : nullptr;
		if (!PC) { UE_LOG(LogXW, Warning, TEXT("[XW.Front] XW.Front.Load: not on the front menu")); return; }
		FString Path;
		if (Args.Num() > 0) { Path = XWSaveFile::GetSlotPath(Args[0]); }
		else { FXWSaveSummary S; if (XWSaveFile::FindLatestLoadable(S)) { Path = S.Path; } }
		if (Path.IsEmpty()) { UE_LOG(LogXW, Warning, TEXT("[XW.Front] XW.Front.Load: no loadable save")); return; }
		UE_LOG(LogXW, Display, TEXT("[XW.Front] XW.Front.Load %s"), *Path);
		PC->LoadGame(Path);
	}));

// 开发命令：前台不点鼠标开新局（巡检截开局向导用，11-21）
static FAutoConsoleCommandWithWorld GXWFrontNew(TEXT("XW.Front.New"), TEXT("Front menu: start a new game without clicking (for the new-game wizard screenshots). Usage: XW.Front.New"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		AXWFrontPlayerController* PC = World ? Cast<AXWFrontPlayerController>(World->GetFirstPlayerController()) : nullptr;
		if (!PC) { UE_LOG(LogXW, Warning, TEXT("[XW.Front] XW.Front.New: not on the front menu")); return; }
		PC->StartNewGame();
	}));
