// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SGridPanel;

/** 星位图上的一个节点（玩家介入 A-9b） */
struct FXWStarNode
{
	FName Id;
	int32 Tree = 0;
	/** 第几列：最长前置链的长度（根 = 0） */
	int32 Depth = 0;
	FString Title;
	/** 研完 / 在研 / 排着 / 能研 / 锁着 */
	FString State;
	TArray<FString> Lines;
	bool bEnabled = false;
	FString Button;
	/** 0 研完 · 1 在研 · 2 排着 · 3 能研 · 4 锁着（上色用） */
	int32 Look = 4;
};

struct FXWStarChartData
{
	bool bValid = false;
	FString Header;
	TArray<FXWStarNode> Nodes;
	int32 MaxDepth = 0;

	FString Signature() const;
};

namespace XWStarChart
{
	/** 按世界现算这个文明的星位图（三棵树 × 列） */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, FXWStarChartData& Out);
	/** 一个节点解锁了什么（中文名，用「、」连起来；研究完成的布告也用） */
	XW_API FString DescribeUnlocks(const FXWWorld& World, FName NodeId);
}

DECLARE_DELEGATE_OneParam(FOnXWStarPick, FName /*NodeId*/);

/**
 * 星位图（玩家介入 A-9b）：全屏，三行（知识 / 社会 / 非凡）× 列（最长前置链），每个节点一张卡：
 * 名字、状态、造价 / 已投 / 回合、缺的前置、解锁、尤里卡进度；按钮「研究这个」或「排进路线」（锁着的：前置按先后排进各树队列）。
 */
class XW_API SXWStarChart : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWStarChart) {}
		SLATE_ARGUMENT(TFunction<const FXWStarChartData*()>, DataGetter)
		SLATE_EVENT(FOnXWStarPick, OnPick)
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWStarChartData*()> DataGetter;
	FOnXWStarPick OnPick;
	FSimpleDelegate OnClose;
	TSharedPtr<SGridPanel> Grid;
	FString BuiltSignature;

	void Rebuild();
};
