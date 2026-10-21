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

/** 一个体制或一张信条（按钮写什么、能不能点、灰着的原因、要不要先确认） */
struct FXWPolicyChoice
{
	FName Id;
	FString Title;
	TArray<FString> Lines;
	FString Button;
	bool bEnabled = false;
	FString Why;
	/** 点了先弹确认框（换体制：已有体制时，要提醒冷却与加成停掉） */
	bool bConfirm = false;
	/** 现行的（金色标出） */
	bool bCurrent = false;
};

/** 信条页的一层（E-3c） */
struct FXWCreedLayerView
{
	int32 Layer = 1;
	/** 「层 1 · 要契约神启、国库信仰 ≥ 20 · 已解锁」 */
	FString Title;
	bool bUnlocked = false;
	/** 三张卡（产出 / 城市 / 信仰）；这一层没内容就空 */
	TArray<FXWPolicyChoice> Choices;
};

/** 玩家在面板上的选择（存在 PlayerController 上） */
struct FXWPolicySelection
{
	/** 0 政体 · 1 宗教体制 · 2 信条 */
	int32 Page = 0;
};

/** 体制面板的内容（玩家介入 E-3b；第 5 步 5b 政令换成体制）：由 `XWPolicyPanel::Build` 按世界现算 */
struct FXWPolicyPanelData
{
	bool bValid = false;
	int32 Page = 0;
	FString Header;
	/** 换体制的规矩（冷却几回合、冷却里加成停掉）；冷却中写还剩几回合 */
	FString PriceLine;
	/** 还没有这种体制时的一句 */
	FString Notice;
	/** 政体页 / 宗教体制页：这一种的全部体制（表序） */
	TArray<FXWPolicyChoice> Regimes;
	/** 信条页（E-3c）：七层 */
	TArray<FXWCreedLayerView> Creeds;

	FString Signature() const;
};

namespace XWPolicyPanel
{
	/** 按世界现算犹格文明的体制面板 */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWPolicySelection& Sel, FXWPolicyPanelData& Out);
	/** 换体制的指令（下令人是王） */
	XW_API FXWCommand MakeRegimeCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Regime);
	/** 顶栏按钮上的字：「体制」/「体制：可选」（有一种还空着、又有能采用的） */
	XW_API FString TopBarText(const FXWWorld& World, FCivilizationHandle Civ);
	/** 选信条的指令（下令人是王，E-3c） */
	XW_API FXWCommand MakeCreedCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Creed);
	/** 顶栏「信条」按钮上的字：有能选的写「信条：可选」 */
	XW_API FString CreedTopBarText(const FXWWorld& World, FCivilizationHandle Civ);
}

DECLARE_DELEGATE_OneParam(FOnXWPolicyIndex, int32);
DECLARE_DELEGATE_TwoParams(FOnXWPolicyCreed, int32 /*Layer 下标*/, int32 /*Choice*/);

/**
 * 体制面板（玩家介入 E-3b；第 5 步 5b 政令换成体制，完整的政体页、宗教体制页在 5g）：全屏压暗、模态，Esc 或「关闭」退出。
 * 页签：政体 / 宗教体制 / 信条。
 * 政体页、宗教体制页：这一种的体制一张一张，现行的标出来，其余能采用的点了换（已有体制时先确认，由 PlayerController 管）。
 * 信条页（E-3c）：本国主神的信条树七层，每层三张，能选的点了选（先确认，选定不能换）。
 */
class XW_API SXWPolicyPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPolicyPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWPolicyPanelData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWPolicyIndex, OnPage)
		SLATE_EVENT(FOnXWPolicyIndex, OnRegime)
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
	FOnXWPolicyIndex OnRegime;
	FOnXWPolicyCreed OnCreed;
	TSharedPtr<SHorizontalBox> TabRow;
	TSharedPtr<SVerticalBox> Body;
	FString BuiltSignature;

	void Rebuild();
};
