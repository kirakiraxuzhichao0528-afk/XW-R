// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 序列晋升的可调参数。⏳ 全是占位数值 */
struct FSequenceParams
{
	// --- ⭐⭐ 晋升门槛（2026-09-19 重做，战斗与途径系统阶段 1）-------------
	//
	//   ⭐ 门槛表在 `Entity/SequenceTable.h` 的 `GetDivinityThreshold()`。
	//
	//   ⭐⭐ 一张表两个用途：**晋升门槛 = 上一级的持有上限**，
	//      ⚠️ 于是「装满了才换得起更大的盒子」是结构保证的，不靠两处数字对齐。
	//
	//   阶梯、名额、寿命等已收进序列表 `Sequences.csv`（`XWSequenceTable`）。

	/**
	 * ⭐⭐ 晋升时**消耗掉**本级门槛的多少（⏳ 占位 0.5）。
	 *
	 * > 用户 2026-09-19 定：晋升「**消耗一部分**」神性。
	 *
	 * ⚠️⚠️ 神性 = **当前兵力**（战斗系统照搬率土之滨），
	 *    ⭐ 所以这个数直接决定**刚晋升的人有多虚弱**：
	 *
	 *   ```
	 *   初阶   持有 100 → 扣 50   → 剩 50，上限抬到 300
	 *   中阶   持有 300 → 扣 150  → 剩 150，上限抬到 600
	 *   ```
	 *
	 * ⭐ 调大 → 晋升后的虚弱期更长；⚠️ 调到 1.0 就是"晋升即空壳"（用户否掉了那个）。
	 */
	float PromotionDivinityCostRatio = 0.5f;

	// --- ⭐⭐ 准神的神话生物形态（M6.5，用户定：可切换 + 有代价）------

	/**
	 * ⚠️ 展开神话形态每回合烧掉多少**他自己的理性**（⏳ 占位）。
	 *
	 * ⚠️⚠️ 烧掉的理性**回犹格的池子**，不是凭空消失 ——
	 *    ⭐ 理性守恒没有例外（这条已经栽过一次：神的开局理性曾是凭空写的）。
	 *
	 * ⭐ 于是半神形态是一台**同时烧两样东西**的机器：
	 *    烧响动（全世界一起承担）+ 烧他自己的理性（理性一空就撑不住神性了）。
	 */
	float MythicFormReasonPerTurn = 4.0f;
};

/** 晋升吃安抚物给的四维（ER-6-11g a，数值在 `Params.csv` 的 Promotion 段；规则见资源表 §三） */
struct FPromotionParams
{
	/** 吃一件安抚物给它四维排序的前几项：普通 | 优秀 | 无暇 | 完美 | 传说 | 神话 */
	float TierCoverage[6];
	/** 安抚物各品级凝固的理性：普通 | 优秀 | 无暇 | 完美 | 传说 | 神话（第一版落地 L9c-E1 从 AppeasementRoll.cpp 挪来） */
	float TierStoredReason[6] = { 10.0f, 20.0f, 40.0f, 80.0f, 160.0f, 320.0f };

	/** 首项给多少（原始值，加到人身上时 × 成长） */
	float TierHeadBonus[6];

	/** 其余每项给多少（原始值） */
	float TierOtherBonus[6];

	/** 完美晋升：每件高一档的安抚物让成功率降多少 */
	float OvertierFailPerPiece;

	/** 完美晋升成功：每件高一档的让这次的全部四维加值多乘多少 */
	float OvertierBonusPerPiece;

	/** 高一档的最多几件 */
	int32 OvertierMaxPieces;
};
