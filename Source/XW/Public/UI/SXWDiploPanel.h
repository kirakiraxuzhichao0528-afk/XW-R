// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;
class SHorizontalBox;
struct FSlateBrush;

/** 领袖条上的一个文明（玩家介入 E-4c） */
struct FXWLeaderEntry
{
	FCivilizationHandle Civ;
	FPersonHandle King;
	/** 占位头像上的字（王名的首字，没王用文明名首字）与底色（主神的颜色） */
	FString Initial;
	FLinearColor Color = FLinearColor::Gray;
	/** 边框颜色：和平米白、戒备金、交战朱红 */
	FLinearColor Border = FLinearColor::White;
	/** 悬停：「文明 · 王 · 关系 · 关系值」 */
	FString Tooltip;
	/** 对方有提议等我答复（角上一个点） */
	bool bPending = false;
};

struct FXWLeaderBarData
{
	bool bValid = false;
	TArray<FXWLeaderEntry> Entries;
	FString Signature() const;
};

/** 外交面板上的一个按钮 */
struct FXWDiploAction
{
	ECommandVerb Verb = ECommandVerb::Guard;
	/** 答复类（同意 / 拒绝）的开关 */
	bool bFlag = false;
	FString Label;
	bool bEnabled = false;
	FString Why;
	/** 先确认（三种宣战）：确认框里的话 */
	FString ConfirmText;
};

/** 外交面板的内容（玩家介入 E-4c）：由 `XWDiploPanel::Build` 按世界现算 */
struct FXWDiploPanelData
{
	bool bValid = false;
	FCivilizationHandle Civ;
	FPersonHandle King;
	FString Initial;
	FLinearColor Color = FLinearColor::Gray;
	FLinearColor Border = FLinearColor::White;
	/** 文明名 */
	FString Title;
	/** 「王 · 信的神 · 关系档位 · 停战还剩 n 回合」 */
	FString Subtitle;
	/** 关系值：它对我、我对它，各一行总数 + 明细 */
	TArray<FString> OpinionLines;
	/** 情报层、信仰摩擦、代表团、商路 */
	TArray<FString> InfoLines;
	/** 编年史里和它有关的最近几条 */
	TArray<FString> Recent;
	/** 外交指令按钮（关系不对的不列） */
	TArray<FXWDiploAction> Actions;
	/** 它的议和提议（同意 / 拒绝两个按钮） */
	TArray<FXWDiploAction> PeaceAnswers;
	/** 它的交易提议：清单与我的估价，按钮「看交易」开谈判桌（E-4d） */
	TArray<FString> DealLines;
	TArray<FXWDiploAction> DealAnswers;
	/** 对方的王说的话（PlayerController 按时机挑好填进来，E-4d） */
	FString LeaderLine;

	FString Signature() const;
};

namespace XWDiploPanel
{
	/** Viewer 眼里认识的文明（领袖条） */
	XW_API void BuildLeaderBar(const FXWWorld& World, FCivilizationHandle Viewer, FXWLeaderBarData& Out);
	/** Viewer 对 Target 的外交面板 */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target, FXWDiploPanelData& Out);
	/** 一个按钮对应的指令（下令人是 Viewer 的王） */
	XW_API FXWCommand MakeCommand(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target, const FXWDiploAction& Action);
	/** 面板写成几行（开发命令、诊断用） */
	XW_API FString Describe(const FXWDiploPanelData& Data);
}

/** 头像：拍好的纸娃娃，或占位（底色 + 首字）；外面一圈关系色的边 */
XW_API TSharedRef<SWidget> XWMakePortrait(float Size, FPersonHandle King, const FString& Initial, const FLinearColor& Color, const FLinearColor& Border,
	TFunction<const FSlateBrush*(FPersonHandle)> PortraitGetter, bool bPending = false);

DECLARE_DELEGATE_OneParam(FOnXWLeaderClick, FCivilizationHandle);

/** 领袖条（玩家介入 E-4c）：右上角、顶栏下面横排，认识的文明一个头像；点了开外交面板 */
class XW_API SXWLeaderBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWLeaderBar) {}
		SLATE_ARGUMENT(TFunction<const FXWLeaderBarData*()>, DataGetter)
		SLATE_ARGUMENT(TFunction<const FSlateBrush*(FPersonHandle)>, PortraitGetter)
		SLATE_EVENT(FOnXWLeaderClick, OnClick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TFunction<const FXWLeaderBarData*()> DataGetter;
	TFunction<const FSlateBrush*(FPersonHandle)> PortraitGetter;
	FOnXWLeaderClick OnClick;
	TSharedPtr<SHorizontalBox> Row;
	FString BuiltSignature;
	void Rebuild();
};

DECLARE_DELEGATE_OneParam(FOnXWDiploIndex, int32);

/**
 * 外交面板（玩家介入 E-4c）：全屏压暗、模态，Esc 或「关闭」退出。
 * 左：大头像、文明、王、关系；关系值明细、情报；最近的事。右：外交指令按钮（做不了的灰着写原因，宣战先确认）、它的议和提议、它的交易提议（清单 + 估价 + 同意 / 拒绝）。
 * 按钮下标：0.. 外交指令，100.. 议和答复，200.. 交易答复
 */
class XW_API SXWDiploPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWDiploPanel) {}
		SLATE_ARGUMENT(TFunction<const FXWDiploPanelData*()>, DataGetter)
		SLATE_ARGUMENT(TFunction<const FSlateBrush*(FPersonHandle)>, PortraitGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWDiploIndex, OnAction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWDiploPanelData*()> DataGetter;
	TFunction<const FSlateBrush*(FPersonHandle)> PortraitGetter;
	FSimpleDelegate OnClose;
	FOnXWDiploIndex OnAction;
	TSharedPtr<SVerticalBox> Left;
	TSharedPtr<SVerticalBox> Right;
	FString BuiltSignature;
	void Rebuild();
};
