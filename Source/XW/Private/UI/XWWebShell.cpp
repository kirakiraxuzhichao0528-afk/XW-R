// Copyright Epic Games, Inc. All Rights Reserved.

// 外壳的网页话题（第一版落地 L9a-15 O1、O2），说明见头文件。设置的「应用」原照 Slate 设置面板（L9a-16 删了）的做法

#include "UI/XWWebShell.h"

#include "Core/XWText.h"
#include "Game/XWGameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LLM/XWLLMClient.h"
#include "Look/XWLookSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace XWWebShellImpl
{
	constexpr int32 ShellQualityLevels = 5;   // 引擎的整体画质档：0 低 ~ 4 电影
	const EWindowMode::Type ShellWindowModes[] = { EWindowMode::Windowed, EWindowMode::WindowedFullscreen, EWindowMode::Fullscreen };

	FString ShellTime(const FDateTime& T) { return T.ToString(TEXT("%Y-%m-%d %H:%M")); }

	FString ResolutionKey(const FIntPoint& R) { return FString::Printf(TEXT("%dx%d"), R.X, R.Y); }

	FString ResolutionLabel(const FIntPoint& R)
	{
		if (R.X <= 0 || R.Y <= 0) { return XWText::Str(TEXT("Settings.ResDesktop")); }
		return FText::FormatNamed(XWText::Get(TEXT("Settings.ResFmt")),
			TEXT("Width"), FText::AsNumber(R.X, &FNumberFormattingOptions::DefaultNoGrouping()),
			TEXT("Height"), FText::AsNumber(R.Y, &FNumberFormattingOptions::DefaultNoGrouping())).ToString();
	}

	TSharedRef<FJsonObject> Option(const FString& Value, const FString& Label)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("v"), Value);
		O->SetStringField(TEXT("label"), Label);
		return O;
	}

	void AddOption(TArray<TSharedPtr<FJsonValue>>& List, const FString& Value, const FString& Label) { List.Add(MakeShared<FJsonValueObject>(Option(Value, Label))); }

	/** 这个窗口模式下能挑的分辨率（同 Slate 设置面板：全屏列显示器支持的，窗口列合适的；现值不在里面也加上） */
	void Resolutions(EWindowMode::Type Mode, const FIntPoint& Current, TArray<FIntPoint>& Out)
	{
		Out.Reset();
		if (Mode == EWindowMode::Fullscreen) { UKismetSystemLibrary::GetSupportedFullscreenResolutions(Out); }
		else { UKismetSystemLibrary::GetConvenientWindowedResolutions(Out); }
		if (Current.X > 0 && !Out.Contains(Current)) { Out.Add(Current); }
		Out.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y < B.X * B.Y || (A.X * A.Y == B.X * B.Y && A.X < B.X); });
	}

	FString QualityLabel(int32 Q)
	{
		static const TCHAR* const Keys[] = { TEXT("Settings.QLow"), TEXT("Settings.QMedium"), TEXT("Settings.QHigh"), TEXT("Settings.QEpic"), TEXT("Settings.QCinematic") };
		return XWText::Str(Q >= 0 && Q < ShellQualityLevels ? Keys[Q] : TEXT("Settings.QCustom"));
	}

	FString WindowModeLabel(EWindowMode::Type M)
	{
		return XWText::Str(M == EWindowMode::Fullscreen ? TEXT("Settings.ModeFullscreen") : M == EWindowMode::WindowedFullscreen ? TEXT("Settings.ModeBorderless") : TEXT("Settings.ModeWindowed"));
	}

	FString LanguageLabel(const FString& Culture) { return XWText::Str(Culture == TEXT("ja") ? TEXT("Settings.LanguageJa") : TEXT("Settings.LanguageZh")); }
}

