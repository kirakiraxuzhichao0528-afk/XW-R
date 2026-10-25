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
 *   SXWPanel          面板：背景模糊 + 墨紫毛玻璃 + 上沿高光 + 金色角括号（R-9 照界面原型，原来的双线描边与四角回纹不用了）
 *   XWPaintPolygon    在控件里填一个多边形（切角、缎带、菱形格；Slate 没有 clip-path）
 *   SXWShape          形状块：切角 / 缎带 / 菱形底 + 斜纹 + 角括号；SXWShapeButton 是能点的那种（R-9）
 *   SXWButton         按钮：主（猩红）/ 次（骨白细线）/ 列表项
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

/**
 * 在控件的几何里填一个多边形（点是控件本地坐标，按顺序围一圈；从重心扇形三角化，凸的、星形的都行）。
 * R-9：原型的切角、缎带、菱形格、回合块都用它画。
 */
XW_API void XWPaintPolygon(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& Geometry,
	TConstArrayView<FVector2f> LocalPoints, const FLinearColor& Color);

/** 斜纹：在矩形里画 135° 的细斜线（原型 repeating-linear-gradient 的条纹），Spacing 是线距 */
XW_API void XWPaintStripes(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& Geometry,
	const FVector2f& Size, float Spacing, const FLinearColor& Color);

/** 装饰面板 */
class XW_API SXWPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPanel)
		: _Padding(FMargin(24.0f, 20.0f))
		, _bBlur(true)
		, _bCorners(true)
		, _Accent(FLinearColor::Transparent)
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(FMargin, Padding)
		/** 背景模糊（游戏里对应 BackgroundBlur；地图透上来会显得花） */
		SLATE_ARGUMENT(bool, bBlur)
		/** 金色角括号（左上、右下各一个 L） */
		SLATE_ARGUMENT(bool, bCorners)
		/** 上沿 2 px 的色条（原型左下信息卡是猩红）；透明 = 不画 */
		SLATE_ARGUMENT(FLinearColor, Accent)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bCorners = true;
	FLinearColor Accent = FLinearColor::Transparent;
};

/** 形状块的外形（R-9 照界面原型的 clip-path） */
enum class EXWShape : uint8
{
	Rect,
	SlantRight,       // 右边下端往里收 16 px（顶栏回合块）
	Ribbon,           // 两头各剪一个燕尾缺口（结束回合、准 / 驳按钮）
	Diamond,          // 菱形（精力格、头像框）
	CutBottomRight,   // 右下切角 16 px（朝政入口大格）
	CutTopRight,      // 右上切角 18 px（信息卡）
};

/**
 * 形状块（R-9）：先填一个多边形底（可带斜纹、金色角括号），再画子控件。
 * 原型里的猩红回合块、结束回合缎带、朝政入口格、精力菱形都用它；要能点就套在 SXWShapeButton 里。
 */
class XW_API SXWShape : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWShape)
		: _Shape(EXWShape::Rect)
		, _Fill(FLinearColor::Transparent)
		, _Outline(FLinearColor::Transparent)
		, _bStripes(false)
		, _bBrackets(false)
		, _Padding(FMargin(0.0f))
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(EXWShape, Shape)
		SLATE_ATTRIBUTE(FLinearColor, Fill)
		/** 描边（1 px，沿外形一圈）；透明 = 不画 */
		SLATE_ATTRIBUTE(FLinearColor, Outline)
		/** 135° 深色细斜纹（原型猩红块上的 repeating-linear-gradient） */
		SLATE_ARGUMENT(bool, bStripes)
		SLATE_ATTRIBUTE(bool, bBrackets)
		SLATE_ARGUMENT(FMargin, Padding)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 这种外形在 Size 里的顶点（本地坐标，顺时针） */
	static TArray<FVector2f> MakePoints(EXWShape Shape, const FVector2f& Size);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	EXWShape Shape = EXWShape::Rect;
	TAttribute<FLinearColor> Fill;
	TAttribute<FLinearColor> Outline;
	bool bStripes = false;
	TAttribute<bool> bBrackets;
};

/**
 * 能点的形状块（R-9）：底色按普通 / 悬停 / 按下换，悬停时往 HoverShift 那边挪一点（原型的格子悬停左移 8 px、缎带上浮 2 px）。
 * 子控件是按钮上的内容（字、图标、角标）。
 */
class XW_API SXWShapeButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWShapeButton)
		: _Shape(EXWShape::Rect)
		, _Fill(FLinearColor::Transparent)
		, _FillHover(FLinearColor::Transparent)
		, _bStripes(false)
		, _bBrackets(false)
		, _bUnderline(false)
		, _UnderlineColor(XWColors::Cinnabar)
		, _HoverShift(FVector2f(0.0f, 0.0f))
		, _Padding(FMargin(0.0f))
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(EXWShape, Shape)
		SLATE_ATTRIBUTE(FLinearColor, Fill)
		SLATE_ATTRIBUTE(FLinearColor, FillHover)
		SLATE_ARGUMENT(bool, bStripes)
		SLATE_ARGUMENT(bool, bBrackets)
		/** 悬停时底边亮一道色条（原型 .tile .ul） */
		SLATE_ARGUMENT(bool, bUnderline)
		SLATE_ARGUMENT(FLinearColor, UnderlineColor)
		SLATE_ARGUMENT(FVector2f, HoverShift)
		SLATE_ARGUMENT(FMargin, Padding)
		SLATE_ATTRIBUTE(FText, ToolTipText)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedPtr<class SButton> Button;
	TAttribute<FLinearColor> Fill;
	TAttribute<FLinearColor> FillHover;
	FVector2f HoverShift;
	FSimpleDelegate OnClickedDelegate;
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
