// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityHandles.h"
#include "World/Diplomacy.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;
class SVerticalBox;
struct FSlateBrush;

/** 谈判桌的状态（玩家介入 E-4d，存在 PlayerController 上）：桌上放了什么、对方说的话 */
struct FXWDealTableState
{
	FCivilizationHandle Partner;
	/** 索要：只有「我们要」 */
	bool bDemand = false;
	/** 看别国提来的那份（只读：同意 / 拒绝 / 改一改再提） */
	bool bIncoming = false;
	/** 我们给 / 我们要 */
	TArray<FDealItem> Gives;
	TArray<FDealItem> Wants;
	/** 对方的王说的话 */
	FString LeaderLine;
	/** 一句说明（还价改了什么、提议被拒） */
	FString Note;
};

/** 桌上或能放的一行 */
struct FXWDealRow
{
	FString Label;
	/** 能放的那一行：点一下加多少（「+10」「+1 份」），桌上的那一行空 */
	FString Step;
};

/** 谈判桌的内容（玩家介入 E-4d）：由 `XWDealTable::Build` 按世界与状态现算 */
struct FXWDealTableData
{
	bool bValid = false;
	bool bDemand = false;
	bool bIncoming = false;
	FString Title;
	FString MyName;
	FString TheirName;
	FPersonHandle MyKing;
	FPersonHandle TheirKing;
	FString MyInitial;
	FString TheirInitial;
	FLinearColor MyColor = FLinearColor::Gray;
	FLinearColor TheirColor = FLinearColor::Gray;
	FLinearColor TheirBorder = FLinearColor::White;
	FString LeaderLine;
	FString Note;
	/** 对方的态度：会接受 / 还差一些 / 差很多 / 不会答应；别国提来的那份写我方估价 */
	FString Attitude;
	TArray<FXWDealRow> GiveRows;
	TArray<FXWDealRow> WantRows;
	TArray<FXWDealRow> GivePool;
	TArray<FXWDealRow> WantPool;
	bool bCanSubmit = false;
	FString SubmitWhy;

	FString Signature() const;
};

namespace XWDealTable
{
	/** 一方能拿出来的东西（观察层的交易部件）：bMine = 我们给 */
	XW_API void GetPool(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Partner, bool bMine, TArray<FDealItem>& Out);
	/** 从能放的里加一份（金币 +10、每回合金币 +1、资源 +1 份，别的放一次），放不下返回 false */
	XW_API bool AddFromPool(const FXWWorld& World, FCivilizationHandle Viewer, FXWDealTableState& State, bool bMine, int32 PoolIndex);
	/** 拿下桌上的一项 */
	XW_API void RemoveAt(FXWDealTableState& State, bool bMine, int32 Index);
	/** 把别国提来的那份载进来（只读看）；没有返回 false */
	XW_API bool LoadIncoming(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Partner, FXWDealTableState& State);
	/** 改一改再提：别国那份翻成我方提议（它给的放进我们要、它要的放进我们给） */
	XW_API void Reverse(FXWDealTableState& State);
	/** 交易结果写成人话 */
	XW_API FString DealWhy(EDealResult Result);
	/** 对方的态度（粗略，不给数字） */
	XW_API FString Attitude(const FXWWorld& World, FCivilizationHandle Viewer, const FXWDealTableState& State, bool* OutCanSubmit = nullptr, FString* OutWhy = nullptr);
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Viewer, const FXWDealTableState& State, FXWDealTableData& Out);
	/** 写成几行（开发命令、诊断用） */
	XW_API FString Describe(const FXWDealTableData& Data);
}

/** 谈判桌上的操作：0 加给 · 1 加要 · 2 拿下给 · 3 拿下要 · 10 提交 · 11 让这一交易更公平 · 12 清空 · 20 同意 · 21 拒绝 · 22 改一改再提 */
DECLARE_DELEGATE_TwoParams(FOnXWDealAction, int32 /*Code*/, int32 /*Index*/);

/**
 * 谈判桌（玩家介入 E-4d）：全屏压暗、模态，Esc 或「关闭」退出。头上两边头像（对方头像下面是他说的话），
 * 中间对方的态度；左栏「我们给」、右栏「我们要」，各列桌上的项（点了拿下）和能放的（点了加）；底下提交 / 让这一交易更公平 / 清空，
 * 看别国提来的那份时是同意 / 拒绝 / 改一改再提
 */
class XW_API SXWDealTable : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWDealTable) {}
		SLATE_ARGUMENT(TFunction<const FXWDealTableData*()>, DataGetter)
		SLATE_ARGUMENT(TFunction<const FSlateBrush*(FPersonHandle)>, PortraitGetter)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWDealAction, OnAction)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TFunction<const FXWDealTableData*()> DataGetter;
	TFunction<const FSlateBrush*(FPersonHandle)> PortraitGetter;
	FSimpleDelegate OnClose;
	FOnXWDealAction OnAction;
	TSharedPtr<SVerticalBox> Body;
	FString BuiltSignature;
	void Rebuild();
};