TSharedPtr<FJsonObject> FXWWebShell::BuildPrefs()
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	const UXWGameUserSettings* S = UXWGameUserSettings::Get();
	O->SetBoolField(TEXT("reduceMotion"), S && S->IsReduceMotion());
	O->SetNumberField(TEXT("voiceBubbles"), S ? S->GetVoiceBubbleMode() : 0);
	return O;
}

TSharedPtr<FJsonObject> FXWWebShell::BuildTopic() const
{
	using namespace XWWebShellImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bOpen);
	if (!bOpen) { return O; }
	O->SetBoolField(TEXT("inGame"), Host.bInGame);
	O->SetStringField(TEXT("view"), View);
	O->SetNumberField(TEXT("serial"), Serial);
	O->SetStringField(TEXT("notice"), Notice);
	O->SetStringField(TEXT("loading"), Loading);
	TArray<TSharedPtr<FJsonValue>> Errors;
	for (const FString& E : DataErrors) { Errors.Add(MakeShared<FJsonValueString>(E)); }
	O->SetArrayField(TEXT("errors"), Errors);
	// 有哪些按钮（宿主给了才出）
	TArray<TSharedPtr<FJsonValue>> Menu;
	auto Item = [&Menu](const TCHAR* Key, bool bEnabled, const FString& Hint = FString())
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("k"), Key);
		E->SetBoolField(TEXT("on"), bEnabled);
		E->SetStringField(TEXT("hint"), Hint);
		Menu.Add(MakeShared<FJsonValueObject>(E));
	};
	if (Host.bInGame)
	{
		Item(TEXT("resume"), true);
		Item(TEXT("save"), (bool)Host.Save);
		Item(TEXT("load"), (bool)Host.Load);
		Item(TEXT("looks"), (bool)Host.SelectLook);
		Item(TEXT("settings"), true);
		Item(TEXT("front"), (bool)Host.ToFront);
		Item(TEXT("quit"), (bool)Host.Quit);
	}
	else
	{
		// 继续 = 读最新的一个能读的存档（同 Slate 主菜单）
		FXWSaveSummary Latest;
		const bool bLatest = XWSaveFile::FindLatestLoadable(Latest);
		Item(TEXT("continue"), bLatest, bLatest ? FText::FormatNamed(XWText::Get(TEXT("MainMenu.ContinueHint")), TEXT("Name"), XWSaveFile::GetDisplayName(Latest),
			TEXT("Turn"), FText::AsNumber(Latest.Turn), TEXT("Time"), FText::FromString(ShellTime(Latest.SavedAt))).ToString() : XWText::Str(TEXT("MainMenu.NoSaves")));
		O->SetStringField(TEXT("continuePath"), bLatest ? Latest.Path : FString());
		Item(TEXT("new"), (bool)Host.NewGame);
		Item(TEXT("load"), (bool)Host.Load);
		Item(TEXT("save"), false);   // 前台没有局：照样张列出、灰着
		Item(TEXT("workshop"), (bool)Host.Workshop, XWText::Str(TEXT("MainMenu.WorkshopHint")));
		Item(TEXT("settings"), true);
		Item(TEXT("quit"), (bool)Host.Quit);
	}
	O->SetArrayField(TEXT("menu"), Menu);

	if (View == TEXT("load") || View == TEXT("save"))
	{
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FXWSaveSummary& S : Saves)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("path"), S.Path);
			E->SetStringField(TEXT("name"), XWSaveFile::GetDisplayName(S).ToString());
			E->SetNumberField(TEXT("turn"), S.Turn);
			E->SetStringField(TEXT("info"), S.IsLoadable()
				? FText::FormatNamed(XWText::Get(TEXT("LoadPage.TurnInfo")), TEXT("Turn"), FText::AsNumber(S.Turn), TEXT("Civs"), FText::AsNumber(S.CivilizationCount)).ToString()
				: FText::FormatNamed(XWText::Get(TEXT("LoadPage.TurnInfoIncompatible")), TEXT("Turn"), FText::AsNumber(S.Turn), TEXT("Compat"), XWSaveFile::GetCompatText(S.Compat)).ToString());
			E->SetStringField(TEXT("map"), FText::FormatNamed(XWText::Get(TEXT("LoadPage.MapInfo")),
				TEXT("Width"), FText::AsNumber(S.Config.MapGen.HexWidth), TEXT("Height"), FText::AsNumber(S.Config.MapGen.HexHeight),
				TEXT("Seed"), FText::AsNumber(S.Config.MapGen.Seed, &FNumberFormattingOptions::DefaultNoGrouping())).ToString());
			E->SetStringField(TEXT("time"), ShellTime(S.SavedAt));
			E->SetStringField(TEXT("version"), S.GameVersion);
			E->SetBoolField(TEXT("ok"), S.IsLoadable());
			List.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("saves"), List);
		O->SetStringField(TEXT("defaultName"), FText::FormatNamed(XWText::Get(TEXT("SavePage.DefaultName")), TEXT("Turn"), FText::AsNumber(Host.GetTurn ? Host.GetTurn() : 0)).ToString());
		O->SetStringField(TEXT("saveError"), SaveError);
	}
	if (View == TEXT("settings")) { O->SetObjectField(TEXT("settings"), SettingsJson()); }
	if (View == TEXT("looks"))
	{
		TArray<TSharedPtr<FJsonValue>> Looks;
		const int32 Cur = Host.GetLook ? Host.GetLook() : -1;
		for (const FXWLookInfo& L : XWLooks::GetAll())
		{
			const TSharedRef<FJsonObject> E = Option(FString::FromInt((int32)L.Look), L.DisplayName.ToString());
			E->SetBoolField(TEXT("cur"), (int32)L.Look == Cur);
			Looks.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("looks"), Looks);
	}
	return O;
}

