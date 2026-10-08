// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Story/StoryTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UTexture2D;
struct FSlateBrush;

DECLARE_DELEGATE_OneParam(FOnXWStoryChoose, int32 /*显示出来的第几个选项；-1 = 继续 / 知道了*/);

/**
 * 剧情的一页（玩家介入 A-3c）。三种样子，按剧情种类：
 *
 * | 种类 | 样子 |
 * | --- | --- |
 * | 开场页 | 全屏黑底，上面约六成是图（没图是暗色渐变），下面是文字；右下「下一页」或选项，右上「跳过」 |
 * | 对话 | 压暗背景，正中一张卡：左边立绘（没立绘是名字牌），右边说话人、文字、选项（没有选项是「继续」） |
 * | 顾问 | 屏幕左侧偏下一张小卡，不压暗、不挡操作；说话人、文字、「知道了」或选项 |
 *
 * 一页现建一个控件；翻页、排队、选项的去向都在 `AXWDemoPlayerController`，这里只画当前这一页、点了回调。
 * 图和立绘是 `Content/XW/Text/Story/` 下的 PNG 等图片文件，打开时读成贴图；读不到就画没图的样子。
 */
class XW_API SXWStoryView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWStoryView) : _Kind(EStoryKind::Dialog) {}
		SLATE_ARGUMENT(EStoryKind, Kind)
		/** 说话人显示的名字（空 = 旁白） */
		SLATE_ARGUMENT(FText, Speaker)
		SLATE_ARGUMENT(FText, Body)
		/** 能看到的选项的文字 */
		SLATE_ARGUMENT(TArray<FText>, Options)
		/** 没有选项时那个按钮的字（继续 / 关闭 / 下一页 / 知道了） */
		SLATE_ARGUMENT(FText, ContinueText)
		/** 图（开场页）、立绘（对话）：相对 `Story/` 的路径，空 = 没有 */
		SLATE_ARGUMENT(FString, Image)
		/** 第几页 / 共几页（开场页右下角；共 ≤ 1 不显示） */
		SLATE_ARGUMENT(int32, PageIndex)
		SLATE_ARGUMENT(int32, PageTotal)
		SLATE_EVENT(FOnXWStoryChoose, OnChoose)
		/** 开场页右上「跳过」 */
		SLATE_EVENT(FSimpleDelegate, OnSkip)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TSharedRef<SWidget> BuildButtons(const FArguments& InArgs);
	TSharedRef<SWidget> BuildOpening(const FArguments& InArgs);
	TSharedRef<SWidget> BuildDialog(const FArguments& InArgs);
	TSharedRef<SWidget> BuildAdvisor(const FArguments& InArgs);
	/** 读图；读不到返回 false */
	bool LoadImage(const FString& RelativePath);

	EStoryKind Kind = EStoryKind::Dialog;
	int32 OptionCount = 0;
	FOnXWStoryChoose OnChoose;
	FSimpleDelegate OnSkip;

	TStrongObjectPtr<UTexture2D> Texture;
	TSharedPtr<FSlateBrush> ImageBrush;
};
