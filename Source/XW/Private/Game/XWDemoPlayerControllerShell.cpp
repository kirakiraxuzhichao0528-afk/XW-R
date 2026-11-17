// Copyright Epic Games, Inc. All Rights Reserved.

// 开局向导的接线（C3 第 24 步）：画面是 `XWC3NewGame`（`SXWNewGamePage`），驱动是 `FXWC3Wizard`（参数、生成、校验、预览）；
// 这里只把向导要做的事（回主菜单、开始、重建 3D 预览、切观感）接到游戏模式上。页面自己调 `Wizard->HandleAction`，
// 控制器每帧调 `Wizard->Tick`（PlayerTick）。暂停菜单、存读档、设置在 `XWDemoPlayerController.cpp` 的 OpenPauseMenu（C3 第 23 步）。

#include "Game/XWDemoPlayerController.h"

#include "Game/XWDemoGameMode.h"
#include "TimerManager.h"
#include "Look/XWLookSubsystem.h"
#include "Game/XWSessionSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "UI/C3/SXWNewGamePage.h"
#include "UI/C3/XWC3Wizard.h"

void AXWDemoPlayerController::StartSetupWizard()
{
	UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
	if (Wizard.IsValid() || !Session) { return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	FXWC3WizardHost Host;
	// ⚠️ 开始、返回会拆掉向导：放到下一帧
	Host.Back = [WeakThis]()
	{
		if (!WeakThis.IsValid()) { return; }
		WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->ReturnToFrontEnd(); } });
	};
	Host.Start = [WeakThis](TSharedPtr<FMapGenContext> Context)
	{
		if (!WeakThis.IsValid() || !Context.IsValid()) { return; }
		WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis, Context]()
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (Mode) { Mode->StartFromSetup(Context); WeakThis->EnterGame(); }
		});
	};
	Host.RebuildPreview = [WeakThis](TSharedPtr<FMapGenContext> Context, const FXWRenderSettings& Render)
	{
		AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
		if (Mode && Context.IsValid()) { Mode->RebuildPreview(*Context, Render); }
	};
	Host.SelectLook = [WeakThis](int32 Look)
	{
		const UWorld* World = WeakThis.IsValid() ? WeakThis->GetWorld() : nullptr;
		if (UXWLookSubsystem* Looks = World ? World->GetSubsystem<UXWLookSubsystem>() : nullptr) { Looks->SetLook((EXWLook)Look); }
	};
	Host.PageChanged = [](int32) {};   // C3 第 24 步（24-5 甲）：两页都看 3D 预览，镜头都能动
	Wizard = MakeShared<FXWC3Wizard>(&Session->GetNewGameConfigMutable(), MoveTemp(Host));
	SetCameraLocked(false);
	XWC3NewGame::Open(Wizard, FXWC3Wizard::PageMap);   // C3 第 24 步（24-12 甲）
}
