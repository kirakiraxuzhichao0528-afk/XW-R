// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SEditableTextBox;

/**
 * 选首都界面（玩家介入 A-4c）的三块：顶部横幅、跟着鼠标的悬停卡片、确认卡。
 * 文字都是界面上的固定说明；犹格说的话在剧情表（顾问「顾问.选首都」）。
 */

/** 一格的信息（悬停卡片、确认卡共用；由 PlayerController 从世界里取好） */
struct FXWTileInfo
{
	int32 Tile = INDEX_NONE;
	/** 「平原 · 丘陵 · 森林」这样的一行 */
	FString Terrain;
	/** 产出（看不见的资源不算） */
	FString Yields;
	/** 看得见的资源；没有为空 */
	FString Resource;
	/** 临淡水 / 临海 */
	FString Water;
	float Score = 0.0f;
	/** 推荐城址的名次（1 起；不是推荐为 0） */
	int32 Rank = 0;
	/** 不能建的原因；能建为空 */
	FString WhyNot;
};

/** 顶部横幅：「选一块土地建首都」+ 说明 +「下一个推荐」 */
class XW_API SXWCapitalBanner : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWCapitalBanner) {}
		SLATE_ATTRIBUTE(FText, NextText)
		SLATE_EVENT(FSimpleDelegate, OnNext)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** 悬停卡片：跟着鼠标（位置由宿主每帧摆），内容照取值函数现取 */
class XW_API SXWTileInfoCard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTileInfoCard) {}
		SLATE_ARGUMENT(TFunction<const FXWTileInfo*()>, InfoGetter)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TFunction<const FXWTileInfo*()> InfoGetter;
};

/** 确认卡：这一格的摘要、城名输入框（预填建议名）、「建城」「换一块」；Esc = 换一块，Enter = 建城 */
class XW_API SXWCapitalConfirm : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnConfirm, const FString& /*CityName*/);

	SLATE_BEGIN_ARGS(SXWCapitalConfirm) {}
		SLATE_ARGUMENT(FXWTileInfo, Info)
		SLATE_ARGUMENT(FString, DefaultName)
		SLATE_EVENT(FOnConfirm, OnConfirm)
		SLATE_EVENT(FSimpleDelegate, OnCancel)
	SLATE_END_ARGS()

	/** 城名最多几个字 */
	static constexpr int32 MaxNameLength = 12;

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	/** 打开时把键盘焦点给输入框 */
	TSharedPtr<SWidget> GetFocusTarget() const;

private:
	FString CleanName() const;
	void Confirm();

	TSharedPtr<SEditableTextBox> NameBox;
	FOnConfirm OnConfirm;
	FSimpleDelegate OnCancel;
};
