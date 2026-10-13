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
 *   SXWTurnBar     右下角回合控制条：第 N 回合 + 「下一回合」（⭐ 只有手动单步，用户定）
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
		SLATE_EVENT(FSimpleDelegate, OnNextTurn)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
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
