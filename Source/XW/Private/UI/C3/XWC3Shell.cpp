// Copyright Epic Games, Inc. All Rights Reserved.

// 外壳的表现层逻辑（说明见头文件）。设置的「应用」、倒数、可选档

#include "UI/C3/XWC3Shell.h"

#include "Core/XWText.h"
#include "Game/XWGameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/SWindow.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LLM/XWLLMClient.h"
#include "Look/XWLookSubsystem.h"
#include "UI/C3/XWC3Court.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"

namespace XWC3ShellImpl
{
	constexpr int32 QualityLevels = 5;   // 引擎的整体画质档：0 低 ~ 4 电影
	const EWindowMode::Type Modes[] = { EWindowMode::Windowed, EWindowMode::WindowedFullscreen, EWindowMode::Fullscreen };
	constexpr double VideoConfirmSeconds = 15.0;

	FXWC3ShellHost& HostRef() { static FXWC3ShellHost H; return H; }
	bool& Confirming() { static bool bValue = false; return bValue; }
	double& Deadline() { static double D = 0.0; return D; }
	FText& KeyMessage() { static FText T; return T; }

	FText ResolutionLabel(const FIntPoint& R)
	{
		if (R.X <= 0 || R.Y <= 0) { return XWText::Get(TEXT("Settings.ResDesktop")); }
		return FText::FormatNamed(XWText::Get(TEXT("Settings.ResFmt")),
			TEXT("Width"), FText::AsNumber(R.X, &FNumberFormattingOptions::DefaultNoGrouping()),
			TEXT("Height"), FText::AsNumber(R.Y, &FNumberFormattingOptions::DefaultNoGrouping()));
	}

	FText LanguageLabel(const FString& Culture) { return XWText::Get(Culture == TEXT("ja") ? TEXT("Settings.LanguageJa") : TEXT("Settings.LanguageZh")); }
}

namespace XWC3Shell
{
	using namespace XWC3ShellImpl;

	void SetHost(const FXWC3ShellHost& Host) { HostRef() = Host; }
	const FXWC3ShellHost& GetHost() { return HostRef(); }

	FXWC3Settings Current()
	{
		FXWC3Settings O;
		const UXWGameUserSettings* S = UXWGameUserSettings::Get();
		if (!S) { return O; }
		O.Resolution = S->GetScreenResolution();
		O.WindowMode = static_cast<int32>(S->GetFullscreenMode());
		if (GEngine && GEngine->GameViewport) { if (const TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow()) { O.WindowMode = static_cast<int32>(Win->GetWindowMode()); } }   // 选中的是窗口现在的样子（带 -windowed 启动时存的设置是全屏，实际在窗口里）
		O.Quality = S->GetOverallScalabilityLevel();
		if (O.Quality < 0) { O.Quality = S->GetViewDistanceQuality(); }   // 各组不齐（渲染比例那组对不上档）时引擎给 -1：按视距那组选中一档，不让五档都不亮
		O.bVSync = S->IsVSyncEnabled();
		O.UIScale = S->GetUIScale();
		O.Autosave = S->GetAutosaveIntervalTurns();
		O.Language = S->GetLanguage();
		O.bQuickAnimations = S->IsQuickAnimations();
		O.VoiceBubbles = S->GetVoiceBubbleMode();
		O.bTutorial = S->IsTutorialOn();
		O.bLLM = S->IsLLMEnabled();
		O.LLMEndpoint = S->GetLLMOptions().Endpoint;
		O.LLMLanguage = S->GetLLMAnswerLanguage();
		return O;
	}

	FXWC3Settings Defaults()
	{
		// 语言、光照与天空不跟着恢复
		FXWC3Settings O = Current();
		O.Resolution = UGameUserSettings::GetDefaultResolution();
		O.WindowMode = static_cast<int32>(UGameUserSettings::GetDefaultWindowMode());
		O.Quality = 3;
		O.bVSync = false;
		O.UIScale = 1.0f;
		O.Autosave = 5;
		O.bQuickAnimations = false;
		O.VoiceBubbles = 0;
		O.bTutorial = true;
		O.bLLM = false;
		O.LLMEndpoint.Reset();
		O.LLMLanguage.Reset();
		return O;
	}

