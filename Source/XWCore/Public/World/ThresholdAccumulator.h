// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 阈值风险累积器
 * ============================================================================
 *
 * 【一个通用组件，不认识任何具体的游戏概念】
 *
 *   本作里有一类反复出现的东西：
 *
 *       压力持续施加 → 悄悄累积 → 越过阈值 → 一次性爆发 → 归零重来
 *
 *   已知的使用者：
 *
 *       M2.4  个人的**神性压力**    满了 → 失控
 *       M4    全局的**响动**        满了 → 外神降临 / 阿撒托斯翻身
 *       M3    城市的**神性稳定度**  满了 → 设施外泄
 *
 *   它们的数值、来源、后果都不同，但**形状完全一样**。
 *   所以这里只做形状，不掺任何语义 —— 谁往里加、加多少、满了干什么，
 *   都由使用者决定。
 *
 * 【为什么要有自然回落（DecayPerTurn）】
 *   没有回落的累积器只会单调上升，那玩家的干预就毫无意义 ——
 *   「把危险的人流放到边疆」必须真的能让他慢慢平静下来。
 *   回落速度通常远小于累积速度：**攒起来快，消下去慢**。
 *
 * 【分档是给人和 LLM 看的】
 *   裸数值 73.4 对 UI 和 LLM 提示词都没用。
 *   「不安」「危急」这样的档位才能直接进叙事，也才好做面板配色。
 * ============================================================================
 */

/**
 * 累积器的档位。
 *
 * ⚠️ 档位是**从比值算出来的**，不是存储的状态 ——
 *    不存在"数值降下来了但档位没跟着变"这种不一致。
 */
enum class EThresholdBand : uint8
{
	/** 平静：比值 < 0.25 */
	Calm = 0,

	/** 不安：[0.25, 0.6) */
	Uneasy,

	/** 危急：[0.6, 1.0)。⭐ 这一档应当在 UI 上明确警告 */
	Critical,

	/** 已越过阈值：>= 1.0 */
	Over,

	Num
};

XWCORE_API const TCHAR* GetThresholdBandName(EThresholdBand Band);


struct FThresholdAccumulator
{
	/** 当前累积量。不会小于 0 */
	float Value = 0.0f;

	/** 越过它就算触发。必须 > 0 */
	float Threshold = 100.0f;

	/**
	 * 每回合的自然回落。
	 *
	 * ⚠️ 回落在 Tick 里**无条件**执行，压力方要在同一回合把该加的加回来。
	 *    这样"压力消失"不需要任何人显式通知累积器 —— 停止施压即等于开始平静。
	 */
	float DecayPerTurn = 0.0f;

	void Add(float Amount)
	{
		Value = FMath::Max(0.0f, Value + Amount);
	}

	/** 一回合的自然回落 */
	void Tick()
	{
		Value = FMath::Max(0.0f, Value - DecayPerTurn);
	}

	bool IsOver() const { return Value >= Threshold; }

	/**
	 * [0, +∞)。1.0 即达到阈值。
	 * 越过阈值后仍会继续增长 —— 上层可以用超出的幅度决定爆发的烈度。
	 */
	float GetRatio() const
	{
		return Threshold > 0.0f ? Value / Threshold : 0.0f;
	}

	EThresholdBand GetBand() const
	{
		const float Ratio = GetRatio();
		if (Ratio >= 1.0f)  { return EThresholdBand::Over; }
		if (Ratio >= 0.6f)  { return EThresholdBand::Critical; }
		if (Ratio >= 0.25f) { return EThresholdBand::Uneasy; }
		return EThresholdBand::Calm;
	}

	/** 触发后归零。⚠️ 归零的是累积量，阈值与回落速度保持不变 */
	void Reset() { Value = 0.0f; }

	friend FArchive& operator<<(FArchive& Ar, FThresholdAccumulator& A)
	{
		Ar << A.Value;
		Ar << A.Threshold;
		Ar << A.DecayPerTurn;
		return Ar;
	}
};
