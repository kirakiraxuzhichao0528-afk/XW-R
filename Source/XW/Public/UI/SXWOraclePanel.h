// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;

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
	FPersonHandle Target;
	FItemHandle Item;
	/** 「啸骨枭·154（倒下的怪物）」 */
	FString Title;
	/** 能主持的人（D-6c 让玩家选；第一个是默认） */
	TArray<FPersonHandle> Hosts;
	TArray<FString> HostNames;
	TArray<FXWOracleOption> Options;
};

/** 献祭与神谕面板的内容（玩家介入 D-6b）：由 `XWOraclePanel::Build` 按世界现算 */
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
	/** 顶栏按钮上的字 */
	FString TopBarText;

	FString Signature() const;
};

namespace XWOraclePanel
{
	/** 按世界现算犹格文明的献祭与神谕面板 */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, FXWOraclePanelData& Out);
	/** 顶栏按钮上的字：「神谕：清洗 · 还剩 n 回合」，没牌写「神谕」 */
	XW_API FString TopBarText(const FXWWorld& World, FCivilizationHandle Civ);
}

/**
 * 献祭与神谕面板（玩家介入 D-6b）：全屏压暗、模态，Esc 或「关闭」退出。
 * 左栏神谕、中栏进行中的仪式、右栏能献的（每个祭品一行，仪式按钮写几回合、共花多少、得到什么，合神谕的标出来）。
 * D-6b 只读：按钮全部灰着；D-6c 再接上选主持者、下令、附带奇珍。
 */
class XW_API SXWOraclePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWOraclePanel) {}
		SLATE_ARGUMENT(TFunction<const FXWOraclePanelData*()>, DataGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWOraclePanelData*()> DataGetter;
	FSimpleDelegate OnClose;
	TSharedPtr<SVerticalBox> OracleBox;
	TSharedPtr<SVerticalBox> RunBox;
	TSharedPtr<SVerticalBox> VictimBox;
	FString BuiltSignature;

	void Rebuild();
};
