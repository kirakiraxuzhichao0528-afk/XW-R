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
	/** 职位那一行、换人的候选：是谁（5l） */
	FPersonHandle Person;
};

/** 教会页的一派（5l） */
struct FXWChurchSectView
{
	FString Title;
	TArray<FString> Lines;
	bool bStrongest = false;
};


/** 奏章页的一本（第一版落地 L3c，最小列表，L9a 重做） */
struct FXWMemorialView
{
	int32 Id = INDEX_NONE;
	FString Title;
	FString Said;
	/** 读过心声才有 */
	FString Inner;
	bool bInnerRead = false;
	/** 只阅不批（表、禀报、请罪）：按钮是「阅」 */
	bool bReadOnly = false;
	bool bCanApprove = false;
	FString ApproveWhy;
};

/** 玩家在面板上的选择（存在 PlayerController 上） */
struct FXWPolicySelection
{
	/** 0 政体 · 1 空（圣训 2026-11-08 删，D2-1）· 2 教会（5l）· 3 奏章（第一版落地 L3c） */
	int32 Page = 0;
	/** 政体页正在给谁换人（5l 手动任命）；空 = 没在换 */
	FPersonHandle ReplaceHolder;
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
	/** 政体页：本国的职位（一级、二级、三级，5l），按钮「换人」 */
	TArray<FXWPolicyChoice> Officers;
	/** 政体页正在换人时：「给 武将 张三 换人」与候选（按钮「任命」） */
	FString ReplaceTitle;
	TArray<FXWPolicyChoice> Candidates;
	/** 教会页（5l）：几行概况、各派 */
	TArray<FString> ChurchLines;
	TArray<FXWChurchSectView> Sects;
	/** 奏章页（L3c）：王手里没批完的，急奏在前 */
	TArray<FXWMemorialView> Memorials;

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
	/** 换人当职位的指令（下令人是王，5l）：New 接过 Old 的职位 */
	XW_API FXWCommand MakeReplaceCommand(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Old, FPersonHandle New);
}

DECLARE_DELEGATE_OneParam(FOnXWPolicyIndex, int32);
/** 奏章页的按钮：第几本 · 0 准（只阅的是阅）/ 1 驳 / 2 留中 / 3 看心声 */
DECLARE_DELEGATE_TwoParams(FOnXWPolicyMemorial, int32 /*Memorials 下标*/, int32 /*Action*/);

