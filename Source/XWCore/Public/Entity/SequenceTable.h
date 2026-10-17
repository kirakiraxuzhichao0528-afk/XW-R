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
	Mortal = 0,        // 凡人
	LowExtraordinary,  // 初阶非凡者  ┐
	MidExtraordinary,  // 中阶非凡者  ├ 无名额限制，有人口就行
	HighExtraordinary, // 高阶非凡者  ┘
	Saint,             // 圣徒        —— 4 位
	Angel,             // 天使        —— 2 位
	QuasiGod,         // 准神    —— 1 位
	God,               // 神

	Num
};

XWCORE_API const TCHAR* GetSequenceRankName(ESequenceRank Rank);

/**
 * 序列表的数据部分（`Params.csv` 的 Sequence 段）。`C1-13`：按序列分档的数只写在这里，系统查表；
 * 第 3 步（时代与序列）把守信、装备上限等也搬进来。数组按 凡人 · 初阶 · 中阶 · 高阶 · 圣徒 · 天使 · 准神（神按准神）
 */
struct FSequenceTableParams
{
	/** 驻军强度（重做落地 1e-2c：倒戈的驻军压服） */
	float GarrisonWeight[7];
};

/** 这一序列的驻军强度 */
XWCORE_API float GetSequenceGarrisonWeight(ESequenceRank Rank);
XWCORE_API const TCHAR* GetSequenceRankId(ESequenceRank Rank);   // 英文 Id（日语版 T-1a）

/**
 * 人在地图上的移动力（2026-10-03 用户定）：先按**有效敏捷**算出 1~5，再夹进这个序列的范围；
 * 会飞的（天使及以上）再加 FlyingBonus。准神、神先照天使算。信条等移动力加成另外加。怪物不走这套。
 * 数值在 `Params.csv` 的 PersonMovement 段。
 */
struct FPersonMovementParams
{
	/** 有效敏捷到这几个数，移动力依次升到 2 / 3 / 4 / 5 */
	float AgilityThresholds[4] = { 8.0f, 30.0f, 55.0f, 85.0f };
	/** 各序列的范围：凡人 · 初阶 · 中阶 · 高阶 · 圣徒 · 天使 */
	float RankMin[6] = { 1.0f, 2.0f, 2.0f, 3.0f, 4.0f, 5.0f };
	float RankMax[6] = { 2.0f, 3.0f, 4.0f, 4.0f, 5.0f, 5.0f };
	/** 会飞再加多少 */
	float FlyingBonus = 3.0f;
};


// ---------------------------------------------------------------------------
// ⭐ 名额
// ---------------------------------------------------------------------------
/**
 * 各序列的名额上限。0 表示不限。
 * ⚠️ 名额是**每条途径**的，而途径与神、与文明都是一对一。
 */
inline constexpr int32 GetSequenceQuota(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::Saint:     return 4;
	case ESequenceRank::Angel:     return 2;
	case ESequenceRank::QuasiGod: return 1;
	default:                       return 0;   // 不限
	}
}

/** 该序列是否受名额约束 */
inline constexpr bool IsSequenceQuotaLimited(ESequenceRank Rank)
{
	return GetSequenceQuota(Rank) > 0;
}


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
inline constexpr float GetDivinityThreshold(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::Mortal:            return    0.0f;   // ⚠️ 生下来就是，无门槛
	case ESequenceRank::LowExtraordinary:  return  100.0f;
	case ESequenceRank::MidExtraordinary:  return  300.0f;
	case ESequenceRank::HighExtraordinary: return  600.0f;
	case ESequenceRank::Saint:             return 1000.0f;
	case ESequenceRank::Angel:             return 1500.0f;
	case ESequenceRank::QuasiGod:         return 2100.0f;
	default:                               return 2100.0f;   // ⚠️ God：不由此路晋升
	}
}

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

