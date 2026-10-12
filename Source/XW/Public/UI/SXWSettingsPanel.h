// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SBox;

/**
 * ============================================================================
 * 设置面板（MF.3）—— 主菜单与暂停菜单共用
 * ============================================================================
 *
 *   画面   分辨率 · 窗口模式 · 画质 · 垂直同步
 *   界面   界面缩放 · 语言
 *   游戏   自动存档间隔
 *
 * 【⭐ 改完点「应用」才生效】（用户定）改动先记在 Pending 里；
 *    「返回」直接丢弃未应用的改动；「恢复默认」只填回 Pending，同样要点应用。
 *
 * 【⭐ 分辨率 / 窗口模式变了】应用后弹「保留此显示设置？」，15 秒不点自动还原 ——
 *    防止切到显示器不支持的模式后黑屏回不来。走引擎自带的 ConfirmVideoMode / RevertVideoMode。
 *
 * 【选项控件】一律「‹ 当前值 ›」左右切换（Claude 定：一种控件，便于统一风格与以后接手柄）。
 *
 * 【Esc】宿主（主菜单 / 暂停菜单）把 Esc 转给 HandleEscape()：确认框在时 = 还原，否则 = 返回。
 * ============================================================================
 */
class XW_API SXWSettingsPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWSettingsPanel) {}
		SLATE_EVENT(FSimpleDelegate, OnClose)
		/** 这一局的新手指引（E-8a）：暂停菜单里给，主菜单不给（不给就不出这一行） */
		SLATE_ARGUMENT(TFunction<bool()>, TutorialGetter)
		SLATE_ARGUMENT(TFunction<void(bool)>, TutorialSetter)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 宿主收到 Esc 时调用 */
	void HandleEscape();

private:
	struct FPending
	{
		FIntPoint Resolution = FIntPoint::ZeroValue;
		EWindowMode::Type WindowMode = EWindowMode::Windowed;
		int32 Quality = 3;          // -1 = 自定义（引擎里被单项改过）
		bool bVSync = false;
		float UIScale = 1.0f;
		int32 AutosaveInterval = 5;
		FString Language = TEXT("zh-Hans");
		bool bLLM = false;
		bool bTutorial = true;

		bool operator==(const FPending& Other) const;
	};

	enum class ETab : uint8 { Display, Interface, Game, Keys };

	void LoadFromSettings();
	TFunction<bool()> TutorialGetter;
	TFunction<void(bool)> TutorialSetter;
	/** 密钥输入框（打码）与保存后的提示 */
	TSharedPtr<class SEditableTextBox> KeyBox;
	FText KeyMessage;
	void SaveKey();
	void RefreshResolutionList();
	void ShowTab(ETab Tab);

	TSharedRef<SWidget> BuildTabHeader();
	TSharedRef<SWidget> BuildDisplayTab();
	TSharedRef<SWidget> BuildInterfaceTab();
	TSharedRef<SWidget> BuildGameTab();
	/** 快捷键一览（E-8b）：只列，不能改 */
	TSharedRef<SWidget> BuildKeysTab();

	/** 一行设置：标签 ……… ‹ 值 › */
	TSharedRef<SWidget> MakeRow(const FText& Label, TAttribute<FText> Value,
		FSimpleDelegate OnPrev, FSimpleDelegate OnNext, TAttribute<bool> CanCycle = true);

	void CycleResolution(int32 Delta);
	void CycleWindowMode(int32 Delta);
	void CycleQuality(int32 Delta);
	void CycleUIScale(int32 Delta);
	void CycleAutosave(int32 Delta);
	void CycleLanguage(int32 Delta);

	void RestoreDefaults();
	void Apply();
	void KeepVideoMode();
	void RevertVideoMode();

	bool IsDirty() const { return !(Pending == Applied); }

	EActiveTimerReturnType TickCountdown(double InCurrentTime, float InDeltaTime);

	FSimpleDelegate OnClose;

	FPending Pending;
	FPending Applied;
	TArray<FIntPoint> Resolutions;

	ETab CurrentTab = ETab::Display;
	TSharedPtr<SBox> TabHost;

	bool bConfirmingVideo = false;
	double ConfirmDeadline = 0.0;
	TSharedPtr<class FActiveTimerHandle> CountdownTimer;
};
