// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * ⭐⭐ 序列表 —— **全局一套**的那一半
 * ============================================================================
 *
 * 【⭐⭐ 只收「全局一套」，不收「每条途径一套」】
 *
 * ```
 * ⭐ **全局一套**    名额、神性阶梯、维护费、响动     →  ⭐⭐ **本文件**
 * ⚠️ 每条途径一套    称号、三个技能、数值加成         →  ⚠️ 途径表
 *                                                      （`FPathwayDef::Ranks`）
 * ```
 *
 *   ⚠️⚠️ **别把两种粒度混进一张表** —— ⭐ 混了之后「黄衣的圣徒叫什么」
 *      和「圣徒有几个名额」会变成同一个查询，而它们根本不是一回事。
 *
 * 【⚠️ 什么**不在**这里】
 *
 *   ⭐ 伤害公式的参数、伤兵与回城恢复、队伍上限、回合数、
 *      失控与神话形态的乘数 —— ⚠️ 那些是**战斗规则**，在 `FCombatParams`。
 *
 * 【🔗 旧 H-13：数据表外置到 `Data/`】
 *
 *   ⭐ 本文件是**为那次外置准备的形状** —— ⚠️ 到时候搬的是这一个文件。
 * ============================================================================
 */


// ---------------------------------------------------------------------------
// ⭐ 序列
// ---------------------------------------------------------------------------
/**
 * 每个神有且只有一条途径，途径上有 8 个序列。
 * **敌人（外神、旧日、古神、野兽）也在同一把尺子上** ——
 * 这个体系同时是全局的实力刻度。
 *
 */
enum class ESequenceRank : uint8
{
	Mortal = 0,   // 凡人
	Believer,     // 信徒（重做落地 3b；原初阶）
	Priest,       // 司祭
	Bishop,       // 主教（被神注视；世界首次出现时进古典）
	Angel,        // 天使（双翼；进蒸汽）
	QuasiGod,     // 准神（进众神）
	God,          // 神

	Num
};

XWCORE_API const TCHAR* GetSequenceRankName(ESequenceRank Rank);

/**
 * 序列表（重做落地 3b；骨架 BONE.Sequence，`C1-13`）：按序列分档的数只写在 `Content/XW/Data/Sequences.csv`，每档一行，系统只查这些函数。
 */
/** 驻军强度（倒戈的驻军压服） */
XWCORE_API float GetSequenceGarrisonWeight(ESequenceRank Rank);
/** 每回合的金币维护费 */
XWCORE_API float GetSequenceUpkeep(ESequenceRank Rank);
/** 寿命（岁）；不老死返回负数。凡人是中值，浮动另算（`Aging.MortalVariance`） */
XWCORE_API float GetSequenceLifespan(ESequenceRank Rank);
/** 会飞（天使双翼起） */
XWCORE_API bool CanSequenceFly(ESequenceRank Rank);
/** 晋升到这一阶考什么（重做落地 3c-2c：每阶背后的系统） */
enum class ESequencePromoteNeed : uint8
{
	None = 0,   // 不另考
	Faith,      // 有主信的神（信徒）
	Serve,      // 在圣地当专家累计够回合（司祭；回合数见 GetSequencePromoteServeTurns）
	Gazed,      // 被主信的神注视过（主教；从此绑定这位神）
	Wonder,     // 本国有一座本途径的构筑神迹建好了、没有天使绑着，而且就在晋升的这座城（天使，第 6 步 6c）
};
XWCORE_API ESequencePromoteNeed GetSequencePromoteNeed(ESequenceRank Rank);
/** Serve：要侍奉几回合 */
XWCORE_API int32 GetSequencePromoteServeTurns(ESequenceRank Rank);
/** 构筑术式槽几格（凡人 0；主教的神赐槽另算，3c） */
XWCORE_API int32 GetSequenceConstructSlots(ESequenceRank Rank);
XWCORE_API const TCHAR* GetSequenceRankId(ESequenceRank Rank);   // 英文 Id（日语版 T-1a）
/** 世界上有 `Era.EntryCount` 个人升到这一阶就进入的时代（时代 Id；空 = 不开时代；第一版落地 L2d，原时代表 EntryRank） */
XWCORE_API FName GetSequenceOpensEra(ESequenceRank Rank);

/**
 * 人在地图上的移动力：按**有效敏捷**算出 1~5（重做落地 3b 起不再夹进序列范围，用户定），会飞的再加 FlyingBonus。
 * 信条等移动力加成另外加。怪物不走这套。数值在 `Params.csv` 的 PersonMovement 段。
 */
