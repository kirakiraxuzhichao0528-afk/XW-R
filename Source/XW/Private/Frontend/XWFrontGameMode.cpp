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
#include "HAL/IConsoleManager.h"
#include "UI/SXWWebLayer.h"
#include "UI/XWWebBridge.h"
#include "UI/XWWebShell.h"
#include "UI/XWWebUI.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWShellPages.h"
#include "UI/C3/XWC3Shell.h"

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
			const FText Notice = Session->ConsumeFrontEndNotice();
			MainMenu->ShowNotice(Notice);

			// ER-6-10D D-0：从游戏关卡带回来的数据表错误（编辑器里直接运行关卡时查出的）
			const TArray<FString> DataErrors = Session->ConsumeFrontEndDataErrors();
			if (DataErrors.Num() > 0) { MainMenu->ShowDataErrors(DataErrors); }
			StartWeb();
			if (WebShell.IsValid())
			{
				WebShell->ShowNotice(Notice);
				if (DataErrors.Num() > 0) { WebShell->ShowDataErrors(DataErrors); }
			}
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
	if (MainMenu.IsValid()) { MainMenu->SetVisibility(EVisibility::Collapsed); }   // 主菜单是网页的（L9a-16）：Slate 这层只在工坊时露出来
	BuiltTextRevision = XWText::GetRevision();
}

/** ER-6-10D D-0：开局前统一检查数据表；有错就弹错误列表，返回 false（不开局） */
static bool PassDataCheck(const TSharedPtr<SXWMainMenu>& MainMenu, const TSharedPtr<FXWWebShell>& WebShell)
{
	TArray<FString> Errors;
	if (XWData::CheckAll(Errors) == 0) { return true; }
	if (MainMenu.IsValid()) { MainMenu->ShowDataErrors(Errors); }
	if (WebShell.IsValid()) { WebShell->ShowDataErrors(Errors); }
	else { XWC3Shell::ShowDataErrors(Errors); }   // C3 第 23 步
	return false;
}

// ---------------------------------------------------------------------------
// 网页主菜单（第一版落地 L9a-15）
// ---------------------------------------------------------------------------

static TAutoConsoleVariable<int32> CVarXWOldMenu(TEXT("xw.ui.oldmenu"), 0, TEXT("C3 step 23: 1 = front menu uses the old web page instead of the new C3 main menu (removed in step 26)"));

void AXWFrontPlayerController::StartWeb()
{
	if (WebUI.IsValid() || !GEngine || !GEngine->GameViewport) { return; }
	TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);
	if (CVarXWOldMenu.GetValueOnGameThread() == 0)   // C3 第 23 步（23-1 甲）：新主菜单
	{
		FXWC3ShellHost C3;
		// 开局、读档会切关卡：放到下一帧（不在按钮回调里拆界面）
		C3.NewGame = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (WeakThis.IsValid()) { WeakThis->StartNewGame(); } }); } };
		C3.Load = [WeakThis](const FString& Path) { if (WeakThis.IsValid()) { WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis, Path]() { if (WeakThis.IsValid()) { WeakThis->LoadGame(Path); } }); } };
		C3.Workshop = [WeakThis]()   // 工坊不重做（23-11 甲）：新主菜单收起，露出 Slate 工坊页；回到主页时 Tick 里接回去
		{
			if (!WeakThis.IsValid() || !WeakThis->MainMenu.IsValid()) { return; }
			WeakThis->bInWorkshop = true;
			XWC3ShellPages::CloseMainMenu();
			WeakThis->MainMenu->SetVisibility(EVisibility::Visible);
			WeakThis->MainMenu->ShowWorkshopPage();
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetWidgetToFocus(WeakThis->MainMenu);
			WeakThis->SetInputMode(Mode);
		};
		C3.Quit = [WeakThis]() { if (WeakThis.IsValid()) { UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false); } };
		XWC3Shell::SetHost(C3);
		XWC3Shell::SyncGuideVariable();
		XWC3ShellPages::OpenMainMenu();
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		bShowMouseCursor = true;
		return;
	}
	FXWWebShellHost Host;
	Host.NewGame = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->StartNewGame(); } };
	Host.Load = [WeakThis](const FString& Path) { if (WeakThis.IsValid()) { WeakThis->LoadGame(Path); } };
	Host.Workshop = [WeakThis]()
	{
		if (!WeakThis.IsValid() || !WeakThis->MainMenu.IsValid()) { return; }
		// 工坊不重做（O5）：翻到 Slate 工坊页，网页收起；回到主页时 Tick 里接回去
		WeakThis->bInWorkshop = true;
		WeakThis->WebShell->Close();
		WeakThis->MainMenu->SetVisibility(EVisibility::Visible);
		WeakThis->MainMenu->ShowWorkshopPage();
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetWidgetToFocus(WeakThis->MainMenu);
		WeakThis->SetInputMode(Mode);
	};
	Host.Quit = [WeakThis]() { if (WeakThis.IsValid()) { UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false); } };
	WebShell = MakeShared<FXWWebShell>(MoveTemp(Host));
	WebShell->Open();
	FXWWebUIHooks Hooks;   // 前台没有世界：只推不等文明的话题、不下指令
	Hooks.GetWorld = []() -> const FXWWorld* { return nullptr; };
	Hooks.Action = [WeakThis](const FString& Name, const FString& Arg) { if (WeakThis.IsValid()) { WeakThis->HandleWebAction(Name, Arg); } };
	WebUI = MakeShared<FXWWebUI>(MoveTemp(Hooks));
	WebUI->SetLocalTopic(TEXT("shell"), [WeakThis]() -> TSharedPtr<FJsonObject> { return WeakThis.IsValid() && WeakThis->WebShell.IsValid() ? WeakThis->WebShell->BuildTopic() : nullptr; }, true);
	WebUI->SetLocalTopic(TEXT("prefs"), []() -> TSharedPtr<FJsonObject> { return FXWWebShell::BuildPrefs(); }, true);
	WebUI->Start(60, TEXT("front.html?ingame"));   // Slate 主菜单（10）之上
}

