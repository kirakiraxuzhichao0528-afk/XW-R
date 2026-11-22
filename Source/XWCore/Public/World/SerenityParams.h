// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ⭐ 安宁度的可调参数。
 *
 * `bEffectsEnabled` 在 `Params.csv` 里打开（玩家介入 B-a，全部文明）；
 * 关着时安宁度照算、读数照打，但不影响任何产出与增长。
 */
struct FSerenityParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Serenity 段（ER-6-10D D-6），这里只有字段与说明

	/** 打开后七档的奖惩才真的生效 —— 见上 */
	bool bEffectsEnabled;



	// --- 民心（重做落地 1e-1，2026-10-18 用户定）：每个市民的心气 0~100，城的民心是平均 ---
	float MoraleBase = 50.0f;
	/** 对本国认同的权重与支点：+ 权重 ×（认同 − 支点） */
	float MoraleIdentity = 0.3f;
	float MoraleIdentityPivot = 50.0f;
	/** 对王、对本城城主忠诚的权重与支点 */
	float MoraleLoyaltyKing = 0.2f;
	float MoraleLoyaltyGovernor = 0.2f;
	float MoraleLoyaltyPivot = 30.0f;
	/** 心境：+ 喜悦 × 这个，− 悲痛 / 愤怒 / 恐惧 / 绝望 × 各自的 */
	float MoraleJoy = 0.5f;
	float MoraleGrief = 0.3f;
	float MoraleAnger = 0.3f;
	float MoraleTerror = 0.3f;
	float MoraleDespair = 0.5f;
	/** 设施来源改成每年给市民的喜悦（用户定乙）：每人 + 这个数 × 份额，份额 = 建筑等来源合计 ÷ ⌈人口 ÷ 2⌉（奇珍不在份额里，按人另算，见 TickYear） */
	float JoyPerAmenityShare = 10.0f;
};
