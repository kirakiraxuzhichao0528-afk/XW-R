// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;

/** 晋升弹窗的状态（玩家介入 E-6b，存在 PlayerController 上）：挑好的安抚物、选的神赐术式、展开着的「换…」 */
struct FXWPromoteState
{
	FPersonHandle Person;
	/** 每一件一个位置（件数按配方）；没挑上的是空句柄 */
	TArray<FItemHandle> Picks;
	FName GodSkill;
	/** 展开「换…」的是第几件（INDEX_NONE = 没展开） */
	int32 OpenSlot = INDEX_NONE;
};

/** 一件安抚物的位置或一个能换上的选项 */
struct FXWPromoteItemRow
{
	FString Label;
	FItemHandle Item;
	/** 比配方高一档（完美晋升） */
	bool bOvertier = false;
	/** 从哪来（L9c 界面统一更新 B5）：身上带着的 */
	FString Source;
};

/** 一条神赐术式 */
struct FXWPromoteSkillCard
{
	FName Id;
	/** 打法（第 4 步 4e-3）：同一打法的卡挨着，换组时出一行组名 */
	FString Group;
	FString Title;
	FString Detail;
	bool bSelected = false;
	/** 已被别人持有（5j：神赐一人一条）：卡变灰、不能选，Holder 写持有人 */
	bool bTaken = false;
	FString Holder;
};

/** 晋升弹窗的内容（玩家介入 E-6b）：由 `XWPromotePanel::Build` 按世界与状态现算 */
struct FXWPromoteData
{
	bool bValid = false;
	FString Title;
	/** 两道闸 + 名额：每行一句，bGateOk 同下标 */
	TArray<FString> Gates;
	TArray<bool> GateOk;
	/** 「要 2 件『普通』：梦脂、珊泪」 */
	FString Need;
	TArray<FXWPromoteItemRow> Picks;
	int32 OpenSlot = INDEX_NONE;
	TArray<FXWPromoteItemRow> Options;
	/** 身上不够时从哪来（B5）：首都库这一档能顶的几件（王能赐）、几座城在凝；本国能去的集市上挂着几件、最低几金 */
	FString Stock;
	FString Market;
	TArray<FXWPromoteSkillCard> Skills;
	/** 成功率（1 = 必成）、四维各加多少 */
	float Chance = 1.0f;
	FString Preview;
	bool bCanPromote = false;
	FString Why;
	/** 下令用：在哪座城 */
	FCityHandle City;

	FString Signature() const;
};

namespace XWPromotePanel
{
	/** 这个人能不能打开晋升弹窗：配方这一阶开放才出按钮（OutShow），不在有祭坛的城时灰着（返回原因；空 = 能打开） */
	XW_API FString CanOpen(const FXWWorld& World, FPersonHandle Person, bool& OutShow);
	/** 打开时按配方从首都库里自动挑品级正好的 */
	XW_API void AutoPick(const FXWWorld& World, FXWPromoteState& State);
	XW_API void Build(const FXWWorld& World, const FXWPromoteState& State, FXWPromoteData& Out);
	/** 晋升指令（下令人是这个人自己） */
	XW_API FXWCommand MakeCommand(const FXWPromoteState& State, FCityHandle City);
	XW_API FString Describe(const FXWPromoteData& Data);
}

/** 晋升弹窗上的操作：0 展开 / 收起第 n 件的「换…」· 1 换上列表第 n 项 · 2 选第 n 条神赐术式 · 10 晋升 */
DECLARE_DELEGATE_TwoParams(FOnXWPromoteAction, int32 /*Code*/, int32 /*Index*/);

/**
 * 晋升弹窗（玩家介入 E-6b）：全屏压暗、模态，Esc 或「取消」退出。两道闸、安抚物（自动挑好，可一件件换，高一档的标完美晋升）、
 * 神赐术式（一条一张卡，默认不选）、成功率与四维预览、「晋升」按钮（条件都满足才亮）
 */
class XW_API SXWPromotePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPromotePanel) {}
		SLATE_ARGUMENT(TFunction<const FXWPromoteData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWPromoteAction, OnAction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWPromoteData*()> DataGetter;
	FSimpleDelegate OnClose;
	FOnXWPromoteAction OnAction;
	TSharedPtr<SVerticalBox> Body;
	FString BuiltSignature;
	void Rebuild();
};
