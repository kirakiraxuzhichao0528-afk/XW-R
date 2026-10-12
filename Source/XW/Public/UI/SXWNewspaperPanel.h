// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;

/** 报纸面板的内容（玩家介入 E-10）：由 `XWNewspaperPanel::Build` 按世界现算 */
struct FXWNewspaperData
{
	bool bValid = false;
	/** 第几期（0 = 一期都还没出）、一共出了几期 */
	int32 Number = 0;
	int32 Published = 0;
	/** 「第 n 期 · 第 a ~ b 回合」 */
	FString Header;
	/** 犹格的一句开场（剧情表 `Notice.Newspaper`） */
	FString Opening;
	TArray<FString> Items;
	/** 「这一段一共 m 件事，挑了重要的 n 件」/「第 20 回合出第一期」 */
	FString Note;

	FString Signature() const;
};

namespace XWNewspaperPanel
{
	/** Number ≤ 0 = 最新一期 */
	XW_API void Build(const FXWWorld& World, int32 Number, FXWNewspaperData& Out);
	XW_API FString Describe(const FXWNewspaperData& Data);
}

/** 报纸面板上的操作：0 上一期 · 1 下一期 */
DECLARE_DELEGATE_OneParam(FOnXWNewspaperAction, int32 /*Code*/);

/** 报纸面板（玩家介入 E-10）：全屏压暗、模态，Esc 或「关闭」退出；能翻往期 */
class XW_API SXWNewspaperPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWNewspaperPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWNewspaperData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWNewspaperAction, OnAction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWNewspaperData*()> DataGetter;
	FSimpleDelegate OnClose;
	FOnXWNewspaperAction OnAction;
	TSharedPtr<SVerticalBox> Body;
	FString BuiltSignature;
	void Rebuild();
};
