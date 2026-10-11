// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;
class SHorizontalBox;
struct FXWCommand;

/** 政令面板上的一个神令槽（玩家介入 E-3b） */
struct FXWPolicySlotView
{
	/** 在 `FCivilizationPolicies::Slots` 里的下标 */
	int32 Index = INDEX_NONE;
	/** 「工农」 */
	FString Category;
	/** 插着的神令名；空槽写「空」 */
	FString Card;
	bool bEmpty = true;
};

/** 一张能挑的神令，或一个政体（按钮写什么、能不能点、灰着的原因、要不要先确认） */
struct FXWPolicyChoice
{
	FName Id;
	FString Title;
	TArray<FString> Lines;
	FString Button;
	bool bEnabled = false;
	FString Why;
	/** 这次要花多少金币（> 0 先弹确认框） */
	float Cost = 0.0f;
	/** 插着的 / 现行的（金色标出） */
	bool bCurrent = false;
};

/** 信条页的一层（E-3c） */
struct FXWCreedLayerView
{
	int32 Layer = 1;
	/** 「层 1 · 要契约神谕、国库信仰 ≥ 20 · 已解锁」 */
	FString Title;
	bool bUnlocked = false;
	/** 三张卡（产出 / 城市 / 信仰）；这一层没内容就空 */
	TArray<FXWPolicyChoice> Choices;
};

/** 玩家在面板上的选择（存在 PlayerController 上） */
struct FXWPolicySelection
{
	/** 0 神令 · 1 政体 · 2 信条 */
	int32 Page = 0;
	/** 选中的槽（`Slots` 的下标）；INDEX_NONE = 按默认挑 */
	int32 Slot = INDEX_NONE;
};

/** 政令面板的内容（玩家介入 E-3b）：由 `XWPolicyPanel::Build` 按世界现算 */
struct FXWPolicyPanelData
{
	bool bValid = false;
	int32 Page = 0;
	FString Header;
	/** 换卡的价钱（免费窗口开着 / 每次多少金币） */
	FString PriceLine;
	/** 还没有政体时的一句 */
	FString Notice;
	TArray<FXWPolicySlotView> Slots;
	/** 选中的槽（`Slots` 的下标，不是 `FCivilizationPolicies::Slots` 的） */
	int32 SelectedSlot = INDEX_NONE;
	/** 神令页：选中的槽能挑的神令（已解锁的在前） */
	TArray<FXWPolicyChoice> Decrees;
	/** 政体页 */
	TArray<FXWPolicyChoice> Governments;
	/** 信条页（E-3c）：七层 */
	TArray<FXWCreedLayerView> Creeds;

	FString Signature() const;
};

namespace XWPolicyPanel
{
	/** 按世界现算犹格文明的政令面板 */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWPolicySelection& Sel, FXWPolicyPanelData& Out);
	/** 插神令的指令（下令人是王） */
	XW_API FXWCommand MakeSlotCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Decree, int32 SlotIndex);
	/** 换政体的指令（下令人是王） */
	XW_API FXWCommand MakeGovernmentCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Government);
	/** 顶栏按钮上的字：「政令」/「政令：可免费换」/「政令：有空槽」 */
	XW_API FString TopBarText(const FXWWorld& World, FCivilizationHandle Civ);
	/** 选信条的指令（下令人是王，E-3c） */
	XW_API FXWCommand MakeCreedCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Creed);
	/** 顶栏「信条」按钮上的字：有能选的写「信条：可选」 */
	XW_API FString CreedTopBarText(const FXWWorld& World, FCivilizationHandle Civ);
}

DECLARE_DELEGATE_OneParam(FOnXWPolicyIndex, int32);
DECLARE_DELEGATE_TwoParams(FOnXWPolicyCreed, int32 /*Layer 下标*/, int32 /*Choice*/);

/**
 * 政令面板（玩家介入 E-3b）：全屏压暗、模态，Esc 或「关闭」退出。页签：神令 / 政体。
 * 神令页：上面一排神令槽（点了选中），下面列选中的槽同类的神令，点了插进去（要花金币的先确认，由 PlayerController 管）。
 * 政体页：神权政体一张一张，现行的标出来，其余能采用的点了换。
 * 信条页（E-3c）：本国主神的信条树七层，每层三张，能选的点了选（先确认，选定不能换）。
 */
class XW_API SXWPolicyPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPolicyPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWPolicyPanelData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWPolicyIndex, OnPage)
		SLATE_EVENT(FOnXWPolicyIndex, OnSlot)
		SLATE_EVENT(FOnXWPolicyIndex, OnDecree)
		SLATE_EVENT(FOnXWPolicyIndex, OnGovernment)
		SLATE_EVENT(FOnXWPolicyCreed, OnCreed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWPolicyPanelData*()> DataGetter;
	FSimpleDelegate OnClose;
	FOnXWPolicyIndex OnPage;
	FOnXWPolicyIndex OnSlot;
	FOnXWPolicyIndex OnDecree;
	FOnXWPolicyIndex OnGovernment;
	FOnXWPolicyCreed OnCreed;
	TSharedPtr<SHorizontalBox> TabRow;
	TSharedPtr<SVerticalBox> Body;
	FString BuiltSignature;

	void Rebuild();
};
