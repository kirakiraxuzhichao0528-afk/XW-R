// Copyright Epic Games, Inc. All Rights Reserved.

// 外壳与弹窗的网页话题与动作（第一版落地 L9a-15）：晋升、打造、选首都、选人卡、暂停菜单（存读档、设置、光照与天空）。
// 状态照旧在控制器手里（`PromoteState`、`CraftState`、`bCapitalPicking`、`bChildPickOpen`……），这里只把它们登记成本局话题、
// 把网页点了的回到原来的处理；网页层关着时这几块还是 Slate（L9a-16 再删）。

#include "Game/XWDemoPlayerController.h"

#include "Core/XWText.h"
#include "Dom/JsonObject.h"
#include "Game/XWDemoGameMode.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"
#include "Look/XWLookSubsystem.h"
#include "UI/SXWWebLayer.h"
#include "UI/XWWebBridge.h"
#include "UI/XWWebShell.h"
#include "UI/XWWebWizard.h"
#include "Game/XWSessionSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenContext.h"
#include "UI/XWWebTopicsOpening.h"
#include "UI/XWWebTopicsPromote.h"
#include "UI/XWWebUI.h"
#include "World/XWWorld.h"
#include "World/YogStart.h"

void AXWDemoPlayerController::RegisterShellWebTopics()
{
	if (!WebUI.IsValid()) { return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	if (!WebShell.IsValid())   // 暂停菜单要做的事：同 Slate 暂停菜单（BuildGameHud 里 SXWPauseMenu 的几个回调）
	{
		FXWWebShellHost Host;
		Host.bInGame = true;
		Host.Resume = [WeakThis]() { if (WeakThis.IsValid()) { WeakThis->ClosePauseMenu(); } };
		Host.GetTurn = [WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M ? M->GetCurrentTurn() : 0; };
		Host.Save = [WeakThis](const FString& ExistingPath, const FString& Name) -> FString
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (!Mode) { return XWText::Str(TEXT("SavePage.SaveFailed")); }
			if (Mode->IsModelThinking()) { return XWText::Str(TEXT("Demo.SaveWhileThinking")); }   // 大模型这回合还没下完，不让存（AI g2）
			if (Mode->IsYogStartPending()) { return XWText::Str(TEXT("Demo.SaveBeforeStart")); }   // 开局没做完，不让存（A-4a）
			if (!Mode->SaveManual(ExistingPath, Name)) { return XWText::Str(TEXT("SavePage.SaveFailed")); }
			WeakThis->ShowToast(FText::FormatNamed(XWText::Get(TEXT("Demo.Saved")), TEXT("Name"), FText::FromString(Name)));
			return FString();
		};
		// ⚠️ 读档、回主菜单会拆掉局内界面（网页层在内）：不在网页的回调里当场做，放到下一帧
		Host.Load = [WeakThis](const FString& Path)
		{
			if (!WeakThis.IsValid()) { return; }
			WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis, Path]()
			{
				AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
				if (!Mode) { return; }
				// 不重新加载关卡，直接替换当前这一局（同 F9）；失败时菜单不关，当前这一局不受影响
				if (Mode->LoadGameFrom(Path)) { WeakThis->ClosePauseMenu(); WeakThis->ShowToast(XWText::Get(TEXT("Demo.Loaded"))); }
				else { WeakThis->ShowToast(XWText::Get(TEXT("Demo.LoadFailedInGame")), true); }
			});
		};
		Host.GetLook = [WeakThis]()
		{
			const UWorld* World = WeakThis.IsValid() ? WeakThis->GetWorld() : nullptr;
			const UXWLookSubsystem* Looks = World ? World->GetSubsystem<UXWLookSubsystem>() : nullptr;
			return Looks ? (int32)Looks->GetCurrentLook() : -1;
		};
		Host.SelectLook = [WeakThis](int32 Look)   // 记进这一局的配置：之后存档带上切换后的观感
		{
			AXWDemoGameMode* Mode = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr;
			if (Mode && Look >= 0 && Look < (int32)EXWLook::Num) { Mode->SetRunningLook((EXWLook)Look); }
		};
		Host.GetTutorial = [WeakThis]() { const AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr; return M ? M->IsTutorialOn() : true; };
		Host.SetTutorial = [WeakThis](bool bOn) { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->SetTutorialOn(bOn); } };
		Host.ToFront = [WeakThis]()
		{
			if (!WeakThis.IsValid()) { return; }
			WeakThis->GetWorldTimerManager().SetTimerForNextTick([WeakThis]() { if (AXWDemoGameMode* M = WeakThis.IsValid() ? WeakThis->GetDemoMode() : nullptr) { M->ReturnToFrontEnd(); } });
		};
		Host.Quit = [WeakThis]() { if (WeakThis.IsValid()) { UKismetSystemLibrary::QuitGame(WeakThis.Get(), WeakThis.Get(), EQuitPreference::Quit, false); } };
		WebShell = MakeShared<FXWWebShell>(MoveTemp(Host));
	}
	WebUI->SetLocalTopic(TEXT("shell"), [WeakThis]() -> TSharedPtr<FJsonObject> { return WeakThis.IsValid() && WeakThis->WebShell.IsValid() ? WeakThis->WebShell->BuildTopic() : nullptr; }, true);   // 暂停菜单（O1、O2）
	WebUI->SetLocalTopic(TEXT("prefs"), []() -> TSharedPtr<FJsonObject> { return FXWWebShell::BuildPrefs(); }, true);   // 减少动态、心声气泡
	WebUI->SetLocalTopic(TEXT("promote"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 晋升弹窗（O4）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		if (WeakThis->bPromoteOpen) { WeakThis->RefreshPromote(); }
		return XWWebPromoteTopic::BuildPromote(WeakThis->PromoteData, WeakThis->bPromoteOpen);
	});
	WebUI->SetLocalTopic(TEXT("craft"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 打造弹窗（O4）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		if (WeakThis->bCraftOpen) { WeakThis->RefreshCraft(); }
		return XWWebPromoteTopic::BuildCraft(WeakThis->CraftData, WeakThis->bCraftOpen);
	});
	WebUI->SetLocalTopic(TEXT("capital"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 选首都（O3）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		AXWDemoPlayerController& Self = *WeakThis;
		const int32 Total = Self.CapitalSites.Num();
		const FString Next = FText::FormatNamed(XWText::Get(TEXT("Demo.CapitalNext")), TEXT("Index"), Total > 0 ? Self.CapitalSiteCursor % Total + 1 : 0, TEXT("Total"), Total).ToString();
		const AXWDemoGameMode* Mode = Self.GetDemoMode();
		const FString Name = Self.bCapitalConfirmOpen && Mode && Mode->GetSimWorld() ? XWYogStart::SuggestCityName(*Mode->GetSimWorld()) : FString();
		return XWWebOpeningTopic::BuildCapital(Self.bCapitalPicking, Next, Self.bCapitalConfirmOpen, Self.ConfirmInfo, Name, Self.WebCapitalAt);
	}, true);   // 犹格文明建起来之前就要推
	WebUI->SetLocalTopic(TEXT("child"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 亚当之子选人卡（O3）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		return XWWebOpeningTopic::BuildChild(WeakThis->bChildPickOpen, WeakThis->bLaterChildPick, WeakThis->WebChildCandidates, WeakThis->WebChildPick);
	}, true);
}

