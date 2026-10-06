// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FYields;
struct FCivilization;

/**
 * 规则兜底的权重与阈值表 `AIRules.csv`（AI 第 c 步起）：一行一条「类别、键、值」。
 * 类别：研究解锁 · 研究加分 · 产出权重 · 排产区域 · 信条方向 · 阈值（各类的键见表头注释）。阈值、产出权重一行都不能少。
 * 产出权重不只给 AI 用：市民分配、文化扩边挑格也读它（H-20）。
 *
 * 王的方针（AI g5d）：`AI/Directions.csv` 一条方针一行，每条写几项「类别 键 ×系数」或「阈值 键 +数」。
 * 读权重、阈值时传文明进来，就按它定的方针调（系数先乘、加数后加；方针几条一起算）；
 * 不传或没定方针时原样返回表里的值。阈值只有「能被方针调」的几条（`GetDirectionThresholds`）会调，
 * 别的阈值的调用点不传文明。
 */
namespace XWAIRules
{
	/** 某一类里某个键的权重；表里没写返回 Default（「没写的卡算 1 分」这类规则用）。`Civ` 非空时按它的方针调 */
	XWCORE_API float GetWeight(const TCHAR* Kind, FName Key, float Default, const FCivilization* Civ = nullptr);

	/** 阈值（表里必须有，加载时查过）。`Civ` 非空时按它的方针调 */
	XWCORE_API float GetThreshold(const TCHAR* Key, const FCivilization* Civ = nullptr);

	/** 一份产出按「产出权重」折算成一个数（市民分配、文化扩边、城主排产与买地共用，H-20）。`Civ` 非空时按它的方针调 */
	XWCORE_API float WeightedYield(const FYields& Yields, const FCivilization* Civ = nullptr);

	/** 方针的一项调整 */
	struct FDirectionAdjust
	{
		FString Kind;
		FName Key;
		/** true = 乘（×），false = 加（+ / -） */
		bool bMultiply = true;
		float Value = 1.0f;
	};

	/** 一条方针 */
	struct FDirectionDef
	{
		FName Id;
		FString Name;
		/** 给大模型看的说明 */
		FString Note;
		TArray<FDirectionAdjust> Adjusts;
		/** 调整项的原文（「产出权重 食物 ×1.3 | …」），出题时照写 */
		FString AdjustText;
	};

	/** 方针表（按表的顺序） */
	XWCORE_API const TArray<FDirectionDef>& GetDirections();
	XWCORE_API const FDirectionDef* FindDirection(FName Id);

	/** 能被方针调的阈值 */
	XWCORE_API const TArray<FString>& GetDirectionThresholds();

	/** 交战姿态撤不撤（g6a） */
	enum class ETacticRetreat : uint8
	{
		Rule,     // 照规则：打不着又看得见敌人就撤，出征的不撤
		Never,    // 不撤：打不着就往敌人那边走
		Always    // 撤：出征的也撤
	};

	/** 交战的一种姿态（`AI/Tactics.csv`，g6a） */
	struct FTacticDef
	{
		FName Id;
		FString Name;
		/** 给大模型看的说明 */
		FString Note;
		/** 打不打（不打 = 叶子「打」什么都不做） */
		bool bFight = true;
		ETacticRetreat Retreat = ETacticRetreat::Rule;
		/** 只打离本国城中心这么多格以内的敌人；INDEX_NONE = 不限 */
		int32 CityRange = INDEX_NONE;
	};

	/** 姿态表（按表的顺序） */
	XWCORE_API const TArray<FTacticDef>& GetTactics();
	XWCORE_API const FTacticDef* FindTactic(FName Id);
}
