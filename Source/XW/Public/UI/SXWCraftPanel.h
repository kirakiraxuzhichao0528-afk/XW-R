// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;

/** 打造弹窗的状态（玩家介入 E-7f，存在 PlayerController 上）：哪座城、选的装备、挑好的安抚物、选的奇珍、展开着的「换…」 */
struct FXWCraftState
{
	FCityHandle City;
	FName Equipment;
	/** 每一件一个位置（件数与种类按装备表）；没挑上的是空句柄 */
	TArray<FItemHandle> Picks;
	FName Luxury;
	/** 展开「换…」的是第几件（INDEX_NONE = 没展开） */
	int32 OpenSlot = INDEX_NONE;
};

/** 一件能打的装备 */
struct FXWCraftCard
{
	FName Id;
	FString Title;
	FString Detail;
	bool bSelected = false;
	/** 按默认挑法凑得出一张合规的单子；凑不出灰着写原因 */
	bool bReady = false;
	FString Why;
};

/** 一件安抚物的位置或一个能换上的选项 */
struct FXWCraftItemRow
{
	FString Label;
	FItemHandle Item;
	/** 比保底高一档（越级） */
	bool bOvertier = false;
};

/** 一种能用的奇珍 */
struct FXWCraftLuxury
{
	FName Id;
	FString Label;
	bool bSelected = false;
};

/** 打造弹窗的内容（玩家介入 E-7f）：由 `XWCraftPanel::Build` 按世界与状态现算 */
struct FXWCraftData
{
	bool bValid = false;
	FString Title;
	TArray<FXWCraftCard> Cards;
	/** 「要 2 件：木髓、风絮（保底「普通」，高一档算越级）」 */
	FString Need;
	TArray<FXWCraftItemRow> Picks;
	int32 OpenSlot = INDEX_NONE;
	TArray<FXWCraftItemRow> Options;
	TArray<FXWCraftLuxury> Luxuries;
	FString Strategic;
	FString Preview;
	float Chance = 1.0f;
	bool bCanStart = false;
	FString Why;
	/** 「挂上」下的指令（挂区域项目，带单子） */
	FXWCommand Command;

	FString Signature() const;
};

namespace XWCraftPanel
{
	/** 这座城现在能不能挂打造（城主观察层给了打造部件）；不能返回原因 */
	XW_API FString CanOpen(const FXWWorld& World, FCityHandle City);
	/** 选了一件装备：安抚物按种类自动挑保底品级的（越级要自己换），奇珍挑套的偏向对得上加值最高一维的，没有就挑存量最多的 */
	XW_API void SelectEquipment(const FXWWorld& World, FXWCraftState& State, FName Equipment);
	XW_API void Build(const FXWWorld& World, const FXWCraftState& State, FXWCraftData& Out);
	XW_API FString Describe(const FXWCraftData& Data);
}

/** 打造弹窗上的操作：0 选第 n 件装备 · 1 展开 / 收起第 n 件安抚物的「换…」· 2 换上列表第 n 项 · 3 选第 n 种奇珍 · 10 挂上 */
DECLARE_DELEGATE_TwoParams(FOnXWCraftAction, int32 /*Code*/, int32 /*Index*/);

/**
 * 打造弹窗（玩家介入 E-7f）：全屏压暗、模态，Esc 或「取消」退出。装备卡（解锁了的图纸，凑不出单子的灰着写原因）、
 * 安抚物（按种类自动挑保底品级，可一件件换，高一档标越级）、奇珍（套与偏向）、战略资源（从存量最多的扣）、预计（成功率、加值范围、金币）、「挂上」
 */
class XW_API SXWCraftPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWCraftPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWCraftData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWCraftAction, OnAction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWCraftData*()> DataGetter;
	FSimpleDelegate OnClose;
	FOnXWCraftAction OnAction;
	TSharedPtr<SVerticalBox> Body;
	FString BuiltSignature;
	void Rebuild();
};