bool AXWDemoPlayerController::HandleShellWebAction(const FString& Name, const FString& Arg)
{
	FString A, B;
	if (Name == TEXT("promote.act") || Name == TEXT("craft.act"))   // 「代码 序号」，和 Slate 弹窗同一套代码
	{
		if (!Arg.Split(TEXT(" "), &A, &B)) { A = Arg; B = TEXT("0"); }
		if (Name == TEXT("promote.act")) { if (bPromoteOpen) { OnPromoteAction(FCString::Atoi(*A), FCString::Atoi(*B)); } }
		else { OnCraftAction(FCString::Atoi(*A), FCString::Atoi(*B)); }
	}
	else if (Name == TEXT("promote.close")) { ClosePromote(); }
	else if (Name == TEXT("craft.close")) { CloseCraft(); }
	else if (Name == TEXT("capital.next")) { FocusNextCapitalSite(); }
	else if (Name == TEXT("capital.cancel")) { CloseCapitalConfirm(); }
	else if (Name == TEXT("capital.confirm"))   // 同 Slate 确认卡的「建城」
	{
		const FString CityName = Arg.TrimStartAndEnd().Left(SXWCapitalConfirm::MaxNameLength);
		if (!bCapitalConfirmOpen || CityName.IsEmpty()) { return true; }
		AXWDemoGameMode* Mode = GetDemoMode();
		const int32 At = ConfirmInfo.Tile;
		CloseCapitalConfirm();
		const EYogStartResult Result = Mode ? Mode->FoundYogCapital(At, CityName) : EYogStartResult::NoCivilization;
		if (Result != EYogStartResult::Ok) { ShowToast(FText::FromString(GetYogStartResultName(Result)), true); }
	}
	else if (Name == TEXT("child.confirm"))   // 「序号|名字」
	{
		if (!bChildPickOpen || !Arg.Split(TEXT("|"), &A, &B)) { return true; }
		const FString ChildName = B.TrimStartAndEnd().Left(SXWAdamChildPicker::MaxNameLength);
		if (!ChildName.IsEmpty()) { OnChildConfirmed(FCString::Atoi(*A), ChildName); }
	}
	else if (Name == TEXT("child.cancel")) { if (bLaterChildPick) { CloseChildPicker(); } }   // 开局那一次不能不选（C-4）
	else if (Name.StartsWith(TEXT("shell.")))   // 暂停菜单：存读档、设置、光照与天空
	{
		if (!WebShell.IsValid() || !WebShell->HandleAction(Name, Arg)) { return false; }
	}
	else { return false; }
	if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
	return true;
}

