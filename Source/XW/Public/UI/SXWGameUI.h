// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Look/XWLookSubsystem.h"
#include "UI/SXWLoadPage.h"
#include "UI/SXWSavePage.h"

class SBox;


/**
 * ============================================================================
 * 游戏关卡里的两块界面（MF.1）
 * ============================================================================
 *
 *   SXWTurnBar     右下角结束回合缎带（⭐ 只有手动单步，用户定；R-9 照界面原型改成猩红燕尾缎带 + 急奏提醒）
 *   SXWCourtNav    右侧朝政入口（R-9）
 *   SXWTurnBanner  回合横幅（R-9）
 *   SXWPauseMenu   Esc 暂停菜单
 *
 * ⚠️ 顶栏产出、响动表不在这一步（用户：「之后再说」）。
 * ============================================================================
 */

class XW_API SXWTurnBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTurnBar) {}
		SLATE_ATTRIBUTE(int32, Turn)
		/** 按钮上的字（A-5：下一个事件（n）/ 结束回合 / 其他文明正在行动） */
		SLATE_ATTRIBUTE(FText, ButtonText)
		/** 缎带上面那行提醒（「还有 2 本急奏未批」）；空 = 不显示（R-9） */
		SLATE_ATTRIBUTE(FText, Warn)
		SLATE_EVENT(FSimpleDelegate, OnNextTurn)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** 右侧朝政入口要的数（R-9）：直接借顶栏那份，不另算 */
struct FXWTopBarData;

/**
 * 右侧朝政入口（地图美术重做 R-9，照界面原型的 #nav）：三个大格 + 四个小格。
 *
 * | 格 | 点了 | 角标 / 右边的字 |
 * | --- | --- | --- |
 * | 奏章（大） | 政令面板奏章页 | 待批几本（猩红角标） |
 * | 政体（大） | 政令面板神令页 | 顶栏原来「政令」按钮上的字 |
 * | 神谕（大） | 献祭与神谕面板 | 顶栏原来「神谕」按钮上的字 |
 * | 星位图 · 圣训 · 教会 · 王（小） | 星位图 / 政令面板圣训页 / 教会页 / 选中主角 | — |
 *
 * 原型里的「敕令」「外交」两格游戏里没有单独的入口，问题记在 DevDocs/5-Flow/Plans/界面待定问题.md。
 */
class XW_API SXWCourtNav : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWCourtNav) {}
		SLATE_ARGUMENT(TFunction<const FXWTopBarData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnMemorials)
		SLATE_EVENT(FSimpleDelegate, OnPolicy)
		SLATE_EVENT(FSimpleDelegate, OnOracle)
		SLATE_EVENT(FSimpleDelegate, OnStarChart)
		SLATE_EVENT(FSimpleDelegate, OnMethods)
		SLATE_EVENT(FSimpleDelegate, OnChurch)
		SLATE_EVENT(FSimpleDelegate, OnKing)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/**
 * 回合横幅（R-9，照界面原型的 #banner）：回合数一变，一道猩红横带从中间张开、字从左滑进再滑出，1.9 秒。
 * 不挡鼠标；第一次拿到回合数（读档、开局）不放。
 */
class XW_API SXWTurnBanner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTurnBanner) {}
		SLATE_ATTRIBUTE(int32, Turn)
		/** 第二行（年号或时代） */
		SLATE_ATTRIBUTE(FText, SubText)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<int32> Turn;
	TAttribute<FText> SubText;
	int32 LastTurn = -1;
	double StartTime = -100.0;
	double Now = 0.0;
	FText ShownBig;
	FText ShownSub;
	FText ShownEn;
};

/**
 * 暂停菜单。
 *
 *   继续 / 保存游戏 / 读取存档 / 切换光照与天空 / 设置 / 回主菜单 / 退出游戏（二次确认）
 *   保存游戏 = SXWSavePage、读取存档 = SXWLoadPage（MF.9，与主菜单共用）、设置 = SXWSettingsPanel（MF.3），
 *   打开时替换中间那块面板。
 *
 * Esc 逐层退：页面里的确认框 → 页面 → 关掉菜单。
 */
class XW_API SXWPauseMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPauseMenu) {}
		SLATE_ATTRIBUTE(EXWLook, CurrentLook)
		/** 当前回合（存档默认名用） */
		SLATE_ATTRIBUTE(int32, CurrentTurn)
		SLATE_EVENT(FSimpleDelegate, OnResume)
		/** 存档页点了保存 / 覆盖；返回 true 时菜单回到主页 */
		SLATE_EVENT(FOnXWSaveGame, OnSaveGame)
		/** 读档页选了存档 */
		SLATE_EVENT(FOnXWLoadSave, OnLoadSave)
		SLATE_EVENT(FOnXWLookSelected, OnSelectLook)
		SLATE_EVENT(FSimpleDelegate, OnReturnToFrontEnd)
		SLATE_EVENT(FSimpleDelegate, OnQuit)
		/** 这一局的新手指引（E-8a，传给设置面板） */
		SLATE_ARGUMENT(TFunction<bool()>, TutorialGetter)
		SLATE_ARGUMENT(TFunction<void(bool)>, TutorialSetter)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 每次打开时回到主页 */
	void ResetToMainPage();
	/** 直接翻到读档页（失败画面「读档」，E-9） */
	void ShowLoadPage() { ShowPage(EPage::Load); }
	/** 切语言后重建界面时用：重建前在不在设置页、重建后翻回去（日语版 T-3） */
	bool IsOnSettingsPage() const { return CurrentPage == EPage::Settings; }
	void ShowSettingsPage() { ShowPage(EPage::Settings); }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	enum class EPage : uint8 { Main, Save, Load, Looks, Settings, ConfirmQuit };

	void ShowPage(EPage Page);
	TSharedRef<SWidget> BuildMainPage();
	TSharedRef<SWidget> BuildLooksPage();
	TSharedRef<SWidget> BuildConfirmQuit();

	TAttribute<EXWLook> CurrentLook;
	TAttribute<int32> CurrentTurn;
	FSimpleDelegate OnResume;
	FOnXWSaveGame OnSaveGame;
	FOnXWLoadSave OnLoadSave;
	FOnXWLookSelected OnSelectLook;
	FSimpleDelegate OnReturnToFrontEnd;
	FSimpleDelegate OnQuit;
	TFunction<bool()> TutorialGetter;
	TFunction<void(bool)> TutorialSetter;

	EPage CurrentPage = EPage::Main;
	TSharedPtr<SBox> PageHost;
	TSharedPtr<class SXWSettingsPanel> SettingsPanel;
	TSharedPtr<SXWSavePage> SavePage;
	TSharedPtr<SXWLoadPage> LoadPage;
};
