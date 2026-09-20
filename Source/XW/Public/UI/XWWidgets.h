// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "UI/XWStyle.h"

/**
 * ============================================================================
 * 游戏内界面的基础控件（MF.1）
 * ============================================================================
 *
 * ⭐ 所有面板、按钮、弹窗都从这里拼，颜色字号一律取 FXWStyle。
 *
 *   SXWPanel          装饰面板：背景模糊 + 墨黑底 + 双线描边 + 四角回纹
 *   SXWButton         按钮：主（朱砂）/ 次（赤金描边）/ 列表项
 *   SXWVersionLabel   版本号（读 ProjectVersion）
 *   SXWConfirmDialog  二次确认弹窗（全屏压暗 + 居中面板）
 *
 * ⚠️ 角花不用 SVG：原始文件放进 Content/ 会被编辑器自动导入成资产，
 *    所以直接在 OnPaint 里画线，效果与样稿的 SVG 相同。
 * ============================================================================
 */

/**
 * ⭐ 一条淡金分隔线（高 1 px）。
 *
 * ⚠️⚠️ NB.0（2026-09-20）从 7 个 UI 文件里合过来 —— 它们各自在匿名命名空间里
 *    写了一份**完全相同**的 `MakeDivider()`。平时各自成块相安无事，
 *    ⭐⭐ 但 unity build 把其中两个并进同一个编译单元就是**重定义**，
 *    ⚠️ 而分组只要模块里**多一个 .cpp** 就会变 —— 下一个加文件的人莫名其妙地红。
 */
XW_API TSharedRef<SWidget> XWMakeDivider();

/** 装饰面板 */
class XW_API SXWPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPanel)
		: _Padding(FMargin(24.0f, 20.0f))
		, _bBlur(true)
		, _bCorners(true)
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(FMargin, Padding)
		/** 背景模糊（游戏里对应 BackgroundBlur；地图透上来会显得花） */
		SLATE_ARGUMENT(bool, bBlur)
		SLATE_ARGUMENT(bool, bCorners)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bCorners = true;
};

enum class EXWButtonKind : uint8
{
	Primary,
	Secondary,
	ListItem,
};

/** 按钮 —— 文字按钮，禁用时文字变暗、可带说明（悬停提示） */
class XW_API SXWButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWButton)
		: _Kind(EXWButtonKind::Secondary)
		, _FontSize(EXWFontSize::Body)
		, _MinWidth(0.0f)
		, _HAlign(HAlign_Center)
		, _bSelected(false)
	{}
		SLATE_ATTRIBUTE(FText, Text)
		SLATE_ARGUMENT(EXWButtonKind, Kind)
		SLATE_ARGUMENT(EXWFontSize, FontSize)
		SLATE_ARGUMENT(float, MinWidth)
		SLATE_ARGUMENT(EHorizontalAlignment, HAlign)
		/** 列表项的选中态：文字变亮金 + 左侧朱砂标记 */
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_ATTRIBUTE(FText, DisabledReason)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	EXWButtonKind Kind = EXWButtonKind::Secondary;
	TAttribute<bool> bSelected;
	FSimpleDelegate OnClickedDelegate;

	FSlateColor GetTextColor() const;
};

/** 版本号：「虚无之前 v0.1.0」 */
class XW_API SXWVersionLabel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWVersionLabel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static FText GetVersionText();
};

/** 二次确认弹窗：全屏压暗 + 居中面板 + 取消 / 确认 */
class XW_API SXWConfirmDialog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWConfirmDialog) {}
		SLATE_ARGUMENT(FText, Title)
		SLATE_ATTRIBUTE(FText, Message)
		SLATE_ARGUMENT(FText, ConfirmText)
		SLATE_ARGUMENT(FText, CancelText)
		SLATE_EVENT(FSimpleDelegate, OnConfirm)
		SLATE_EVENT(FSimpleDelegate, OnCancel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	FSimpleDelegate OnConfirm;
	FSimpleDelegate OnCancel;
};
