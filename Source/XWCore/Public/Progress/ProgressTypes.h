// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 进步树 —— 三棵树共用的通用框架（设计文档 L4-1）
 * ============================================================================
 *
 * 【⭐ 一套代码跑三棵树】
 *   三棵树的差别**全在数据上**，机制完全一样：
 *
 *       节点  →  前置（可多个，AND）→  花费（燃料）→  解锁物
 *
 *   所以这里只定义"树是什么形状"，不写死任何一棵树的内容。
 *   ⚠️ 与占位资源表、区域相邻规则表同一套做法：**换内容不改代码**。
 *
 *   神学树"按神完全不同"能靠**共享节点池**化解，前提就是这一条。
 *
 * 【燃料 —— 照文明6 的存储语义】
 *
 *       科技 / 文化   **不存储**，每回合直接流进当前研究
 *       信仰          **存储**在国库里，神学研究从国库支取
 *
 *   ⚠️ 后一条的后果是刻意的：**推神学树与买神迹建筑抢的是同一笔信仰**。
 *      走神迹路线的文明会一直感到信仰吃紧。
 *
 * 【⭐⭐ 尤里卡 / 鼓舞的条件必须是结构化数据】
 *   它不只是个折扣，更是**给 LLM 的行为提示来源**：
 *
 *       「这个文明想解锁『货币』，而尤里卡条件是『建一条贸易路线』
 *         → 所以它最近会去找人建商路」
 *
 *   LLM 那一层要能把条件**翻译成话**，所以它不能是一个 lambda。
 *   ⚠️ 与 M1 定的「延迟效果必须是数据（FName + 参数包）」同一个理由。
 * ============================================================================
 */

/** 三棵树 */
enum class EProgressTree : uint8
{
	/** 科技树 —— 燃料：科技。解锁单位、建筑、改良设施 */
	Technology = 0,

	/** 市政树 —— 燃料：文化。解锁政体、政策卡、部分区域 */
	Civic,

	/**
	 * ⭐ 神学树 —— 燃料：信仰。解锁神术、仪式、神迹工程。
	 * ⚠️ **按神完全不同**（共享节点池，每个神取不同的子集与排列）。
	 */
	Theology,

	Num
};

XWCORE_API const TCHAR* GetProgressTreeName(EProgressTree Tree);

/** 这棵树烧哪种产出 */
XWCORE_API EYieldType GetTreeFuel(EProgressTree Tree);

/**
 * 这棵树的燃料是不是**存储型**的。
 *
 * ⚠️ 照文明6：科技/文化不存储（直接流进研究），信仰存储（进国库）。
 *    存储型的燃料意味着**研究要和购买抢钱**。
 */
XWCORE_API bool IsTreeFuelStored(EProgressTree Tree);


// ---------------------------------------------------------------------------
// 解锁物
// ---------------------------------------------------------------------------
/**
 * ⚠️ 用 `{类型 + FName}` 的**通用条目**，而不是给每种解锁写一个字段 ——
 *    否则每加一类可解锁的东西都要改结构体，而这个结构体会被三棵树共用。
 */
enum class EUnlockType : uint8
{
	District = 0,      // 区域
	Building,          // 建筑
	Improvement,       // 改良设施（⏳ M5.2）
	Unit,              // 单位（⏳ M7）
	Government,        // 政体
	PolicyCard,        // 政策卡
	SequenceRank,      // ⭐ 序列层级（⏳ M6）
	BuildTrack,        // ⭐ 建造轨道（神迹轨要神学树解锁）
	Other,

	Num
};

XWCORE_API const TCHAR* GetUnlockTypeName(EUnlockType Type);


struct FProgressUnlock
{
	EUnlockType Type = EUnlockType::Other;
	FName Id;

	FProgressUnlock() = default;
	FProgressUnlock(EUnlockType InType, FName InId) : Type(InType), Id(InId) {}

	friend bool operator==(const FProgressUnlock& A, const FProgressUnlock& B)
	{
		return A.Type == B.Type && A.Id == B.Id;
	}

