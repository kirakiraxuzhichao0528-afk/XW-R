// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Progress/ProgressTypes.h"

class FXWWorld;
struct FCivilizationProgress;
class FProgressTreeSet;

/**
 * ============================================================================
 * 尤里卡 / 鼓舞的判定（设计文档 L4-1）
 * ============================================================================
 *
 * 【它做两件事，第二件更重要】
 *
 *   1. 判定条件达成没有 → 该节点花费打折
 *   2. ⭐⭐ **把「这个文明最近想干什么」变成可读的一句话** →
 *      喂给 LLM 当作行为动机
 *
 *       「这个文明想解锁『货币』，而尤里卡条件是『建立 1 条贸易路线』
 *         → 所以它最近会去找人建商路」
 *
 *   ⚠️ 第二件事就是条件必须是**结构化数据而不是 lambda** 的全部理由。
 *      lambda 能判定，但翻译不成话。
 *
 * 【⏳ 有些条件现在还判不了】
 *   改良地块（M5.2）、贸易路线（M5.3）、献祭（M11）——
 *   相关系统还不存在。这些条件**先写进表但恒为未达成**，
 *   与相邻加成里"尚无内容支撑的规则"同一套处理。
 *
 *   ⭐ 数据驱动的好处：系统补齐时不用回头改节点表。
 * ============================================================================
 */

/** 某个尤里卡条件当前的进度 —— ⭐ 给 UI 与 LLM 用 */
struct FBoostProgress
{
	/** 现在达成了多少 */
	int32 Current = 0;

	/** 要多少 */
	int32 Required = 1;

	/** ⏳ 这个条件当前判得了吗 */
	bool bImplemented = true;

	bool IsAchieved() const { return bImplemented && Current >= Required; }

	float GetRatio() const
	{
		return Required > 0 ? FMath::Clamp((float)Current / (float)Required, 0.0f, 1.0f) : 0.0f;
	}
};


namespace XWBoost
{
	/**
	 * ⏳ 这类条件当前有没有系统支撑。
	 * false 的恒为未达成，且面板上应当标注 —— 免得玩家以为是自己没做到。
	 */
	XWCORE_API bool IsConditionImplemented(EBoostConditionType Type);

	/** 量一量某个条件现在到哪了 */
	XWCORE_API FBoostProgress Evaluate(const FBoostTrigger& Trigger,
		FCivilizationHandle Civ, const FXWWorld& World,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 扫一遍所有还没达成的尤里卡，把达成的记下来。
	 *
	 * @return 本回合新达成的节点 id
	 */
	XWCORE_API void DetectAchieved(FCivilizationHandle Civ, const FXWWorld& World,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		TArray<FName>& OutNewlyAchieved);

	/**
	 * ⭐⭐ 这个文明**最近想干什么** —— 给 LLM 的行为提示。
	 *
	 * 取三棵树当前研究项里**还没达成**的尤里卡条件，翻译成人话。
	 * ⚠️ 只取还没达成的：已经做到的事不构成"想干什么"。
	 */
	XWCORE_API void DescribeCurrentMotivations(FCivilizationHandle Civ,
		const FXWWorld& World, const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, TArray<FString>& OutMotivations);
}
