// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/AppeasementTypes.h"
#include "World/ItemTypes.h"
#include "Core/XWParams.h"

struct FRandomStream;

/**
 * ============================================================================
 * 掷一件安抚物（M5.1）
 * ============================================================================
 *
 * 【为什么要"掷"】（2026-09-01 用户定）
 *
 *   安抚物**每一件都不一样** —— 品级 + 词条组合决定效果。
 *   ⚠️ 于是它不能是内容表里的一行，只能是**采集时现掷出来的实例**。
 *
 * 【⚠️ 掷出来的东西必须可复现】
 *   同一个种子、同一串操作，必须掷出同一件东西 ——
 *   否则重放存档会得到不一样的世界，而这条是整个项目的底线。
 *   ⭐ 所以掷点用**传进来的 FRandomStream**，不碰任何全局随机。
 *
 * 【⭐⭐ 掷出来的理性是从犹格池里划走的】
 *
 *   `StoredReason` 不是凭空写上去的数字 —— 调用方**必须**从全局池里
 *   把它扣掉，否则守恒审计当场就会报错。
 *   ⚠️ 所以 Roll 只负责"算出这件东西长什么样"，**不负责扣账**。
 *      扣账在采集流程里做，那里才拿得到池子。
 * ============================================================================
 */

// 第一版落地 L5d（2026-10-25 用户定）：品级不再按时代投，按难度那一行投（`AppeasementTiers.csv`，难度 1 ~ 4；
// 落叶之地 = 难度 + 类型的修正，探索的奖励 = 难度 + 评价修正）；时代表的 AppeasementTierWeights 拿掉了

class FXWWorld;

namespace XWAppeasement
{
	/**
	 * ⭐ 掷一件安抚物。
	 *
	 * @param SourceId  采自哪种资源（进物品的 Id，只用来起名）
	 * @param Stream    ⚠️ 必须传进来 —— 掷点要可复现
	 *
	 * ⚠️ 返回的物品里 `StoredReason` **还没有从犹格池里扣**。
	 *    调用方必须扣，否则守恒立刻就破。
	 */


	/**
	 * 按指定品级造一件（品级已经掷好了）。
	 * ⚠️ 与 `Roll` 一样，`StoredReason` 还没有从犹格池里扣，调用方必须扣。
	 */
	XWCORE_API FItemInstance MakeAtTier(FName SourceId, EAppeasementTier Tier);

	/** 这一档的安抚物凝固多少理性（同 `MakeAtTier` 的表；交易给装备按料估价用，补完 C3e） */
	XWCORE_API float GetTierStoredReason(EAppeasementTier Tier);

	/**
	 * 只掷品级 —— 面板与测试要单独看分布时用。
	 *
	 *  RarityBoost ⭐ 富矿的倍率：乘在**普通以上**各档的权重上。
	 *                    ⚠️ 不动普通档 —— 富矿不是"必出好货"，
	 *                       只是"好货的概率高得多"。
	 */
	/** 按难度那一行的权重掷一档品级（`AppeasementTiers.csv`，Row 1 ~ 4，越界取两头；RarityBoost > 1 递进抬高高档，普通档不变） */
	XWCORE_API EAppeasementTier RollTier(int32 Row, FRandomStream& Stream, float RarityBoost = 1.0f);

	/** 同上，但用给定的 0 ~ 1 的数挑档（场景能固定那一掷：走 `DebugExploreRoll`） */
	XWCORE_API EAppeasementTier PickTier(int32 Row, float Fraction, float RarityBoost = 1.0f);
}
