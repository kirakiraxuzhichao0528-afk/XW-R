// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FYields;
struct FCivilization;

/**
 * 规则兜底的权重与阈值表 `AIRules.csv`（AI 第 c 步起）：一行一条「类别、键、值」。
 * 类别：研究解锁 · 研究加分 · 产出权重 · 排产区域 · 信条方向 · 阈值（各类的键见表头注释）。阈值、产出权重一行都不能少。
 * 产出权重不只给 AI 用：市民分配、文化扩边挑格也读它（旧 H-20）。
 *
 * 国策的倾向（第一版落地 L3d-2；原王的方针 `AI/Directions.csv` 与方略的倾向 `AI/MethodLeans.csv` 并进国策表 `Policies.csv` 的 `Leans` 列）：
 * 每条写几项「类别 键 ×系数」或「阈值 键 +数」。读权重、阈值时传文明进来，就按它立着的国策调（系数先乘、加数后加；几条一起算）；
 * 不传或没立时原样返回表里的值。阈值只有「能被方针调」的几条（`GetDirectionThresholds`）会调，
 * 别的阈值的调用点不传文明。国策表由 `World/Policies` 读，经 `SetPolicySources` 登记到这里（这里不回头调它）。
 */
namespace XWAIRules
{
	/** 某一类里某个键的权重；表里没写返回 Default（「没写的卡算 1 分」这类规则用）。`Civ` 非空时按它的方针调 */
	XWCORE_API float GetWeight(const TCHAR* Kind, FName Key, float Default, const FCivilization* Civ = nullptr);

	/** 某一类里写了的全部键（表序无关，按名排序）；跨表校验用 */
	XWCORE_API void GetKeys(const TCHAR* Kind, TArray<FName>& Out);

	/** 阈值（表里必须有，加载时查过）。`Civ` 非空时按它的方针调 */
	XWCORE_API float GetThreshold(const TCHAR* Key, const FCivilization* Civ = nullptr);

	/** 一份产出按「产出权重」折算成一个数（市民分配、文化扩边、城主排产与买地共用，旧 H-20）。`Civ` 非空时按它的方针调 */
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

	/** 方针（国策里 `Direction = Yes` 的那几条，按表的顺序） */
	XWCORE_API const TArray<FDirectionDef>& GetDirections();
	XWCORE_API const FDirectionDef* FindDirection(FName Id);

	/** 「产出权重 食物 ×1.3 | …」→ 几项调整；不对返回 false 并写原因（国策表读 `Leans` 列用） */
	XWCORE_API bool ParseAdjustList(const FString& Text, TArray<FDirectionAdjust>& Out, FString& OutWhy);

	/** 国策登记（第一版落地 L3d-2）：一个文明立着的国策的倾向、全部方针 */
	using FLeanSource = void (*)(const FCivilization& Civ, TArray<const FDirectionDef*>& Out);
	using FDirectionSource = const TArray<FDirectionDef>& (*)();
	XWCORE_API void SetPolicySources(FLeanSource Leans, FDirectionSource Directions);

	/** 能被方针调的阈值 */
	XWCORE_API const TArray<FString>& GetDirectionThresholds();
}
