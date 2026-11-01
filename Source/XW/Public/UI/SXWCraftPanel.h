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
	/** 谁出钱（L9c 个人出钱打造）：空 = 城库；主角、神授的人自己出，料照首都集市当场买 */
	FPersonHandle Patron;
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
	/** 个人出钱时出钱的人对这一类的适性（L9c 界面统一更新 B6）；不合身（倍数 < 1）的灰着 */
	FString Fit;
	bool bUnfit = false;
};

/** 一件安抚物的位置或一个能换上的选项 */
struct FXWCraftItemRow
{
	FString Label;
	FItemHandle Item;
	/** 留给接下来要升的人（B6）：「留给某某」，灰着 */
	FString Reserved;
};

/** 一个能出钱的（B6）：城库，或主角、神授的人 */
struct FXWCraftPatron
{
	FPersonHandle Person;
	FString Label;
	bool bSelected = false;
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
	/** 「要 2 件：首项属性为敏捷、力量的安抚物（两件要同一档）」 */
	FString Need;
	TArray<FXWCraftItemRow> Picks;
	int32 OpenSlot = INDEX_NONE;
	TArray<FXWCraftItemRow> Options;
	TArray<FXWCraftLuxury> Luxuries;
	TArray<FXWCraftPatron> Patrons;
	/** 个人出钱：照首都集市买料多少、打造金币多少、一共、他身上有多少 */
	FString PatronCost;
	FString Strategic;
	FString Preview;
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
	/** 选了一件装备：安抚物按标签挑最低一档凑得齐的、档里先用低的，奇珍挑存量最多的 */
	XW_API void SelectEquipment(const FXWWorld& World, FXWCraftState& State, FName Equipment);
	/** 展开着的那一件换成 Item；换到别的档时，另几件换成同档里最低的（凑不上就空着；装备重核 6g-1：两件要同档） */
	XW_API void PickOption(const FXWWorld& World, FXWCraftState& State, FItemHandle Item);
	XW_API void Build(const FXWWorld& World, const FXWCraftState& State, FXWCraftData& Out);
	XW_API FString Describe(const FXWCraftData& Data);
}

/** 打造弹窗上的操作：0 选第 n 件装备 · 1 展开 / 收起第 n 件安抚物的「换…」· 2 换上列表第 n 项 · 3 选第 n 种奇珍 · 10 挂上 */
DECLARE_DELEGATE_TwoParams(FOnXWCraftAction, int32 /*Code*/, int32 /*Index*/);

/**
 * 打造弹窗（玩家介入 E-7f）：全屏压暗、模态，Esc 或「取消」退出。装备卡（解锁了的图纸，凑不出单子的灰着写原因）、
 * 安抚物（按标签自动挑同一档的，可一件件换）、奇珍、战略资源（从存量最多的扣）、预计（品级、四维、金币）、「挂上」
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