	void SyncGuideVariable()
	{
		const UXWGameUserSettings* S = UXWGameUserSettings::Get();
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("xw.ui.guide"))) { V->Set(S && S->IsTutorialOn() ? 1 : 0, ECVF_SetByGameSetting); }
	}

	bool Apply(const FXWC3Settings& P)
	{
		UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
		if (!Settings || Confirming()) { return false; }
		const FIntPoint OldRes = Settings->GetScreenResolution();
		const EWindowMode::Type OldMode = Settings->GetFullscreenMode();
		const EWindowMode::Type Mode = EWindowMode::ConvertIntToWindowMode(P.WindowMode);
		const bool bVideoChanged = P.Resolution != OldRes || Mode != OldMode;
		Settings->SetScreenResolution(P.Resolution);
		Settings->SetFullscreenMode(Mode);
		if (P.Quality >= 0 && P.Quality != Settings->GetOverallScalabilityLevel()) { Settings->SetOverallScalabilityLevel(P.Quality); }
		Settings->SetVSyncEnabled(P.bVSync);
		Settings->SetUIScale(P.UIScale);
		Settings->SetAutosaveIntervalTurns(P.Autosave);
		Settings->SetLanguage(P.Language);   // 下面的 Apply*Settings 里生效
		Settings->SetQuickAnimations(P.bQuickAnimations);
		Settings->SetVoiceBubbleMode(P.VoiceBubbles);
		Settings->SetTutorialOn(P.bTutorial);
		Settings->SetLLMAnswerLanguage(P.LLMLanguage);
		Settings->SetLLMEnabled(P.bLLM);
		FXWLLMUserOptions LLM = Settings->GetLLMOptions();
		LLM.Endpoint = P.LLMEndpoint;
		Settings->SetLLMOptions(LLM);
		Settings->ApplyLLM();   // 当场生效：排着的照旧发到新地址
		SyncGuideVariable();
		if (HostRef().SetTutorial) { HostRef().SetTutorial(P.bTutorial); }   // 这一局也跟着

		if (GIsEditor)
		{
			// ⚠️ 编辑器内不动分辨率与窗口模式：视口不归游戏管
			Settings->ApplyNonResolutionSettings();
			Settings->SaveSettings();
			return false;
		}
		Settings->ApplySettings(false);
		if (bVideoChanged)
		{
			Confirming() = true;   // 15 秒不点「保留」自动还原：防止切到显示器不支持的模式后黑屏回不来
			Deadline() = FPlatformTime::Seconds() + VideoConfirmSeconds;
			return true;
		}
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
		return false;
	}

	void KeepVideo()
	{
		if (!Confirming()) { return; }
		if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get()) { Settings->ConfirmVideoMode(); Settings->SaveSettings(); }
		Confirming() = false;
	}

	void RevertVideo()
	{
		if (!Confirming()) { return; }
		if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
		{
			Settings->RevertVideoMode();
			Settings->ApplyResolutionSettings(false);
			Settings->SaveSettings();
		}
		Confirming() = false;
	}

	bool IsConfirmingVideo() { return Confirming(); }
	int32 VideoSecondsLeft() { return Confirming() ? FMath::Max(0, FMath::CeilToInt(Deadline() - FPlatformTime::Seconds())) : 0; }
	void Tick() { if (Confirming() && FPlatformTime::Seconds() >= Deadline()) { RevertVideo(); } }

	void Resolutions(int32 WindowMode, const FIntPoint& Cur, TArray<FXWC3Option>& Out)
	{
		TArray<FIntPoint> List;
		if (EWindowMode::ConvertIntToWindowMode(WindowMode) == EWindowMode::Fullscreen) { UKismetSystemLibrary::GetSupportedFullscreenResolutions(List); }
		else { UKismetSystemLibrary::GetConvenientWindowedResolutions(List); }
		if (Cur.X > 0 && !List.Contains(Cur)) { List.Add(Cur); }
		List.RemoveAll([](const FIntPoint& P) { return P.X < 1280 || P.Y < 720; });   // 不给比 1280 x 720 小的
		List.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y < B.X * B.Y || (A.X * A.Y == B.X * B.Y && A.X < B.X); });
		Out.Reset();
		for (const FIntPoint& P : List) { Out.Add({ FString::Printf(TEXT("%dx%d"), P.X, P.Y), ResolutionLabel(P) }); }
	}

	void WindowModes(TArray<FXWC3Option>& Out)
	{
		Out.Reset();
		for (EWindowMode::Type M : Modes)
		{
			Out.Add({ FString::FromInt(static_cast<int32>(M)), XWText::Get(M == EWindowMode::Fullscreen ? TEXT("Settings.ModeFullscreen") : M == EWindowMode::WindowedFullscreen ? TEXT("UI.Settings.ModeBorderless") : TEXT("Settings.ModeWindowed")) });
		}
	}

	void Qualities(TArray<FXWC3Option>& Out)
	{
		static const TCHAR* const Keys[] = { TEXT("Settings.QLow"), TEXT("Settings.QMedium"), TEXT("Settings.QHigh"), TEXT("Settings.QEpic"), TEXT("Settings.QCinematic") };
		Out.Reset();
		for (int32 Q = 0; Q < QualityLevels; ++Q) { Out.Add({ FString::FromInt(Q), XWText::Get(Keys[Q]) }); }
	}

	void UIScales(TArray<FXWC3Option>& Out)
	{
		Out.Reset();
		for (float V : UXWGameUserSettings::GetUIScaleSteps())
		{
			Out.Add({ FString::SanitizeFloat(V), FText::FormatNamed(XWText::Get(TEXT("Settings.PercentFmt")), TEXT("Percent"), FText::AsNumber(FMath::RoundToInt(V * 100.0f))) });
		}
	}

	void Autosaves(TArray<FXWC3Option>& Out)
	{
		Out.Reset();
		for (int32 V : UXWGameUserSettings::GetAutosaveIntervalSteps())
		{
			Out.Add({ FString::FromInt(V), V <= 0 ? XWText::Get(TEXT("Settings.AutosaveOff")) : FText::FormatNamed(XWText::Get(TEXT("UI.Settings.AutosaveYears")), TEXT("N"), FText::AsNumber(V)) });
		}
	}

	void Languages(TArray<FXWC3Option>& Out, bool bFollowUI)
	{
		Out.Reset();
		if (bFollowUI) { Out.Add({ FString(), XWText::Get(TEXT("UI.Settings.FollowUI")) }); }
		for (const TCHAR* L : UXWGameUserSettings::GetLanguageOptions()) { Out.Add({ L, LanguageLabel(L) }); }
	}

	void VoiceBubbleModes(TArray<FXWC3Option>& Out)
	{
		Out.Reset();
		Out.Add({ TEXT("0"), XWText::Get(TEXT("UI.Settings.BubblesOnV")) });
		Out.Add({ TEXT("1"), XWText::Get(TEXT("UI.Settings.BubblesAlways")) });
	}

	void KeyRows(TArray<TPair<FText, FText>>& Out)
	{
		// 快捷键一览（只列，不能改；只列控制器真绑了的键）
		const TPair<FText, const TCHAR*> Rows[] =
		{
			{ XWText::Get(TEXT("Settings.KeyNameMove")), TEXT("Settings.KeyCamera") }, { FText::FromString(TEXT("Enter")), TEXT("Settings.KeyNext") },
			{ FText::FromString(TEXT("T")), TEXT("Settings.KeyT") }, { FText::FromString(TEXT("P")), TEXT("Settings.KeyP") },
			{ FText::FromString(TEXT("R")), TEXT("Settings.KeyR") }, { FText::FromString(TEXT("K")), TEXT("Settings.KeyK") }, { FText::FromString(TEXT("C")), TEXT("Settings.KeyC") },
			{ FText::FromString(TEXT("L")), TEXT("Settings.KeyL") }, { FText::FromString(TEXT("F5 / F9")), TEXT("Settings.KeyF5") }, { FText::FromString(TEXT("Esc")), TEXT("Settings.KeyEsc") },
		};
		Out.Reset();
		for (const TPair<FText, const TCHAR*>& R : Rows) { Out.Add({ R.Key, XWText::Get(R.Value) }); }
	}

	FText LLMStatus()
	{
		const FText State = XWText::Get(!XWLLM::IsEnabled() ? TEXT("UI.Settings.LLMOff") : XWLLM::IsAvailable() ? TEXT("UI.Settings.LLMReady") : TEXT("UI.Settings.LLMDown"));
		return FText::FormatNamed(XWText::Get(TEXT("UI.Settings.LLMStatusLine")), TEXT("State"), State, TEXT("InFlight"), FText::AsNumber(XWLLM::NumInFlight()), TEXT("Queued"), FText::AsNumber(XWLLM::NumQueued()));
	}

	FText LLMKeyStatus()
	{
		FString Where;
		const bool bKey = !XWLLM::FindApiKey(Where).IsEmpty();
		const FText Status = !bKey ? XWText::Get(TEXT("Settings.KeyNone"))
			: XWLLM::IsEnvKeySource(Where) ? FText::FormatNamed(XWText::Get(TEXT("Settings.KeyEnv")), TEXT("Source"), FText::FromString(Where))
			: FText::FormatNamed(XWText::Get(TEXT("Settings.KeyFile")), TEXT("Source"), FText::FromString(Where));
		return KeyMessage().IsEmpty() ? Status : FText::FormatNamed(XWText::Get(TEXT("Settings.KeyStatusMsg")), TEXT("Status"), Status, TEXT("Message"), KeyMessage());
	}

	FText LLMEndpointLine()
	{
		const FString Endpoint = XWLLM::GetUserOptions().Endpoint;
		return FText::FormatNamed(XWText::Get(TEXT("UI.Settings.LLMEndpointUsed")), TEXT("Endpoint"), FText::FromString(Endpoint.IsEmpty() ? XWLLM::GetConfig().Endpoint : Endpoint), TEXT("Model"), FText::FromString(XWLLM::GetConfig().Model));
	}

	FText SaveKey(const FString& Key)
	{
		const FString Why = XWLLM::SaveApiKey(Key);   // ⚠️ 不进日志、不回显
		KeyMessage() = Why.IsEmpty() ? XWText::Get(TEXT("Settings.KeySaved")) : FText::FromString(Why);
		return KeyMessage();
	}

	FText WhenText(const FXWSaveSummary& S)
	{
		if (S.Year <= 0) { return FText::FormatNamed(XWText::Get(TEXT("UI.Saves.WhenTurn")), TEXT("N"), FText::AsNumber(S.Turn)); }
		const FText Year = S.bInCourt
			? FText::FormatNamed(XWText::Get(TEXT("UI.Saves.WhenBetween")), TEXT("A"), FText::AsNumber(S.Year - 1), TEXT("B"), FText::AsNumber(S.Year))
			: FText::FormatNamed(XWText::Get(TEXT("UI.Saves.WhenYear")), TEXT("N"), FText::AsNumber(S.Year));
		if (S.Era.IsEmpty()) { return Year; }
		const FString Key = TEXT("Enum.EEra.") + S.Era;
		return FText::FormatNamed(XWText::Get(TEXT("UI.Saves.WhenEra")), TEXT("Year"), Year, TEXT("Era"), XWText::Has(*Key) ? XWText::Get(*Key) : FText::FromString(S.Era));
	}

	FText DefaultSaveName()
	{
		// 年份与顶栏同一套算法（日历的年，不是回合号：回合号会让新建默认名写「第 0 年」而顶栏写「第 1 年」）
		const FXWWorld* W = XWC3Court::World();
		const int32 Turn = HostRef().GetTurn ? HostRef().GetTurn() : W ? W->GetCurrentTurn() : 0;
		const int32 Year = W ? XWCourtDay::GetCalendarOfTurn(*W, Turn).Year : Turn + 1;
		return FText::FormatNamed(XWText::Get(TEXT("UI.Saves.DefaultName")), TEXT("N"), FText::AsNumber(Year));
	}
}