TSharedRef<FJsonObject> FXWWebShell::SettingsJson() const
{
	using namespace XWWebShellImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	const UXWGameUserSettings* S = UXWGameUserSettings::Get();
	if (!S) { return O; }
	// 现值（网页拿它当「改着的」起点；点「应用」整份发回来）
	const TSharedRef<FJsonObject> Cur = MakeShared<FJsonObject>();
	const FIntPoint Res = S->GetScreenResolution();
	const EWindowMode::Type Mode = S->GetFullscreenMode();
	Cur->SetStringField(TEXT("resolution"), ResolutionKey(Res));
	Cur->SetNumberField(TEXT("windowMode"), (int32)Mode);
	Cur->SetNumberField(TEXT("quality"), S->GetOverallScalabilityLevel());
	Cur->SetBoolField(TEXT("vsync"), S->IsVSyncEnabled());
	Cur->SetStringField(TEXT("uiScale"), FString::SanitizeFloat(S->GetUIScale()));
	Cur->SetNumberField(TEXT("autosave"), S->GetAutosaveIntervalTurns());
	Cur->SetStringField(TEXT("language"), S->GetLanguage());
	Cur->SetBoolField(TEXT("reduceMotion"), S->IsReduceMotion());
	Cur->SetBoolField(TEXT("quickAnimations"), S->IsQuickAnimations());
	Cur->SetNumberField(TEXT("voiceBubbles"), S->GetVoiceBubbleMode());
	Cur->SetBoolField(TEXT("llm"), S->IsLLMEnabled());
	Cur->SetStringField(TEXT("llmEndpoint"), S->GetLLMOptions().Endpoint);
	Cur->SetStringField(TEXT("llmLanguage"), S->GetLLMAnswerLanguage());
	if (Host.GetTutorial) { Cur->SetBoolField(TEXT("tutorial"), Host.GetTutorial()); }
	O->SetObjectField(TEXT("cur"), Cur);
	// 恢复默认填的（同 Slate 设置面板：语言不跟着恢复，用户定）
	const TSharedRef<FJsonObject> Def = MakeShared<FJsonObject>();
	Def->SetStringField(TEXT("resolution"), ResolutionKey(UGameUserSettings::GetDefaultResolution()));
	Def->SetNumberField(TEXT("windowMode"), (int32)UGameUserSettings::GetDefaultWindowMode());
	Def->SetNumberField(TEXT("quality"), 3);
	Def->SetBoolField(TEXT("vsync"), false);
	Def->SetStringField(TEXT("uiScale"), FString::SanitizeFloat(1.0f));
	Def->SetNumberField(TEXT("autosave"), 5);
	Def->SetBoolField(TEXT("reduceMotion"), false);
	Def->SetBoolField(TEXT("quickAnimations"), false);
	Def->SetNumberField(TEXT("voiceBubbles"), 0);
	Def->SetBoolField(TEXT("llm"), false);
	Def->SetStringField(TEXT("llmEndpoint"), FString());
	Def->SetStringField(TEXT("llmLanguage"), FString());
	O->SetObjectField(TEXT("defaults"), Def);
	// 可选档
	const TSharedRef<FJsonObject> Opt = MakeShared<FJsonObject>();
	for (EWindowMode::Type M : ShellWindowModes)
	{
		TArray<FIntPoint> List;
		Resolutions(M, M == Mode ? Res : FIntPoint::ZeroValue, List);
		TArray<TSharedPtr<FJsonValue>> R;
		for (const FIntPoint& P : List) { AddOption(R, ResolutionKey(P), ResolutionLabel(P)); }
		Opt->SetArrayField(FString::Printf(TEXT("resolutions%d"), (int32)M), R);
	}
	TArray<TSharedPtr<FJsonValue>> Modes, Qualities, Scales, Autosaves, Languages, LLMLanguages, Bubbles;
	for (EWindowMode::Type M : ShellWindowModes) { AddOption(Modes, FString::FromInt((int32)M), WindowModeLabel(M)); }
	for (int32 Q = 0; Q < ShellQualityLevels; ++Q) { AddOption(Qualities, FString::FromInt(Q), QualityLabel(Q)); }
	for (float V : UXWGameUserSettings::GetUIScaleSteps())
	{
		AddOption(Scales, FString::SanitizeFloat(V), FText::FormatNamed(XWText::Get(TEXT("Settings.PercentFmt")), TEXT("Percent"), FText::AsNumber(FMath::RoundToInt(V * 100.0f))).ToString());
	}
	for (int32 V : UXWGameUserSettings::GetAutosaveIntervalSteps())
	{
		AddOption(Autosaves, FString::FromInt(V), V <= 0 ? XWText::Str(TEXT("Settings.AutosaveOff")) : FText::FormatNamed(XWText::Get(TEXT("Settings.AutosaveFmt")), TEXT("Turns"), FText::AsNumber(V)).ToString());
	}
	AddOption(LLMLanguages, FString(), XWText::Str(TEXT("Web.Settings.FollowUI")));
	for (const TCHAR* L : UXWGameUserSettings::GetLanguageOptions()) { AddOption(Languages, L, LanguageLabel(L)); AddOption(LLMLanguages, L, LanguageLabel(L)); }
	AddOption(Bubbles, TEXT("0"), XWText::Str(TEXT("Web.Settings.BubblesOnV")));
	AddOption(Bubbles, TEXT("1"), XWText::Str(TEXT("Web.Settings.BubblesAlways")));
	Opt->SetArrayField(TEXT("windowModes"), Modes);
	Opt->SetArrayField(TEXT("qualities"), Qualities);
	Opt->SetArrayField(TEXT("uiScales"), Scales);
	Opt->SetArrayField(TEXT("autosaves"), Autosaves);
	Opt->SetArrayField(TEXT("languages"), Languages);
	Opt->SetArrayField(TEXT("llmLanguages"), LLMLanguages);
	Opt->SetArrayField(TEXT("voiceBubbles"), Bubbles);
	O->SetObjectField(TEXT("options"), Opt);
	O->SetBoolField(TEXT("editor"), GIsEditor);
	// 大模型的两边状态（同 XW.LLM.Status）：能不能用、密钥从哪来、实际用的地址、在路上与排着的
	const TSharedRef<FJsonObject> L = MakeShared<FJsonObject>();
	FString Where;
	const bool bKey = !XWLLM::FindApiKey(Where).IsEmpty();
	const FText KeyStatus = !bKey ? XWText::Get(TEXT("Settings.KeyNone"))
		: XWLLM::IsEnvKeySource(Where) ? FText::FormatNamed(XWText::Get(TEXT("Settings.KeyEnv")), TEXT("Source"), FText::FromString(Where))
		: FText::FormatNamed(XWText::Get(TEXT("Settings.KeyFile")), TEXT("Source"), FText::FromString(Where));
	L->SetStringField(TEXT("key"), KeyMessage.IsEmpty() ? KeyStatus.ToString() : FText::FormatNamed(XWText::Get(TEXT("Settings.KeyStatusMsg")), TEXT("Status"), KeyStatus, TEXT("Message"), FText::FromString(KeyMessage)).ToString());
	L->SetBoolField(TEXT("available"), XWLLM::IsAvailable());
	L->SetBoolField(TEXT("enabled"), XWLLM::IsEnabled());
	const FString Endpoint = XWLLM::GetUserOptions().Endpoint;
	L->SetStringField(TEXT("endpoint"), Endpoint.IsEmpty() ? XWLLM::GetConfig().Endpoint : Endpoint);
	L->SetStringField(TEXT("model"), XWLLM::GetConfig().Model);
	L->SetNumberField(TEXT("inFlight"), XWLLM::NumInFlight());
	L->SetNumberField(TEXT("queued"), XWLLM::NumQueued());
	O->SetObjectField(TEXT("llm"), L);
	// 显示模式确认倒数
	O->SetBoolField(TEXT("confirming"), bConfirmingVideo);
	O->SetNumberField(TEXT("secondsLeft"), bConfirmingVideo ? FMath::Max(0, FMath::CeilToInt(ConfirmDeadline - FPlatformTime::Seconds())) : 0);
	// 快捷键一览（同 Slate 设置面板的快捷键页；只列，不能改）
	TArray<TSharedPtr<FJsonValue>> Keys;
	const TPair<FString, const TCHAR*> Rows[] =
	{
		{ XWText::Str(TEXT("Settings.KeyNameMove")), TEXT("Settings.KeyCamera") }, { TEXT("Enter"), TEXT("Settings.KeyNext") },
		{ XWText::Str(TEXT("Settings.KeyNameSpace")), TEXT("Settings.KeySpace") }, { TEXT("T"), TEXT("Settings.KeyT") }, { TEXT("P"), TEXT("Settings.KeyP") },
		{ TEXT("R"), TEXT("Settings.KeyR") }, { TEXT("K"), TEXT("Settings.KeyK") }, { TEXT("C"), TEXT("Settings.KeyC") }, { TEXT("N"), TEXT("Settings.KeyN") },
		{ TEXT("L"), TEXT("Settings.KeyL") }, { TEXT("Y"), TEXT("Settings.KeyY") }, { TEXT("F5 / F9"), TEXT("Settings.KeyF5") }, { TEXT("Esc"), TEXT("Settings.KeyEsc") },
	};
	for (const TPair<FString, const TCHAR*>& R : Rows) { AddOption(Keys, R.Key, XWText::Str(R.Value)); }
	O->SetArrayField(TEXT("keys"), Keys);
	return O;
}