bool AXWDemoPlayerController::OpenWebPause(const FString& View)
{
	if (!WebUI.IsValid() || !WebShell.IsValid()) { return false; }
	if (!bWebPause) { bWebPause = true; SetCameraLocked(true); }
	bPauseMenuOpen = true;   // 开着时回合输入、快捷键都停（PlayerTick），同 Slate 暂停菜单
	if (!WebShell->IsOpen() || View != TEXT("main")) { WebShell->Open(View); }   // 切语言重建界面后再开：留在原来那一页
	if (WebUI->GetLayer().IsValid()) { WebUI->GetLayer()->FocusView(); }   // Esc 逐层退由网页处理
	WebUI->RefreshSoon();
	return true;
}

bool AXWDemoPlayerController::CloseWebPause()
{
	if (!bWebPause) { return false; }
	bWebPause = false;
	bPauseMenuOpen = false;
	if (WebShell.IsValid()) { WebShell->Close(); }
	SetCameraLocked(false);
	SetGameInputMode();
	if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
	return true;
}

void AXWDemoPlayerController::StartSetupWeb()
{
	const IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("xw.WebLayer"));
	UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
	if ((CVar && CVar->GetInt() == 0) || WebUI.IsValid() || !Session) { return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	FXWWebWizardHost Host;   // 同 Slate 向导的几个回调（EnterSetup）
	// ⚠️ 开始、返回会拆掉网页层：放到下一帧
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
	Host.PageChanged = [WeakThis](int32 Page) { if (WeakThis.IsValid()) { WeakThis->SetCameraLocked(Page != FXWWebWizard::PageLook); } };   // 镜头只在美术页能动
	WebWizard = MakeShared<FXWWebWizard>(&Session->GetNewGameConfigMutable(), MoveTemp(Host));
	FXWWebUIHooks Hooks;   // 开局设置时还没有世界：只推不等文明的话题、不下指令
	Hooks.GetWorld = []() -> const FXWWorld* { return nullptr; };
	Hooks.Action = [WeakThis](const FString& Name, const FString& Arg)
	{
		if (!WeakThis.IsValid() || !WeakThis->WebWizard.IsValid()) { return; }
		UE_LOG(LogTemp, Display, TEXT("[XW.Web] setup action %s %s"), *Name, *Arg);
		if (Name == TEXT("wizard.ready"))   // 网页起来了：撤掉 Slate 向导，键盘给网页
		{
			WeakThis->RemoveWidget(WeakThis->WizardRoot);
			if (WeakThis->WebUI.IsValid() && WeakThis->WebUI->GetLayer().IsValid()) { WeakThis->WebUI->GetLayer()->FocusView(); }
			return;
		}
		if (Name != TEXT("page")) { WeakThis->WebWizard->HandleAction(Name, Arg); }
	};
	WebUI = MakeShared<FXWWebUI>(MoveTemp(Hooks));
	WebUI->SetLocalTopic(TEXT("wizard"), [WeakThis]() -> TSharedPtr<FJsonObject> { return WeakThis.IsValid() && WeakThis->WebWizard.IsValid() ? WeakThis->WebWizard->BuildTopic() : nullptr; }, true);
	WebUI->SetLocalTopic(TEXT("prefs"), []() -> TSharedPtr<FJsonObject> { return FXWWebShell::BuildPrefs(); }, true);
	WebUI->Start(60, TEXT("setup.html?ingame"));   // 同局内网页层那一层（ZOrderWebLayer）
}
