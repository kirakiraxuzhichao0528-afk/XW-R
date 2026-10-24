// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Progress/ProgressTypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;

/** 顶栏要显示的东西（玩家介入 A-9a）：由 `XWTopBar::Build` 按世界现算 */
struct FXWTopBarData
{
	bool bValid = false;
	/** 回合 · 时代 */
	FString TurnEra;
	/** 国库与每回合：金币、信仰、神性；每回合科技、文化 */
	FString Treasury;
	/** 三棵树各自在研什么、还要几回合（没在研写「没在研究」） */
	FString Research[(int32)EProgressTree::Num];
	/** 资源：奇珍几种、战略资源各存多少（只显示数） */
	FString Resources;
	/** 「神谕」按钮上的字（玩家介入 D-6b） */
	FString Oracle;
	/** 「政令」按钮上的字（玩家介入 E-3b）：可免费换 / 有空槽时写出来 */
	FString Policy;
	/** 「信条」按钮上的字（玩家介入 E-3c）：有能选的写「信条：可选」 */
	FString Method;
	/** 主角的精力：四类各剩几点、劳累（第一版落地 L3a-1） */
	FString Energy;
	/** 透支开关现在开没开 */
	bool bAllowOverdraft = false;
	/** 名分、本国人心里的王（恩 / 威 / 恨的平均）、传颂点数（L3a-2、L3a-3） */
	FString Prestige;
	/** 「传颂王」现在能不能点、不能的原因 */
	bool bCanAcclaimKing = false;
	FString AcclaimReason;
};

namespace XWTopBar
{
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, FXWTopBarData& Out);
}

DECLARE_DELEGATE_OneParam(FOnXWOpenStarChart, int32 /*Tree：Num = 不指定*/);

/**
 * 顶栏（玩家介入 A-9a）：屏幕顶上横一条。
 *
 * | 段 | 内容 |
 * | --- | --- |
 * | 左 | 回合 · 时代 |
 * | 中 | 国库与每回合；三棵树在研什么（点了开星位图那棵树） |
 * | 中下 | 主角的精力与劳累、「透支」开关；名分、恩 / 威 / 恨、传颂点数、「传颂王」（第一版落地 L3a，最小读数，界面在 L9a 重做） |
 * | 右 | 奇珍几种、战略资源存量；「政令」「信条」按钮（开政令面板的神令页 / 信条页，E-3b / E-3c）；「神谕」按钮（开献祭与神谕面板，D-6b）；「星位图」按钮 |
 */
class XW_API SXWTopBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTopBar) {}
		SLATE_ARGUMENT(TFunction<const FXWTopBarData*()>, DataGetter)
		SLATE_EVENT(FOnXWOpenStarChart, OnOpenStarChart)
		SLATE_EVENT(FSimpleDelegate, OnOpenOracle)
		SLATE_EVENT(FSimpleDelegate, OnOpenPolicy)
		SLATE_EVENT(FSimpleDelegate, OnOpenMethod)
		/** 「透支」开关（L3a-1） */
		SLATE_EVENT(FSimpleDelegate, OnToggleOverdraft)
		/** 「传颂王」（L3a-3） */
		SLATE_EVENT(FSimpleDelegate, OnAcclaimKing)
		/** 「报纸」按钮（E-10）：打开最新一期 */
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TFunction<const FXWTopBarData*()> DataGetter;
	FOnXWOpenStarChart OnOpenStarChart;
	FSimpleDelegate OnOpenOracle;
	FSimpleDelegate OnOpenPolicy;
	FSimpleDelegate OnOpenMethod;
	FSimpleDelegate OnToggleOverdraft;
	FSimpleDelegate OnAcclaimKing;
};
