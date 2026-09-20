// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * ⭐⭐ 产能总账（M8.3-8）—— **把猜换成账**
 * ============================================================================
 *
 * 【⚠️ 它来还的是哪一笔债】
 *
 *   ⭐ M8.2 之后长跑基线里有一栏**与预期相反**：
 *
 *     ⚠️⚠️ 神性回廊 3 → 2     ⭐ 而「让神清醒」明明把它的权重加到了 30
 *
 *   ⏳ 当时的读法是「上游把产能吃掉了」—— ⚠️⚠️ **原话就写着「没有证实」**。
 *   ⭐⭐ 「产能竞争」在 M7.4 和 M8.2 各咬过一次，⚠️ 两次都是靠**猜**定位的。
 *
 * 【⭐⭐⭐ 为什么值得单开一个总账：「少了一座」有**五种**完全不同的病】
 *
 *   ⚠️ 光看结果数字，下面五种长得一模一样 ——
 *      ⭐ 而它们的修法**互相排斥**：
 *
 *     ⭐ 名额竞争   压根不可行，理由是「人口不够，没有区域名额」
 *                   ⚠️ 要改名额公式；⭐⭐ **加权重完全无效**
 *     ⭐ 打分竞争   可行了几百回合，⚠️ 就是没被选中   → ⭐ 调权重
 *     ⭐ 产能竞争   选中了、投了锤子，⚠️ 完不成       → ⭐ 调成本/产出
 *     ⭐ 神性竞争   锤子攒够了，⚠️ 卡在队首等神性     → ⭐ 调神性产出
 *     ⭐ 键对不上   ⚠️⚠️ 权重**根本没落到这一项上**   → ⭐ 那是 bug，不是数值
 *
 *   ⚠️⚠️ M8.2 的读法直接跳到了第三种。
 *
 * 【⭐ 三个采集点】
 *
 *   ① `PlanBuildDecision`  → 想过 / 可行 / 选中 / ⚠️ 不可行的**理由归类**
 *   ② `TickProduction`     → 这一回合的锤子**投给了谁**
 *      ⚠️ 它拿不到 World（只拿 registry）—— ⭐ 所以投向走
 *         `FProductionTickResult` **带回**给世界层，⚠️⚠️ 不在底层偷写全局。
 *      ⭐ 与 `MiracleDivinityDrawn` 是同一个套路。
 *   ③ 完成 / 卡住那一刻    → 完成次数 / 等了几回合 / 卡神性几回合
 *
 * 【⏳ 不进存档】
 *
 *   ⭐ 它是**证据**，不是事实 —— ⚠️ 与编年史相反。
 *   ⚠️ 唯一要进存档的是 `FProductionItem::EnqueuedTurn`：⭐ 那是队列状态本身。
 * ============================================================================
 */


/**
 * ⭐⭐ 一项**为什么没排上** —— ⚠️ 归类，不是原文。
 *
 * ⚠️⚠️ 原文照留（`FUtilityOption::Why`）—— ⭐ 只留枚举的话，
 *    「其他」那一栏会变成一个**说不出话的黑洞**。
 */
enum class EBuildBlockReason : uint8
{
	/** ⭐ 可行 —— 没被挡 */
	None = 0,

	/** ⭐⭐ 区域名额不够（人口不够）—— ⚠️ 这一条最要紧：加权重救不了它 */
	DistrictSlots,

	/** ⭐ 前置缺失 —— 没有宿主区域 / 缺前置建筑 */
	Prerequisite,

	/** ⭐ 三棵树还没解锁 */
	NotUnlocked,

	/** ⭐ 资源不够 —— 信仰 / 神性 / 安抚物余量 / 金币 */
	Resources,

	/** ⭐ 位置不合法 —— 地形 / 距离 / 格子被占 */
	Placement,

	/** ⭐ 已经有了 / 已经在队列里 */
	AlreadyHave,

	/** ⚠️ 兜底 —— ⭐ 这一栏读数变大就说明归类漏了一种 */
	Other,

	Num
};

XWCORE_API const TCHAR* GetBuildBlockReasonName(EBuildBlockReason Reason);


/** ⭐ 一个建造项的一生 */
struct XWCORE_API FBuildAccount
{
	/** ⭐ 进过候选几次 —— ⚠️ 只数**真的打过分**的回合 */
	int32 Considered = 0;

	/** ⭐ 其中可行几次 */
	int32 Viable = 0;

	/** ⭐⭐ 其中被选中几次 */
	int32 Chosen = 0;

	/** ⚠️ 不可行时的理由分布 */
	int32 BlockedBy[(int32)EBuildBlockReason::Num] = {};

	/** ⭐ 一共投进去多少生产力 */
	float Invested = 0.0f;

	/** ⭐ 完成几次 */
	int32 Completed = 0;

	/** ⭐ 完成时的等待回合之和 —— ⚠️ 除以 `Completed` 才是平均 */
	int32 WaitTurnsTotal = 0;

	/** ⚠️⚠️ 锤子攒够了却**卡在队首等神性**的回合数 */
	int32 DivinityStallTurns = 0;

	/** ⭐ 平均等了几回合（⚠️ 没完成过就是 0） */
	float GetAverageWait() const
	{
		return (Completed > 0) ? ((float)WaitTurnsTotal / (float)Completed) : 0.0f;
	}

	/** ⭐ 最常见的那条挡路理由 —— ⚠️ 一条都没被挡过时返回 `None` */
	EBuildBlockReason GetTopBlockReason() const;
};


/**
 * ⭐⭐ 全局按**建造项 id** 聚合（① 甲，2026-09-09 用户定）。
 *
 * ⭐ 一张表，每行一个 id（`Monument` / `HolySite` / `DivineCloister` …）。
 * 🔗 不够再加维度（按文明 / 按城）—— ⚠️ 先回答问题。
 */
class XWCORE_API FProductionLedger
{
public:
	/** ⭐ 打分那一侧：进过候选 */
	void NoteConsidered(FName Id, bool bViable, EBuildBlockReason Reason);

	/** ⭐⭐ 打分那一侧：被选中 */
	void NoteChosen(FName Id);

	/** ⭐ 投产那一侧：投了多少锤子 */
	void NoteInvested(FName Id, float Amount);

	/** ⭐ 投产那一侧：完成了，等了 `WaitTurns` 回合 */
	void NoteCompleted(FName Id, int32 WaitTurns);

	/** ⚠️ 投产那一侧：这一回合卡在等神性 */
	void NoteDivinityStall(FName Id);

	const FBuildAccount* Find(FName Id) const { return Accounts.Find(Id); }

	int32 Num() const { return Accounts.Num(); }
	void Reset() { Accounts.Reset(); }

	/**
	 * ⚠️⚠️ **按 id 排好序**输出 —— ⭐ `TMap` 的遍历是哈希序，
	 *    ⭐⭐ 面板和日志里直接遍历它就会**每次跑出不同的顺序**。
	 *    ⚠️ 这个项目里「按槽位/按名字遍历」是硬规矩，不是风格。
	 */
	void GetSorted(TArray<TPair<FName, FBuildAccount>>& Out) const;

private:
	TMap<FName, FBuildAccount> Accounts;
};
