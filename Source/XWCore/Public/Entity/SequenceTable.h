// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 序列表 —— 全局一套的那一半
 * ============================================================================
 *
 * 只收「全局一套」，不收「每条途径一套」：
 *
 * ```
 * 全局一套       名额、晋升门槛、凝聚天花板、维护费、驻军强度、寿命、会飞、晋升考什么、构筑槽、开时代   →  本文件（数在 `Content/XW/Data/Sequences.csv`）
 * 每条途径一套   名字、四维份额、主属性、术式                                                     →  途径那边（`FPathwayDef`）
 * ```
 *
 *   别把两种粒度混进一张表：混了之后「黄衣的主教叫什么」和「主教有几个名额」会变成同一个查询，而它们根本不是一回事。
 *
 * 不在这里：伤害公式的参数、伤兵与回城恢复、队伍上限、回合数、神话形态的乘数 —— 那些是战斗规则，在 `FCombatParams`。
 * ============================================================================
 */


// ---------------------------------------------------------------------------
// 序列
// ---------------------------------------------------------------------------
/**
 * 每位神有且只有一条途径，途径上从凡人到神共 7 阶。
 * 敌人（外神、旧日、古神、野兽）也在同一把尺子上 —— 这个体系同时是全局的实力刻度。
 */
enum class ESequenceRank : uint8
{
	Mortal = 0,   // 凡人
	Believer,     // 信徒
	Priest,       // 司祭
	Bishop,       // 主教（被神注视；世界上累计 3 人升到这一阶就进古典，`Era.EntryCount`）
	Angel,        // 天使（双翼；世界上累计 3 人升到这一阶就进蒸汽，`Era.EntryCount`）
	QuasiGod,     // 准神（世界上同时活着 3 位准神就进众神，`Era.GodsQuasiCount`）
	God,          // 神

	Num
};

XWCORE_API const TCHAR* GetSequenceRankName(ESequenceRank Rank);

/**
 * 序列表（骨架 BONE.Sequence，`C1-13`）：按序列分档的数只写在 `Content/XW/Data/Sequences.csv`，每档一行，系统只查这些函数。
 */
/** 驻军强度（倒戈的驻军压服） */
XWCORE_API float GetSequenceGarrisonWeight(ESequenceRank Rank);
/** 每回合的金币维护费：人人都要，序列越高越贵（本作没有单位，人就是单位，维护费挂在人身上） */
XWCORE_API float GetSequenceUpkeep(ESequenceRank Rank);
/** 寿命（岁）；不老死返回负数。凡人是中值，浮动另算（`Aging.MortalVariance`） */
XWCORE_API float GetSequenceLifespan(ESequenceRank Rank);
/** 会飞（天使双翼起） */
XWCORE_API bool CanSequenceFly(ESequenceRank Rank);
/** 晋升到这一阶考什么（每阶背后的系统） */
enum class ESequencePromoteNeed : uint8
{
	None = 0,   // 不另考
	Faith,      // 有主信的神（信徒）
	Serve,      // 在带「侍奉」标签的楼里工作累计够回合（司祭；回合数见 GetSequencePromoteServeTurns）
	Gazed,      // 被主信的神注视过（主教；从此绑定这位神）
	Wonder,     // 本国有一座本途径的构筑神迹建好了、没有天使绑着（哪座城都行；天使）
};
XWCORE_API ESequencePromoteNeed GetSequencePromoteNeed(ESequenceRank Rank);
/** Serve：要侍奉几回合 */
XWCORE_API int32 GetSequencePromoteServeTurns(ESequenceRank Rank);
/** 构筑术式槽几格（主教的神赐槽另算） */
XWCORE_API int32 GetSequenceConstructSlots(ESequenceRank Rank);
XWCORE_API const TCHAR* GetSequenceRankId(ESequenceRank Rank);   // 英文 Id
/** 世界上累计有 `Era.EntryCount` 个人升到这一阶（升过的人死了也算）就进入的时代（时代 Id；空 = 不开时代） */
XWCORE_API FName GetSequenceOpensEra(ESequenceRank Rank);

/**
 * 人在地图上的移动力：按有效敏捷算出 1~5，会飞的再加 FlyingBonus。
 * 信条等移动力加成另外加。怪物不走这套。数值在 `Params.csv` 的 PersonMovement 段。
 */
struct FPersonMovementParams
{
	/** 有效敏捷到这几个数，移动力依次升到 2 / 3 / 4 / 5 */
	float AgilityThresholds[4] = { 8.0f, 30.0f, 55.0f, 85.0f };
	/** 会飞再加多少（只算在战斗移动力上；平时一年的路程不加） */
	float FlyingBonus = 3.0f;
	/** 平时一年能走的格数（按通行消耗算）：敏捷最低的人走 YearlyBase，有效敏捷每到一个数多 YearlyStep（一年 4 ~ 20 格） */
	float YearlyBase = 4.0f;
	float YearlyAgilityThresholds[8] = { 8.0f, 20.0f, 30.0f, 42.0f, 55.0f, 70.0f, 85.0f, 95.0f };
	float YearlyStep = 2.0f;
};


// ---------------------------------------------------------------------------
// 名额
// ---------------------------------------------------------------------------
/**
 * 名额：每条途径、全世界算，本阶及以上的人数合计不超过它（准神 1 · 天使 3 · 主教 9 · 司祭 27；0 = 不限）。
 */
XWCORE_API int32 GetSequenceQuota(ESequenceRank Rank);

/** 该序列是否受名额约束 */
XWCORE_API bool IsSequenceQuotaLimited(ESequenceRank Rank);


// ---------------------------------------------------------------------------
// 晋升门槛与凝聚天花板
// ---------------------------------------------------------------------------
/**
 * 晋升到这一阶所需的神性（序列表 `DivinityThreshold`；神按准神）。只管晋升：理性容量与持有神性都要够它，
 * 晋升时扣掉 门槛 × `PromotionDivinityCostRatio`。人能持有多少神性看凝聚天花板（`GetCondenseCeiling`）与理性容量。
 */
XWCORE_API float GetDivinityThreshold(ESequenceRank Rank);

/**
 * 神这一档的神性（三柱神档，犹格 9000）：神性表里空着的三柱神取它（`XWPantheonContent::GetGodDivinity()`）。
 * 这不是阶梯的一格 —— 阶梯是凡人走上来的路，到准神就到头了；神不是走上来的。
 * 逐神的实际神性在 `XWPantheonContent::GetGodDivinity()`，别把它当成「每位神都有这么多」。
 */
inline constexpr float GetGodDivinityCeiling() { return 9000.0f; }

/**
 * 凝聚的天花板（序列表 `CondenseCeiling`）：人的神性上限靠凝聚慢慢往上提，提到这里为止，同时不超过他的理性容量。
 * 晋升门槛（`GetDivinityThreshold`）只管晋升，不兼当持有上限。
 */
XWCORE_API float GetCondenseCeiling(ESequenceRank Rank);
