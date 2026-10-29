// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Progress/ProgressTypes.h"
#include "World/Authority.h"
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

	// --- 分开的读数（地图美术重做 R-9：顶栏照界面原型重排，回合块、精力菱形格、名分条各要单独的数） ---
	int32 Turn = 0;
	/** 第一行：有年号写年号，没有写时代；第二行：时代 · 回合 */
	FString EraTitle;
	FString EraSub;
	/** 悬停时代：「下一个时代：古典 · 还差 2 人升到司祭（1 / 3）」；已是最后一个时代写空（L9a-2，补完 C8） */
	FString EraNext;
	int32 EnergyLeft[(int32)EEnergyKind::Num] = {};
	int32 EnergyMax[(int32)EEnergyKind::Num] = {};
	/** 「劳累 12（疲惫）」；没劳累写空 */
	FString StrainText;
	float Legitimacy = 0.0f;
	int32 Grace = 0;
	int32 Dread = 0;
	int32 Hate = 0;
	int32 AcclaimPoints = 0;
	float Gold = 0.0f;
	float GoldPerTurn = 0.0f;
	float Faith = 0.0f;
	float FaithPerTurn = 0.0f;
	float Divinity = 0.0f;
	float DivinityPerTurn = 0.0f;
	bool bHasPrivy = false;
	float Privy = 0.0f;
	/** 国库下面一行：科技、文化每回合，奇珍几种、战略资源 */
	FString SubLine;
	/** 待批的奏章几本、其中急奏几本（右侧朝政入口的角标、结束回合上的提醒） */
	int32 MemorialsPending = 0;
	int32 MemorialsUrgent = 0;
};

namespace XWTopBar
{
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, FXWTopBarData& Out);
}

DECLARE_DELEGATE_OneParam(FOnXWOpenStarChart, int32 /*Tree：Num = 不指定*/);

/**
 * 顶栏（玩家介入 A-9a）：屏幕顶上横一条。
 *
 * 2026-10-25 地图美术重做 R-9 照界面原型（RawAssets/UIProto/index.html）重排，高 66 px：
 *
 * | 段 | 内容 |
 * | --- | --- |
 * | 回合块 | 猩红斜切 + 斜纹，大号回合数 |
 * | 时代 | 年号（没有写时代）· 第二行时代与回合 |
 * | 精力 | 四类各「内政 2/3」+ 菱形格、劳累档、「透支」开关（L3a-1） |
 * | 名分 | 名分条、恩 / 威 / 恨、传颂点数、「传颂王」（L3a-2、L3a-3） |
 * | 研究 | 三棵树在研什么，竖着三行（点了开星位图那棵树） |
 * | 国库 | 金币、信仰、神性带每回合，内帑；下一行科技文化、奇珍、战略资源 |
 *
 * 原来右边的政令 / 圣训 / 神谕 / 星位图按钮挪进右侧朝政入口（SXWCourtNav）。
 */
class XW_API SXWTopBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTopBar) {}
		SLATE_ARGUMENT(TFunction<const FXWTopBarData*()>, DataGetter)
		SLATE_EVENT(FOnXWOpenStarChart, OnOpenStarChart)
		/** 「透支」开关（L3a-1） */
		SLATE_EVENT(FSimpleDelegate, OnToggleOverdraft)
		/** 「传颂王」（L3a-3） */
		SLATE_EVENT(FSimpleDelegate, OnAcclaimKing)
		/** 「报纸」按钮（E-10）：打开最新一期 */
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> ResearchLine(int32 Tree);
	TFunction<const FXWTopBarData*()> DataGetter;
	FOnXWOpenStarChart OnOpenStarChart;
	FSimpleDelegate OnToggleOverdraft;
	FSimpleDelegate OnAcclaimKing;
};
