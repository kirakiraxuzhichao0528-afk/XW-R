// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/XWSaveFile.h"
#include "GenericPlatform/GenericWindow.h"

/**
 * C3 第 23 步：主菜单、暂停菜单、设置、存读档、制作人员名单的表现层逻辑（规格-23 第五节）。
 *
 * 设置的可选档与「应用」、显示模式 15 秒确认倒数、存档列表；
 * 开局、读档、存档、回主菜单这些交给宿主（前台控制器、局内控制器各给一份 `FXWC3ShellHost`）。设置与存档不是世界状态，`XWCore` 不动。
 */
struct FXWC3ShellHost
{
	bool bInGame = false;
	TFunction<void()> NewGame;
	TFunction<void()> Workshop;
	TFunction<void(const FString& Path)> Load;
	TFunction<void()> Quit;
	TFunction<void()> Resume;
	TFunction<void()> ToFront;
	/** ExistingPath 空 = 新建；返回空 = 成了，否则是失败原因 */
	TFunction<FString(const FString& ExistingPath, const FString& Name)> Save;
	/** 存不了的原因（大模型在想、开局没做完）；空 = 能存 */
	TFunction<FString()> SaveBlocked;
	TFunction<int32()> GetTurn;
	TFunction<int32()> GetLook;
	TFunction<void(int32 Look)> SelectLook;
	TFunction<void(bool)> SetTutorial;
};

/** 设置页改着的一份（点「应用」整份写回） */
struct FXWC3Settings
{
	FIntPoint Resolution = FIntPoint::ZeroValue;
	int32 WindowMode = 0;
	int32 Quality = 3;
	bool bVSync = false;
	float UIScale = 1.0f;
	int32 Autosave = 5;
	FString Language;
	bool bReduceMotion = false;
	bool bQuickAnimations = false;
	int32 VoiceBubbles = 0;
	bool bTutorial = true;
	bool bLLM = false;
	FString LLMEndpoint;
	FString LLMLanguage;
	int32 Look = -1;

	bool operator==(const FXWC3Settings& O) const
	{
		return Resolution == O.Resolution && WindowMode == O.WindowMode && Quality == O.Quality && bVSync == O.bVSync && FMath::IsNearlyEqual(UIScale, O.UIScale)
			&& Autosave == O.Autosave && Language == O.Language && bReduceMotion == O.bReduceMotion && bQuickAnimations == O.bQuickAnimations && VoiceBubbles == O.VoiceBubbles
			&& bTutorial == O.bTutorial && bLLM == O.bLLM && LLMEndpoint == O.LLMEndpoint && LLMLanguage == O.LLMLanguage && Look == O.Look;
	}
};

/** 一个选项：值（字符串）与显示名 */
struct FXWC3Option { FString Value; FText Label; };

namespace XWC3Shell
{
	/** 宿主：前台控制器开主菜单前、局内控制器开暂停菜单前设一次 */
	void SetHost(const FXWC3ShellHost& Host);
	const FXWC3ShellHost& GetHost();

	// --- 设置 ---
	FXWC3Settings Current();
	FXWC3Settings Defaults();
	/** 写回并生效；分辨率或窗口模式改了（不在编辑器里）返回 true = 要出「保留此显示设置？」倒数 */
	bool Apply(const FXWC3Settings& S);
	void KeepVideo();
	void RevertVideo();
	bool IsConfirmingVideo();
	int32 VideoSecondsLeft();
	/** 每帧（宿主 Tick 调）：倒数到了自动还原 */
	void Tick();
	/** 本机的新手指引开关同步到控制台变量 `xw.ui.guide`（C3 教学读它） */
	void SyncGuideVariable();

	void Resolutions(int32 WindowMode, const FIntPoint& Current, TArray<FXWC3Option>& Out);
	void WindowModes(TArray<FXWC3Option>& Out);
	void Qualities(TArray<FXWC3Option>& Out);
	void UIScales(TArray<FXWC3Option>& Out);
	void Autosaves(TArray<FXWC3Option>& Out);
	void Languages(TArray<FXWC3Option>& Out, bool bFollowUI);
	void VoiceBubbleModes(TArray<FXWC3Option>& Out);
	void Looks(TArray<FXWC3Option>& Out);
	/** 按键一览（只列） */
	void KeyRows(TArray<TPair<FText, FText>>& Out);
	/** 大模型：状态一行、密钥一行、实际用的地址与模型 */
	FText LLMStatus();
	FText LLMKeyStatus();
	FText LLMEndpointLine();
	/** 保存密钥：返回结果（⚠️ 密钥不进日志、不回显） */
	FText SaveKey(const FString& Key);

	// --- 存档 ---
	/** 「第 6 年 · 古典时代」（旧档缺年份写「第 N 回合」；存在临世里的写「第 5 年与第 6 年之间」） */
	FText WhenText(const FXWSaveSummary& S);
	FText DefaultSaveName();

	// --- 前台的几样（数据表报错、正在进入） ---
	void ShowDataErrors(const TArray<FString>& Errors);
	/** 一句提示、一个「确认」（前台读档失败的原因，第 97 问乙 d） */
	void ShowNotice(const FText& Title, const FText& Body);
	void ShowLoading(const FText& Txt);
}
