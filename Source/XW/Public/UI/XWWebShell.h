// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Game/XWSaveFile.h"

/**
 * ============================================================================
 * 外壳的网页话题 `shell` / `prefs`（第一版落地 L9a-15 O1、O2；界面卡 UI.MainMenu、UI.SavePage、UI.LoadPage、UI.Settings）
 * ============================================================================
 *
 * 主菜单（前台关卡）与暂停菜单（局内 Esc）共用一个网页模块 `panels/shell.mjs`，照批三样张的「主菜单」「设置」：
 * 左边竖排菜单，右边换着显示读档、存档、设置、光照与天空。这里只管菜单自己的状态（开着哪一页、提示、正在进入、
 * 数据表错误、存档列表、显示模式确认倒数），不读世界：开局、读档、存档、回主菜单这些交给宿主（`FXWWebShellHost`）。
 *
 * | 话题 | 内容 |
 * | --- | --- |
 * | `shell` | 菜单开没开、哪一页、在前台还是局内、存档列表、设置的现值 / 默认 / 可选档 / 大模型状态、光照与天空 |
 * | `prefs` | 网页整体要知道的两项设置：减少动态、心声气泡（前台与局内都推） |
 *
 * 网页点了回 `shell.*`（见 `HandleAction`）。密钥（`shell.key`）不进日志。
 * ============================================================================
 */

/** 菜单交给宿主做的事（前台给前一组，局内给后一组；没给的按钮不出） */
struct FXWWebShellHost
{
	/** 局内（暂停菜单）还是前台（主菜单） */
	bool bInGame = false;
	TFunction<void()> NewGame;
	TFunction<void()> Workshop;
	TFunction<void(const FString& Path)> Load;
	TFunction<void()> Quit;
	/** 局内 */
	TFunction<void()> Resume;
	TFunction<void()> ToFront;
	/** ExistingPath 空 = 新建；返回空 = 成了，否则是失败原因 */
	TFunction<FString(const FString& ExistingPath, const FString& Name)> Save;
	TFunction<int32()> GetTurn;
	TFunction<int32()> GetLook;
	TFunction<void(int32 Look)> SelectLook;
	TFunction<bool()> GetTutorial;
	TFunction<void(bool)> SetTutorial;
};

class XW_API FXWWebShell
{
public:
	explicit FXWWebShell(FXWWebShellHost InHost) : Host(MoveTemp(InHost)) {}

	TSharedPtr<FJsonObject> BuildTopic() const;
	static TSharedPtr<FJsonObject> BuildPrefs();

	/** 处理 `shell.*`；不是这里的返回 false */
	bool HandleAction(const FString& Name, const FString& Arg);
	/** 显示模式确认倒数到了就还原（宿主每帧调） */
	void Tick();

	/** 打开 / 关上菜单（局内）；View = main · load · save · settings · looks */
	void Open(const FString& InView = TEXT("main"));
	void Close() { bOpen = false; bConfirmingVideo = false; }
	bool IsOpen() const { return bOpen; }
	bool IsOnSettings() const { return bOpen && View == TEXT("settings"); }

	void ShowNotice(const FText& Text) { Notice = Text.ToString(); }
	void ShowLoading(const FText& Text) { Loading = Text.ToString(); }
	void ShowDataErrors(const TArray<FString>& Errors) { DataErrors = Errors; }

	static constexpr double VideoConfirmSeconds = 15.0;

private:
	void SetView(const FString& InView);
	void RefreshSaves();
	void Apply(const TSharedPtr<FJsonObject>& Pending);
	void KeepVideo();
	void RevertVideo();
	TSharedRef<FJsonObject> SettingsJson() const;

	FXWWebShellHost Host;
	bool bOpen = false;
	FString View = TEXT("main");
	FString Notice;
	FString Loading;
	TArray<FString> DataErrors;
	TArray<FXWSaveSummary> Saves;
	FString SaveError;
	FString KeyMessage;
	bool bConfirmingVideo = false;
	double ConfirmDeadline = 0.0;
	/** 每次有事（存了、删了、应用了）+1：网页据此清掉自己挑着、改着的东西 */
	int32 Serial = 0;
};