void FXWWebShell::Open(const FString& InView)
{
	bOpen = true;
	SetView(InView);
}

void FXWWebShell::SetView(const FString& InView)
{
	if (bConfirmingVideo) { RevertVideo(); }   // 倒数没点「保留」就离开设置：照 Esc 的做法还原
	View = InView;
	if (View == TEXT("main")) { DataErrors.Reset(); }   // 错误列表点了「返回」
	SaveError.Reset();
	KeyMessage.Reset();
	if (View == TEXT("load") || View == TEXT("save")) { RefreshSaves(); }
	++Serial;
}

void FXWWebShell::RefreshSaves()
{
	// 读档列全部，新的在上；存档只列手动存档（快速、自动有自己的入口与轮换，同 Slate 存档页）
	XWSaveFile::ListSaves(Saves, View == TEXT("save") ? FString(XWSaveFile::ManualPrefix) : FString());
}

bool FXWWebShell::HandleAction(const FString& Name, const FString& Arg)
{
	if (!Name.StartsWith(TEXT("shell."))) { return false; }
	const FString Op = Name.Mid(6);
	FString A, B;
	if (Op == TEXT("view")) { SetView(Arg.IsEmpty() ? FString(TEXT("main")) : Arg); }
	else if (Op == TEXT("continue"))
	{
		if (Host.bInGame) { if (Host.Resume) { Host.Resume(); } }
		else
		{
			FXWSaveSummary Latest;
			if (XWSaveFile::FindLatestLoadable(Latest) && Host.Load) { Host.Load(Latest.Path); }
		}
	}
	else if (Op == TEXT("resume")) { if (Host.Resume) { Host.Resume(); } }
	else if (Op == TEXT("new")) { if (Host.NewGame) { Host.NewGame(); } }
	else if (Op == TEXT("workshop")) { if (Host.Workshop) { Host.Workshop(); } }
	else if (Op == TEXT("front")) { if (Host.ToFront) { Host.ToFront(); } }
	else if (Op == TEXT("quit")) { if (Host.Quit) { Host.Quit(); } }
	else if (Op == TEXT("load")) { if (Host.Load && !Arg.IsEmpty()) { Host.Load(Arg); } }
	else if (Op == TEXT("delete"))
	{
		if (!Arg.IsEmpty()) { XWSaveFile::DeleteSave(Arg); }
		RefreshSaves();
		++Serial;
	}
	else if (Op == TEXT("save"))   // 「旧档路径|名字」，路径空 = 新建
	{
		if (!Arg.Split(TEXT("|"), &A, &B)) { A.Reset(); B = Arg; }
		const FString Use = B.TrimStartAndEnd().IsEmpty() ? FText::FormatNamed(XWText::Get(TEXT("SavePage.DefaultName")), TEXT("Turn"), FText::AsNumber(Host.GetTurn ? Host.GetTurn() : 0)).ToString() : B.TrimStartAndEnd();
		SaveError = Host.Save ? Host.Save(A, Use) : XWText::Str(TEXT("SavePage.SaveFailed"));
		RefreshSaves();
		++Serial;
	}
	else if (Op == TEXT("look")) { if (Host.SelectLook) { Host.SelectLook(FCString::Atoi(*Arg)); } }
	else if (Op == TEXT("apply"))
	{
		TSharedPtr<FJsonObject> Pending;
		const TSharedRef<TJsonReader<>> R = TJsonReaderFactory<>::Create(Arg);
		if (FJsonSerializer::Deserialize(R, Pending) && Pending.IsValid()) { Apply(Pending); }
	}
	else if (Op == TEXT("keep")) { KeepVideo(); }
	else if (Op == TEXT("revert")) { RevertVideo(); }
	else if (Op == TEXT("key"))   // ⚠️ 密钥：不进日志、不回显（同 Slate 设置面板的「保存密钥」）
	{
		const FString Why = XWLLM::SaveApiKey(Arg);
		KeyMessage = Why.IsEmpty() ? XWText::Str(TEXT("Settings.KeySaved")) : Why;
		++Serial;
	}
	else { return false; }
	return true;
}