	friend uint32 GetTypeHash(const FProgressUnlock& U)
	{
		// ⚠️ 不要用 ::GetTypeHash 显式限定 —— 那会绕过 ADL，
		//    在这个 friend 函数里找不到 FName 的重载。
		return HashCombine(static_cast<uint32>(U.Type), GetTypeHash(U.Id));
	}
};


// ---------------------------------------------------------------------------
// 尤里卡 / 鼓舞
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **必须是结构化数据，不能是 lambda。**
 *
 * 它同时喂两个消费者：
 *   · 规则层 —— 判定条件达成没有
 *   · ⭐ LLM 层 —— 把条件**翻译成一句话**，作为文明行为的可解释动机
 *
 * lambda 只能满足前者。
 */
enum class EBoostConditionType : uint8
{
	/** 没有加速条件 */
	None = 0,

	/** 建 N 座某种区域 */
	BuildDistricts,

	/** 建 N 栋某种建筑 */
	BuildBuildings,

	/** 遇见 N 个文明 */
	MeetCivilizations,

	/** 改良 N 块地（⏳ M5.2） */
	ImproveTiles,

	/** 建立 N 条贸易路线（⏳ M5.3） */
	EstablishTradeRoutes,

	/** 城市存下 N 点神性 */
	StoreDivinity,

	/** ⭐ 完成 N 次献祭（⏳ M11） */
	PerformSacrifices,

	/** 某棵树研完 N 个节点 */
	ResearchNodes,

	/** 有人体内神性达到 N */
	PersonHoldsDivinity,

	Num
};



struct FBoostTrigger
{
	EBoostConditionType Type = EBoostConditionType::None;

	/** 目标 id（哪种区域 / 哪栋建筑 / 哪棵树）。含义随 Type 变 */
	FName TargetId;

	/** 要几个 */
	int32 Count = 1;

	bool IsSet() const { return Type != EBoostConditionType::None; }

	/**
	 * ⭐ 人话描述 —— 给 UI 与 **LLM 的行为提示**用。
	 * ⚠️ 从结构化字段生成，不是手写的字符串，所以改数值时它会自动跟着变。
	 */
	FString Describe() const;
};


// ---------------------------------------------------------------------------
// 节点
// ---------------------------------------------------------------------------
struct FProgressNode
{
	FName Id;
	FString DisplayName;
	EProgressTree Tree = EProgressTree::Technology;

	/** ⚠️ 前置可以有多个，且是 **AND** —— 全部研完才能开始 */
	TArray<FName> Prerequisites;

	/** 花多少燃料 */
	float Cost = 0.0f;

	/** 属于哪个时代。⭐ 时代由三棵树综合推进（2026-08-31 用户修订） */
	int32 Era = 0;

	/** 研完之后解锁了什么 */
	TArray<FProgressUnlock> Unlocks;

	/** 尤里卡 / 鼓舞 */
	FBoostTrigger Boost;
};


/** 进步系统的规则参数 */
struct FProgressParams
{
	/**
	 * 达成尤里卡/鼓舞后花费打几折。
	 * ⚠️ 文明6 是 −40%，即 0.6。
	 */
	float BoostDiscount = 0.6f;

	/**
	 * ⭐⭐ **世界时代**的价格修正（文明6 真规则，2026-09-11 查证）。
	 *
	 * 节点时代**早于**世界时代便宜这么多，**晚于**则贵这么多。
	 * ⭐ 世界时代取所有文明个体时代的**中位数**。
	 *
	 * ⚠️ 这一条是「落后的追得快、领先的越往前越吃力」——
	 *    ⭐ 没有它，先跑起来的文明会一路拉开，长跑里再也没有悬念。
	 */
	float EraCostModifier = 0.2f;

	/**
	 * ⭐ 每回合把多大比例的信仰收入投进神学研究。
	 *
	 * ⚠️ 剩下的留在国库里买神迹建筑、激活失效建筑、换神学信条。
	 *    **这是一个真实的战略取舍** —— 推树快则建得慢。
	 *    ⏳ 将来它会变成 AI 的一个决策项，玩家可以施加影响（架构原则 7）。
	 */
	float TheologyFaithShare = 0.5f;

};
