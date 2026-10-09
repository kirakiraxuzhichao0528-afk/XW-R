// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SVerticalBox;

/** 通知栏的一条（玩家介入 A-9c） */
struct FXWNotifyEntry
{
	/** 0 挡回合的事件 · 1 只提醒的事件 · 2 这几回合发生的大事 */
	int32 Kind = 0;
	FString Text;
	/** 能不能划掉（挡回合的不能） */
	bool bDismissable = false;
	/** 宿主认它（点了跳哪、划掉记哪） */
	FString Key;
	/** 挡回合但能「先不管」的事件：划掉的按钮写「先不管」，交给宿主下指令（玩家介入 B-d） */
	bool bPutOff = false;
};

DECLARE_DELEGATE_OneParam(FOnXWNotify, int32 /*Index*/);

/**
 * 通知栏（玩家介入 A-9c）：屏幕右侧竖排、新的在上。挡回合的朱砂、只提醒的金、大事米白；
 * 点一条交给宿主跳过去，「×」划掉（挡回合的没有 ×）。
 */
class XW_API SXWNotifyBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWNotifyBar) {}
		SLATE_ARGUMENT(TFunction<const TArray<FXWNotifyEntry>*()>, EntriesGetter)
		SLATE_EVENT(FOnXWNotify, OnClick)
		SLATE_EVENT(FOnXWNotify, OnDismiss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TFunction<const TArray<FXWNotifyEntry>*()> EntriesGetter;
	FOnXWNotify OnClick;
	FOnXWNotify OnDismiss;
	TSharedPtr<SVerticalBox> List;
	FString BuiltSignature;

	void Rebuild();
};