void FXWWebShell::Apply(const TSharedPtr<FJsonObject>& P)
{
	UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
	if (!Settings || bConfirmingVideo) { return; }
	const FIntPoint OldRes = Settings->GetScreenResolution();
	const EWindowMode::Type OldMode = Settings->GetFullscreenMode();
	FString ResText, X, Y;
	FIntPoint Res = OldRes;
	if (P->TryGetStringField(TEXT("resolution"), ResText) && ResText.Split(TEXT("x"), &X, &Y)) { Res = FIntPoint(FCString::Atoi(*X), FCString::Atoi(*Y)); }
	const EWindowMode::Type Mode = EWindowMode::ConvertIntToWindowMode((int32)P->GetNumberField(TEXT("windowMode")));
	const bool bVideoChanged = Res != OldRes || Mode != OldMode;
	Settings->SetScreenResolution(Res);
	Settings->SetFullscreenMode(Mode);
	const int32 Quality = (int32)P->GetNumberField(TEXT("quality"));
	if (Quality >= 0 && Quality != Settings->GetOverallScalabilityLevel()) { Settings->SetOverallScalabilityLevel(Quality); }
	Settings->SetVSyncEnabled(P->GetBoolField(TEXT("vsync")));
	Settings->SetUIScale(FCString::Atof(*P->GetStringField(TEXT("uiScale"))));
	Settings->SetAutosaveIntervalTurns((int32)P->GetNumberField(TEXT("autosave")));
	Settings->SetLanguage(P->GetStringField(TEXT("language")));   // 下面的 Apply*Settings 里生效
	Settings->SetReduceMotion(P->GetBoolField(TEXT("reduceMotion")));
	bool bQuick = false;
	if (P->TryGetBoolField(TEXT("quickAnimations"), bQuick)) { Settings->SetQuickAnimations(bQuick); }
	Settings->SetVoiceBubbleMode((int32)P->GetNumberField(TEXT("voiceBubbles")));
	Settings->SetLLMAnswerLanguage(P->GetStringField(TEXT("llmLanguage")));
	Settings->SetLLMEnabled(P->GetBoolField(TEXT("llm")));
	FXWLLMUserOptions LLM = Settings->GetLLMOptions();
	LLM.Endpoint = P->GetStringField(TEXT("llmEndpoint"));
	Settings->SetLLMOptions(LLM);
	Settings->ApplyLLM();   // 当场生效：排着的照旧发到新地址
	bool bTutorial = true;
	if (Host.SetTutorial && P->TryGetBoolField(TEXT("tutorial"), bTutorial)) { Host.SetTutorial(bTutorial); }   // 这一局的新手指引
	++Serial;

	if (GIsEditor)
	{
		// ⚠️ 编辑器内不动分辨率与窗口模式：视口不归游戏管
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
		return;
	}
	Settings->ApplySettings(false);
	if (bVideoChanged)
	{
		bConfirmingVideo = true;   // 15 秒不点「保留」自动还原：防止切到显示器不支持的模式后黑屏回不来
		ConfirmDeadline = FPlatformTime::Seconds() + VideoConfirmSeconds;
		return;
	}
	Settings->ConfirmVideoMode();
	Settings->SaveSettings();
}

void FXWWebShell::KeepVideo()
{
	if (!bConfirmingVideo) { return; }
	if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get()) { Settings->ConfirmVideoMode(); Settings->SaveSettings(); }
	bConfirmingVideo = false;
	++Serial;
}

void FXWWebShell::RevertVideo()
{
	if (!bConfirmingVideo) { return; }
	if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->RevertVideoMode();
		Settings->ApplyResolutionSettings(false);
		Settings->SaveSettings();
	}
	bConfirmingVideo = false;
	++Serial;
}

void FXWWebShell::Tick()
{
	if (bConfirmingVideo && FPlatformTime::Seconds() >= ConfirmDeadline) { RevertVideo(); }
}
