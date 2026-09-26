// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/AppeasementTypes.h"
#include "World/ItemTypes.h"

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

/** 掷点的可调参数。⏳ 全是占位数值 */
struct FAppeasementRollParams
{
	/**
	 * 各品级的相对权重（从普通到神话）。
	 *
	 * ⭐ 用户定：一局里神话级大概两三件。
	 *
	 * ⚠️⚠️ **2026-09-01 重排过一次**。原来的尾部（神话 0.25）量出来是
	 *      2000 次掷 3 件 = 0.15%，而一局的采集次数远远到不了 2000 ——
	 *      按那条曲线，一局能不能出一件神话都难说，比用户要的稀有 20 倍。
	 *
	 *   ⭐ 教训：**稀有度不能只看百分比，要看"一局会掷几次"**。
	 *      0.15% 在一个掷几万次的游戏里很常见，在一个掷一百次的游戏里等于没有。
	 */
	float TierWeights[(int32)EAppeasementTier::Num] =
	{
		100.0f,   // 普通
		60.0f,    // 优秀
		32.0f,    // 无暇
		14.0f,    // 完美
		6.0f,     // 传说
		3.0f      // 神话  —— 约 1.4%，配上富矿的倍率能到 2~3 件/局
	};

	// ⚠️⚠️ 2026-09-22：`BaseEffect` 与 `AffixMultiplier` **删除**。
	//
	//   ⭐ 它们量的是「一件安抚物给多少**理性上限**」，⚠️ 而这项效果
	//      已经不存在了 —— ⭐⭐ 安抚物不能带着了（用户定：只有**做装备**
	//      与**吃掉**两个用法），⏳ 两条都还没做。
	//   ⚠️⚠️ 于是 H-59 那一整本账（「靠天赋够不着天使之王要的容量，
	//      缺口只能靠安抚物补」）**彻底作废** —— ⭐ 不是数值过时，
	//      是那条路本身没了。🔗 新挂起见重构日志。

	// ⚠️⚠️ 2026-09-22：`TierScale` · `BaseStoredReason` · `AffixesPerTier` ·
	//    `DenseStoredReasonMultiplier` **全部删除**。
	//
	//   ⭐ 凝固的理性改成**按品级查表**（表在 `AppeasementRoll.cpp` 的 `Roll`），
	//      ⚠️ 词条掷点整个没了 —— ⭐⭐ 这四个数一个也没人再读。
};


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
	XWCORE_API FItemInstance Roll(FName SourceId, FRandomStream& Stream,
		const FAppeasementRollParams& Params = FAppeasementRollParams());

	/**
	 * 按指定品级造一件（挖宝用：品级由探查判定定，不掷）。
	 * ⚠️ 与 `Roll` 一样，`StoredReason` 还没有从犹格池里扣，调用方必须扣。
	 */
	XWCORE_API FItemInstance MakeAtTier(FName SourceId, EAppeasementTier Tier);

	/**
	 * 只掷品级 —— 面板与测试要单独看分布时用。
	 *
	 *  RarityBoost ⭐ 富矿的倍率：乘在**普通以上**各档的权重上。
	 *                    ⚠️ 不动普通档 —— 富矿不是"必出好货"，
	 *                       只是"好货的概率高得多"。
	 */
	XWCORE_API EAppeasementTier RollTier(FRandomStream& Stream,
		const FAppeasementRollParams& Params, float RarityBoost = 1.0f);
}
