// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SEditableTextBox;

/** 亚当之子的一个候选（给选人卡看的；由 PlayerController 从世界里取好） */
struct FXWChildCandidate
{
	FString Name;
	FString Gender;
	int32 Age = 0;
	float ReasonCapacity = 0.0f;
	/** 和普通人比的百分位（0 ~ 1） */
	float ReasonPercentile = 0.0f;
	/** 四维：名字、成长、和普通人比的百分位 */
	TArray<FString> AttributeNames;
	TArray<float> Growth;
	TArray<float> GrowthPercentile;
};

/**
 * 亚当之子选人卡（玩家介入 A-4d）：屏幕正中、背景压暗，三个候选三列并排，点一列选中（描金边），
 * 下面一个名字框（预填选中那个的名字，可改）和「就是他了」。外观随机，卡上不放立绘。Enter = 就是他了
 */
class XW_API SXWAdamChildPicker : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_TwoParams(FOnConfirm, int32 /*Index*/, const FString& /*Name*/);

	SLATE_BEGIN_ARGS(SXWAdamChildPicker) {}
		SLATE_ARGUMENT(TArray<FXWChildCandidate>, Candidates)
		SLATE_EVENT(FOnConfirm, OnConfirm)
		/** 绑了才出「以后再说」（开局那一次不能不选；C-4） */
		SLATE_EVENT(FSimpleDelegate, OnCancel)
	SLATE_END_ARGS()

	/** 名字最多几个字 */
	static constexpr int32 MaxNameLength = 12;

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** 选中第几个（开发命令也用）：名字框换成他的名字 */
	void Select(int32 Index);

	/** 点「就是他了」（开发命令也用）；Name 不空就先填进名字框 */
	void Confirm(const FString& Name = FString());

	TSharedPtr<SWidget> GetFocusTarget() const;

private:
	TSharedRef<SWidget> MakeColumn(int32 Index);
	FString CleanName() const;

	TArray<FXWChildCandidate> Candidates;
	int32 Selected = 0;
	TSharedPtr<SEditableTextBox> NameBox;
	FOnConfirm OnConfirm;
	FSimpleDelegate OnCancel;
};
