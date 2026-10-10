// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;
struct FXWCommand;

/** 一个仪式按钮（玩家介入 D-6b） */
struct FXWOracleOption
{
	FName Ritual;
	/** 祈愿的加成（0 产出 · 1 增长 · 2 安宁）；别的仪式 INDEX_NONE */
	int32 Slot = INDEX_NONE;
	FCityHandle TargetCity;
	/** 「血饲」「祈愿·产出」「供奉」 */
	FString Label;
	/** 「3 回合 · 共 30 神性 · 回国库 70」 */
	FString Detail;
	/** 做完能推进手上的神谕 */
	bool bOracle = false;
	bool bEnabled = false;
	/** 灰着的原因 */
	FString Why;
};

/** 能献的一行：一个祭品（倒下的人或怪物 / 本国的人）或一件供品 */
struct FXWOracleVictim
{
	/** 认这一行的键（选主持者记在它上面） */
	FString Key;
	FPersonHandle Target;
	FItemHandle Item;
	/** 本国的人（下令前要确认）；是主角、是王（确认框里多说一句） */
	bool bOwnPerson = false;
	bool bProtagonist = false;
	bool bKing = false;
	/** 现在选的主持者（`Hosts` 的下标，D-6c） */
	int32 HostIndex = 0;
	/** 「啸骨枭·154（倒下的怪物）」 */
	FString Title;
	/** 能主持的人（D-6c 让玩家选；第一个是默认） */
	TArray<FPersonHandle> Hosts;
	TArray<FString> HostNames;
	TArray<FXWOracleOption> Options;
};

/** 库里的一种奇珍（附带用，D-6c） */
struct FXWOracleLuxury
{
	FName Id;
	FString Name;
	int32 Count = 0;
	bool bChecked = false;
	/** 勾满了，没勾的灰掉 */
	bool bEnabled = true;
};

/** 玩家在面板上的选择（存在 PlayerController 上，算面板时传进来） */
struct FXWOracleSelection
{
	/** 行的键 → 选的主持者 */
	TMap<FString, FPersonHandle> Hosts;
	/** 勾了的奇珍 */
	TArray<FName> Luxuries;
};

/** 献祭与神谕面板的内容（玩家介入 D-6b / D-6c）：由 `XWOraclePanel::Build` 按世界现算 */
struct FXWOraclePanelData
{
	bool bValid = false;
	FString Header;
	/** 左栏：手上的神谕 */
	TArray<FString> OracleLines;
	/** 中栏：进行中的仪式 */
	TArray<FString> RunLines;
	/** 右栏顶上的一句（还不能献祭的原因、没有能献的） */
	FString Notice;
	TArray<FXWOracleVictim> Victims;
	/** 库里的奇珍（附带用） */
	TArray<FXWOracleLuxury> Luxuries;
	/** 顶栏按钮上的字 */
	FString TopBarText;

	FString Signature() const;
};

namespace XWOraclePanel
{
	/** 按世界现算犹格文明的献祭与神谕面板；Sel = 玩家选的主持者和勾的奇珍 */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWOracleSelection& Sel, FXWOraclePanelData& Out);
	/** 按面板上的一行、一个按钮拼出献祭令（下令人按权限取；带上勾的奇珍） */
	XW_API FXWCommand MakeCommand(const FXWWorld& World, const FXWOracleVictim& Victim, const FXWOracleOption& Option, const TArray<FName>& Luxuries);
	/** 顶栏按钮上的字：「神谕：清洗 · 还剩 n 回合」，没牌写「神谕」 */
	XW_API FString TopBarText(const FXWWorld& World, FCivilizationHandle Civ);
}

/**
 * 献祭与神谕面板（玩家介入 D-6b）：全屏压暗、模态，Esc 或「关闭」退出。
 * 左栏神谕、中栏进行中的仪式、右栏能献的（每个祭品一行，仪式按钮写几回合、共花多少、得到什么，合神谕的标出来）。
 * D-6c：每行一排主持者按钮（选中的高亮）；能下的仪式按钮亮着，点了下令（本国的人先确认，由 PlayerController 管）；底下一排奇珍勾选。
 */
DECLARE_DELEGATE_TwoParams(FOnXWOracleHost, FString /*Key*/, int32 /*HostIndex*/);
DECLARE_DELEGATE_OneParam(FOnXWOracleLuxury, FName);
DECLARE_DELEGATE_TwoParams(FOnXWOracleIssue, int32 /*Victim*/, int32 /*Option*/);
class XW_API SXWOraclePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWOraclePanel) {}
		SLATE_ARGUMENT(TFunction<const FXWOraclePanelData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWOracleHost, OnHost)
		SLATE_EVENT(FOnXWOracleLuxury, OnLuxury)
		SLATE_EVENT(FOnXWOracleIssue, OnIssue)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWOraclePanelData*()> DataGetter;
	FSimpleDelegate OnClose;
	FOnXWOracleHost OnHost;
	FOnXWOracleLuxury OnLuxury;
	FOnXWOracleIssue OnIssue;
	TSharedPtr<SVerticalBox> LuxuryBox;
	TSharedPtr<SVerticalBox> OracleBox;
	TSharedPtr<SVerticalBox> RunBox;
	TSharedPtr<SVerticalBox> VictimBox;
	FString BuiltSignature;

	void Rebuild();
};