inline constexpr float GetDivinityCeilingForRank(ESequenceRank Rank)
{
	// ⭐⭐ 神单独一档 —— ⚠️ 原先它走 `Rank >= QuasiGod` 短路，
	//    和准神一样封在 **2100**：⭐ 一位神性 6300 的旧日
	//    上场时兵力会被砍到 2100，**而且不报错**。🔗 旧 H-54
	if (Rank >= ESequenceRank::God) { return GetGodDivinityCeiling(); }

	return Rank >= ESequenceRank::QuasiGod
		? GetDivinityThreshold(ESequenceRank::QuasiGod)
		: GetDivinityThreshold((ESequenceRank)((int32)Rank + 1));
}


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
inline constexpr float GetSequenceUpkeep(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::Mortal:            return  0.1f;   // ⭐ 很便宜，但人多了也是钱
	case ESequenceRank::LowExtraordinary:  return  0.5f;
	case ESequenceRank::MidExtraordinary:  return  1.5f;
	case ESequenceRank::HighExtraordinary: return  4.0f;
	case ESequenceRank::Saint:             return 10.0f;
	case ESequenceRank::Angel:             return 25.0f;
	case ESequenceRank::QuasiGod:         return 60.0f;   // ⚠️ 养一个抵六百个凡人
	default:                               return  0.0f;   // ⚠️ 神不收钱 —— 它不是这个文明的人
	}
}


// ---------------------------------------------------------------------------
// ⭐⭐ 打架产生的响动（M7.3，用户定：分档很陡）
// ---------------------------------------------------------------------------
/**
 * ⭐ 一个参战者打一场仗灌多少响动（⏳ 占位）。
 *
 * > 「**圣徒以下微乎其微**，圣徒和天使、准神产生的**也不多**，
 * >   但是**神话形态会比较多**」
 *
 * ⭐⭐ 于是响动第一次有了「**谁在打**」的分辨率 ——
 *    ⚠️ 凡人互砍吵不醒任何东西，⭐ 而一个展开神话形态的准神会。
 *
 */
inline constexpr float GetSequenceClamor(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::Mortal:            return 0.05f;   // ┐
	case ESequenceRank::LowExtraordinary:  return 0.05f;   // ├ ⭐「圣徒以下**微乎其微**」
	case ESequenceRank::MidExtraordinary:  return 0.05f;   // │
	case ESequenceRank::HighExtraordinary: return 0.05f;   // ┘
	case ESequenceRank::Saint:             return 0.5f;    // ┐
	case ESequenceRank::Angel:             return 1.0f;    // ├ ⭐「也不多」
	case ESequenceRank::QuasiGod:         return 2.0f;    // ┘
	default:                               return 4.0f;    // ⏳ 神 —— 用户没提，我拟
	}
}

/**
 * ⭐⭐ 展开**神话形态**的人打一场灌多少（⏳ 占位）。
 *
 * ⚠️ 它**盖过**序列那一档，不是叠加 —— ⭐ 展开形态的那一下才是响的源头。
 * ⚠️ 比准神本体高一个量级。
 */
inline constexpr float GetMythicFormClamor() { return 8.0f; }


// ---------------------------------------------------------------------------
// 🗑️ 待做 —— ⚠️⚠️ **神的战斗面板**
// ---------------------------------------------------------------------------
/**
 * ⏳⏳ 神的战力**占位数** —— ⚠️⚠️ 一个**登记在册的窟窿**。
 *
 * 【⚠️⚠️ 神不在新战斗系统里：它是个零伤害的靶子】
 *
 * ```
 * 神的临时替身（`OuterGods` 的 `Phantom`）**没有四维**
 *   → 力量 0 → `ComputeAttackDamage` 第一行 return 0
 *   → 耐力 0 → 完全不减伤
 *   → 血 2100（阶梯给的）
 * ⇒ ⭐⭐ **2100 血、零伤害的靶子**
 * ```
 *
 *   ⚠️ 而这个 600 与新尺子（力量 ≈ 1~35）**差一个数量级** ——
 *      ⭐⭐ 于是猎神的战力比判据实际是「**永远猎不了神**」。
 *
 *   ⭐ 用户 2026-09-19 定：「神的四维**单独做，但是现在还不用做**」。
 *      ⚠️ 留**一个数**而不是整张表，是为了让这个窟窿**看得见**。
 *
 *   ⏳ 标定靶子（2026-09-07 用户定）：
 *      **「旧日的战力大概是差不多三个准神组队能打赢的程度」**
 *
 * 🔗 **旧 H-54**。
 */
inline constexpr float GetGodCombatPowerPlaceholder() { return 600.0f; }