struct FPersonMovementParams
{
	/** 有效敏捷到这几个数，移动力依次升到 2 / 3 / 4 / 5 */
	float AgilityThresholds[4] = { 8.0f, 30.0f, 55.0f, 85.0f };
	/** 会飞再加多少（只算在战斗移动力上；平时一年的路程不加，2.0 落地 B5 用户定） */
	float FlyingBonus = 3.0f;
	/** 平时一年能走的格数（按通行消耗算）：敏捷最低的人走 YearlyBase，有效敏捷每到一个数多 YearlyStep（2.0 落地 B5：一年 4 ~ 20 格） */
	float YearlyBase = 4.0f;
	float YearlyAgilityThresholds[8] = { 8.0f, 20.0f, 30.0f, 42.0f, 55.0f, 70.0f, 85.0f, 95.0f };
	float YearlyStep = 2.0f;
};


// ---------------------------------------------------------------------------
// ⭐ 名额
// ---------------------------------------------------------------------------
/**
 * 名额（重做落地 3b）：每条途径、全世界算，**本阶及以上的人数合计**不超过它（准神 1 · 天使 3 · 主教 9 · 司祭 27；0 = 不限）。
 */
XWCORE_API int32 GetSequenceQuota(ESequenceRank Rank);

/** 该序列是否受名额约束 */
XWCORE_API bool IsSequenceQuotaLimited(ESequenceRank Rank);


// ---------------------------------------------------------------------------
// ⭐⭐ 神性阶梯（2026-09-19 用户定，阶段 1）
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 晋升到某一级所需的**神性**，也是**上一级的持有上限**。
 *
 * > 用户原话：「会有一个阈值就是你是 100 神性晋升初阶，**晋升初阶之前不能超过 100**，
 * >   六个阶段分别是 **100 200 300 400 500 600 的递增**，就是晋升初级要 100 神性，
 * >   **不晋升神性也没法再持有**，然后晋升中级要 300，以此类推」
 *
 * ⚠️⚠️ 那六个数是**增量**不是绝对值 —— ⭐ 用户自己给的校验点是「晋升中级要 300」。
 *
 * 【⭐⭐ 这条阶梯**自己卡在理性容量的分布上**】
 *
 * ```
 * 理性容量实际分布 300~2800、中位 450（PersonTemplate.cpp）
 *
 * 300~1000   权重 95   →  ⭐ 中位 450 的人卡在**中阶**
 * 1000~2000  权重  4   →  圣徒 / 天使
 * 2000~2800  权重  1   →  ⭐⭐ **只有这一档天生够得着准神（2100）**
 * ```
 *
 * ⚠️ 而准神名额正好是 **1** —— ⭐ 不是调出来的，是两张表自己对上的。
 */
XWCORE_API float GetDivinityThreshold(ESequenceRank Rank);   // 序列表 DivinityThreshold（神按准神）

/**
 * ⭐⭐ 这一级的人**最多能持有多少神性** = 晋升到下一级所需的量。
 *
 * ⭐ 一张表两个用途：**装满了才换得起更大的盒子**。
 * ⚠️⚠️ 这只是**阶梯**那一半 —— 真正的上限还要和理性容量取小
 *    （见 `FPerson::GetDivinityCeiling()`）。
 *
 * ⭐ 阶段 4 起它同时是**血上限** —— ⚠️ 「兵力 = 神性」那条映射的直接后果。
 */
/**
 * ⭐⭐ **神这一档的神性上限**（2026-09-20，🔗 旧 H-54）。
 *
 * ⚠️⚠️ 这不是阶梯的一格 —— ⭐ 阶梯是**凡人走上来的那条路**，
 *    它到准神（2100）就到头了。神不是走上来的，是生下来就是的
 *    （外神都是莎布所生，世界观 §3）。
 *
 * ⭐ 取值 = **三柱神档的神性**，也就是现存最高的那位（犹格 9000）——
 *    ⚠️ 取小了会把神的兵力**静默砍掉一截**：
 *       `GetStatsFor` 里 `Troops = Min(持有神性, MaxHealth)`，
 *       ⭐⭐ 而 `MaxHealth` 正是这个函数给的。
 *
 * ⚠️ 逐神的实际神性在 `XWPantheonContent::GetGodDivinity()`，
 *    ⭐ 这里只管**天花板**，别把它当成"每位神都有这么多"。
 */
inline constexpr float GetGodDivinityCeiling() { return 9000.0f; }

/**
 * 凝聚的天花板（第一版落地 L5a-3，序列表 `CondenseCeiling`）：人的神性上限靠凝聚慢慢往上提，提到这里为止，同时不超过他的理性容量。
 * 晋升门槛（`GetDivinityThreshold`）只管晋升，不再兼当上一阶的持有上限
 */
XWCORE_API float GetCondenseCeiling(ESequenceRank Rank);


// ---------------------------------------------------------------------------
// ⭐ 人口维护费（L3-2，2026-09-06 用户定）
// ---------------------------------------------------------------------------
/**
 * ⭐ 各序列每回合的金币维护费（⏳ 占位）。
 *
 * > 「需要用金币维护，**每个人都需要一定的维护费**，**序列越高维护费越高**」
 *
 * ⭐ 这条解掉了「本作没有单位，那单位维护费挂谁身上」那个悬案：
 *    **挂在人身上，因为人就是单位。**
 *
 */




