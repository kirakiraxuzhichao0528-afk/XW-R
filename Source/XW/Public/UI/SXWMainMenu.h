// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "UI/SXWLoadPage.h"

class SBox;

/**
 * ============================================================================
 * 主菜单（MF.2）
 * ============================================================================
 *
 * 【布局】整组在窗口下方 —— 标题居中在上，按钮在下横向排开（用户 2026-09-16 改；初版是左侧一竖列）。
 *
 * 【菜单项】继续游戏 / 新游戏 / 读取存档 / 设置 / 退出游戏
 *    继续游戏 = 读最新的一个可读存档，没有时置灰（MF.8）；读取存档是 SXWLoadPage（MF.8）；设置是 SXWSettingsPanel（MF.3）。
 *
 * 【提示行】ShowNotice()：按钮行下方一行朱砂字（比如读档失败退回主菜单时的原因）。
 *
 * 【新游戏】MF.5 起开局向导搬进了游戏关卡（SXWNewGameWizard）：
 *    这里只抛 OnNewGame，由前端 PlayerController 置「开局设置」标记并切到 L_XWGame。
 *
 * 【Esc】主页 → 弹「退出游戏」确认；确认框里再按 Esc 取消；设置页、读档页里 Esc 交给页面自己。
 * ============================================================================
 */
class XW_API SXWMainMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWMainMenu) {}
		/** 点了「新游戏」 */
		SLATE_EVENT(FSimpleDelegate, OnNewGame)
		/** 「继续游戏」或读档页选了一个存档 */
		SLATE_EVENT(FOnXWLoadSave, OnLoadSave)
		/** ⭐ 工坊里点了「角色制作」—— ⚠️ 宕主要切到捏人台（WS.3） */
		SLATE_EVENT(FSimpleDelegate, OnOpenCharacterMaker)

		/** 退出确认框里点了「退出」 */
		SLATE_EVENT(FSimpleDelegate, OnQuit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 切到「正在进入……」遮罩（切关卡前的那一帧）；Text 为空时用默认文字 */
	void ShowLoading(const FText& Text = FText::GetEmpty());

	/** 按钮行下方显示一行提示；传空文字清掉 */
	void ShowNotice(const FText& Text);

	/** ER-6-10D D-0：数据表有错，弹出错误列表（不开局） */
	void ShowDataErrors(const TArray<FString>& Errors);

	/** 切语言后重建界面时用：重建前在不在设置页、重建后翻回去（日语版 T-3） */
	bool IsOnSettingsPage() const { return CurrentPage == EPage::Settings; }
	void ShowSettingsPage() { ShowPage(EPage::Settings); }
	/** 网页主菜单（L9a-15）点了「工坊」：工坊不重做，翻到 Slate 工坊页；回到主页时网页接回去 */
	void ShowWorkshopPage() { ShowPage(EPage::Workshop); }
	bool IsOnMainPage() const { return CurrentPage == EPage::Main; }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	/** 点到空白处也把键盘焦点拿回来，否则 Esc 会丢 */
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	enum class EPage : uint8 { Main, Settings, Load, Workshop, ConfirmQuit, Loading, DataErrors };

	void ShowPage(EPage NewPage);
	TSharedRef<SWidget> BuildMainPage();
	TSharedRef<SWidget> BuildConfirmQuit();
	TSharedRef<SWidget> BuildLoading();
	TSharedRef<SWidget> BuildDataErrors();
	TArray<FString> DataErrors;

	FSimpleDelegate OnNewGame;
	FOnXWLoadSave OnLoadSave;
	FSimpleDelegate OnOpenCharacterMaker;
	FSimpleDelegate OnQuit;

	FText LoadingText;
	FText NoticeText;

	EPage CurrentPage = EPage::Main;
	TSharedPtr<SBox> PageHost;
	TSharedPtr<class SXWSettingsPanel> SettingsPanel;
	TSharedPtr<SXWLoadPage> LoadPage;
};