void AXWFrontPlayerController::HandleWebAction(const FString& Name, const FString& Arg)
{
	UE_LOG(LogTemp, Display, TEXT("[XW.Web] front action %s %s"), *Name, Name == TEXT("shell.key") ? TEXT("(hidden)") : *Arg);   // 密钥不进日志
	if (Name == TEXT("shell.ready")) { bWebReady = true; ShowWebMenu(); return; }
	if (Name == TEXT("page") || !WebShell.IsValid()) { return; }
	// 开局、读档会切关卡：放到下一帧（不在网页的回调里拆网页层）
	if (Name == TEXT("shell.new") || Name == TEXT("shell.load") || Name == TEXT("shell.continue"))
	{
		TWeakObjectPtr<AXWFrontPlayerController> WeakThis(this);
		GetWorldTimerManager().SetTimerForNextTick([WeakThis, Name, Arg]() { if (WeakThis.IsValid() && WeakThis->WebShell.IsValid()) { WeakThis->WebShell->HandleAction(Name, Arg); } });
		return;
	}
	if (!WebShell->HandleAction(Name, Arg)) { UE_LOG(LogTemp, Warning, TEXT("[XW.Web] unknown front action %s"), *Name); }
	if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
}

void AXWFrontPlayerController::ShowWebMenu()
{
	if (!bWebReady || bInWorkshop || !WebUI.IsValid() || !MainMenu.IsValid()) { return; }
	MainMenu->SetVisibility(EVisibility::Collapsed);
	if (WebShell.IsValid() && !WebShell->IsOpen()) { WebShell->Open(); }
	FInputModeUIOnly Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	if (WebUI->GetLayer().IsValid()) { Mode.SetWidgetToFocus(WebUI->GetLayer()); }
	SetInputMode(Mode);
	if (WebUI->GetLayer().IsValid()) { WebUI->GetLayer()->FocusView(); }
	WebUI->RefreshSoon();
}

void AXWFrontPlayerController::StartNewGame()
{
	if (bStarting || !PassDataCheck(MainMenu, WebShell))
	{
		if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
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
	if (bStarting || SavePath.IsEmpty() || !PassDataCheck(MainMenu, WebShell))
	{
		if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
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
	if (!WebUI.IsValid()) { XWC3Shell::ShowLoading(LoadingText); }   // C3 第 23 步：新主菜单换成「正在进入……」
	if (WebShell.IsValid() && WebUI.IsValid())   // 网页主菜单也换成「正在进入……」
	{
		WebShell->ShowLoading(LoadingText.IsEmpty() ? XWText::Get(TEXT("MainMenu.Loading")) : LoadingText);
		WebUI->RefreshSoon();
		WebUI->Tick(0.0f);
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
	if (WebUI.IsValid()) { WebUI->Shutdown(); WebUI.Reset(); }
	WebShell.Reset();
	XWC3ShellPages::CloseMainMenu();   // C3 第 23 步：视口跨关卡留着，主菜单别带进游戏关卡

	// ⚠️ 界面缩放写在 CDO 上，编辑器内退出游戏要还原，否则留在编辑器进程里
	UXWGameUserSettings::RestoreEditorUIScale();
	UXWGameUserSettings::RestoreEditorLanguage();

	Super::EndPlay(EndPlayReason);
}

void AXWFrontPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 切语言或重读文字表后重建主菜单（日语版 T-3）：放在 Tick 里，避开设置页自己的按钮回调；正在切关卡时不动
	if (WebUI.IsValid()) { WebUI->Tick(DeltaSeconds); }
	if (WebShell.IsValid()) { WebShell->Tick(); }   // 显示模式确认倒数
	XWC3Shell::Tick();   // C3 第 23 步：同上
	if (bInWorkshop && MainMenu.IsValid() && MainMenu->IsOnMainPage())   // 从 Slate 工坊回来：接回主菜单
	{
		bInWorkshop = false;
		if (WebUI.IsValid()) { ShowWebMenu(); }
		else
		{
			MainMenu->SetVisibility(EVisibility::Collapsed);
			XWC3ShellPages::OpenMainMenu();
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			SetInputMode(Mode);
		}
	}

	if (RootWidget.IsValid() && !bStarting && BuiltTextRevision != XWText::GetRevision() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(RootWidget.ToSharedRef());
		RootWidget.Reset();
		MainMenu.Reset();
		BuildMenu();
		if (MainMenu.IsValid())
		{
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetWidgetToFocus(MainMenu);
			SetInputMode(Mode);
		}
		// 网页的文字是按语言拉过去的：重载一遍，起来以后再报 shell.ready
		if (WebUI.IsValid()) { bWebReady = false; WebUI->Reload(); }
	}

	if (BackgroundCamera)
	{
		CurrentYaw = FMath::Fmod(CurrentYaw + YawDegreesPerSecond * DeltaSeconds, 360.0f);
		BackgroundCamera->SetActorRotation(FRotator(CameraPitch, CurrentYaw, 0.0f));
	}
}
