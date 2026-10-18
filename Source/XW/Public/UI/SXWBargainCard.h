// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;

/** 讨价还价卡要显示的东西（重做落地 1f-3，界面卡 UI.BargainCard）：由 `XWBargainCard::Build` 按世界现算 */
struct FXWBargainCardData
{
	bool bValid = false;
	FPersonHandle Person;
	/** 「某某 · 原指令」 */
	FString Title;
	/** 他开价的那句话 */
	FString Text;
	/** 条件一条一行（报酬、同伴、人情、承诺） */
	TArray<FString> Terms;
	/** 答应得了吗（付得起、原指令还做得了）；不行时的原因 */
	bool bCanAccept = false;
	FString AcceptReason;
};

namespace XWBargainCard
{
	/** 这个人这回合开的条件；没有（或不是这回合的）bValid = false */
	XW_API void Build(const FXWWorld& World, FPersonHandle Person, FXWBargainCardData& Out);

	/** 本国（玩家）这回合第一个待答复的人；没有返回空 */
	XW_API FPersonHandle FindPending(const FXWWorld& World, FCivilizationHandle Civ);
}

DECLARE_DELEGATE_OneParam(FOnXWBargainAnswer, bool /*bAccept*/);

/**
 * 讨价还价卡（重做落地 1f-3）：屏幕正中，压暗背景。他的名字与原指令、那句话、条件，「答应」「不答应」。
 * 条件只在这一回合有效，所以当场弹出（用户定甲）；答不了时「答应」灰着写原因。
 */
class XW_API SXWBargainCard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWBargainCard) {}
		SLATE_ARGUMENT(TFunction<const FXWBargainCardData*()>, DataGetter)
		SLATE_EVENT(FOnXWBargainAnswer, OnAnswer)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TFunction<const FXWBargainCardData*()> DataGetter;
	FOnXWBargainAnswer OnAnswer;
};
