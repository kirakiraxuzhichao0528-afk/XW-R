// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/ItemTypes.h"

/**
 * ============================================================================
 * 安抚物 —— 理性的固态结晶
 * ============================================================================
 *
 * 【它是什么】（用户定义，2026-08-31）
 *   安抚物**本身持有理性**。正因为如此，它才能做下面三件事 ——
 *   这不是三个凭空安上的效果，而是"一块凝固的理性"能干的三件事：
 *
 *       a. 吸收外泄的神性        （它替人接住了一部分）
 *       b. 提升理性恢复速度      （它把自己的理性渡过去）
 *       c. 临时提高理性上限      （它扩大了容器）
 *
 *   一件安抚物可以有其中一到三种效果，视具体物品而定。⏳ 内容待设计。
 *
 * 【⭐⭐ 它持有的理性必须从犹格全局池里划走】
 *
 *   这是"理性的固态结晶"的直接后果，不是额外加的惩罚：
 *   理性总量恒定，凝固在安抚物里的那部分就不在池子里了。
 *
 *       犹格全局池 = 理性总量
 *                  − Σ 活人持有的
 *                  − Σ 绑定在神性上的
 *                  − Σ 凝固在安抚物里的      ← 这一项
 *
 *   于是**造安抚物本身也会让犹格更疯** —— 与"人越多犹格越疯"是同一个账本。
 *   玩家想靠堆安抚物来兜住失控，代价是把犹格推得更近一步。
 *
 * 【⭐ 吸收是**部分**的，不是屏蔽】
 *   安抚物只吸收自己容量内的那部分，剩下的照样传播出去。
 *   所以哪怕现场有安抚物，旁人最好还是避开 —— 它减轻后果，不消除后果。
 *
 * 【⭐ 可以指派给角色携带】
 *   安抚物既可以存在城市里（服务领土内的失控者），
 *   也可以交给某个人随身带着。所以"带着安抚物离开城区以免连锁"是成立的操作。
 *
 * 【⭐⭐ 每一件都是独立实例】（2026-09-01 用户定）
 *
 *   ⚠️⚠️ 这**推翻了 L0-4 的「垄断某种安抚物」**（设计文档已改）。
 *
 *   安抚物不是"资源种类"，而是**一件一件掷出来的实物**：
 *   有品级（普通/优秀/无暇/完美/传说/神话），有词条，**效果各不相同**。
 *
 *   ⭐ 既然没有"某一类安抚物"，也就**不存在垄断** ——
 *      但**每一件具体的都可以被占有**。抢的是**那一件**。
 *
 *   ⭐ 而它是**采集来的、要有人背回城市的**实物，于是
 *      「杀掉那个背着传说级安抚物走在半路上的人」成了一个具体可做的动作。
 *      对玩家尤其要紧：占地是占不过 AI 的，杀一个背货的人做得到。
 *
 *   ⚠️ 品级越高 → StoredReason 越多 → **从犹格池里划走的越多**。
 *      这不是额外的惩罚，是"理性的固态结晶"这条设定的必然结果：
 *      一件神话级安抚物本身就是一大块被冻住的理性。
 * ============================================================================
 */


/**
 * 安抚物的品级。⏳ 名字已定（2026-09-01 用户定），数值占位。
 *
 * ⚠️ 顺序就是强度顺序，而且**只能往后加** —— 存档里存的是数值。
 */
enum class EAppeasementTier : uint8
{
	Common = 0,     // 普通
	Fine,           // 优秀
	Flawless,       // 无暇
	Perfect,        // 完美
	Legendary,      // 传说
	Mythic,         // 神话

	Num
};

XWCORE_API const TCHAR* GetAppeasementTierName(EAppeasementTier Tier);


/**
 * ⏳ 词条 —— **暂定，先占位**（2026-09-01 用户定）。
 *
 * ⭐ 一条词条只做一件事：**改动掷出来的那件道具的某一项效果**。
 *
 * ⚠️ 刻意不让词条能加"新效果" —— 那会变成一个需要自己解释器的子系统，
 *    而现在需要的只是"每一件都不一样"。等真实内容设计时再谈扩展。
 */
enum class EAppeasementAffix : uint8
{
	None = 0,
	Absorbing,      // 承接：提高吸收外泄神性的量
	Soothing,       // 抚慰：提高理性恢复加成
	Capacious,      // 容纳：提高理性上限加成
	Anchoring,      // 定锚：提高能撑住的设施神性载量
	Dense,          // 厚重：凝固更多理性（⚠️ 从犹格池里划走更多）

	Num
};

XWCORE_API const TCHAR* GetAppeasementAffixName(EAppeasementAffix Affix);


/**
 * 某个人此刻实际享受到的安抚效果（随身携带的 + 分配到的城市库存，已聚合）。
 *
 * ⚠️ 这是**每回合重算的派生数据**，不存档。
 *    存了就会出现"物品已经给别人了、效果还挂在原主身上"这种不一致。
 */
/**
 * ⭐ 一个人这一回合从安抚物那里得到的合计效果。
 *
 * ⚠️ M7.6 起它由**道具系统**喂进来 —— ⭐ 累加走 `XWItems::GetEffect`，
 *    ⚠️ 而不是读物品结构上的具名字段（那些字段已经不存在了）。
 */
struct FAppeasementEffect
{
	float DivinityAbsorption = 0.0f;
	float ReasonRecoveryBonus = 0.0f;
	float ReasonCapacityBonus = 0.0f;

	void Add(float Absorption, float Recovery, float Capacity)
	{
		DivinityAbsorption += Absorption;
		ReasonRecoveryBonus += Recovery;
		ReasonCapacityBonus += Capacity;
	}

	bool IsAnything() const
	{
		return DivinityAbsorption > 0.0f
			|| ReasonRecoveryBonus > 0.0f
			|| ReasonCapacityBonus > 0.0f;
	}
};


/** ⚠️⚠️ 占位：几种示例安抚物。真实物品表待设计 */
namespace XWAppeasement
{
	/** 只吸收外泄 —— 最基础的一类，保护周围而不帮当事人 */
	XWCORE_API FItemInstance MakeAbsorber(float Absorption);

	/** 只加恢复速度 —— 帮当事人自己爬出来 */
	XWCORE_API FItemInstance MakeRestorative(float RecoveryBonus);

	/** ⭐ 只加理性上限 —— 让人能带着神性被救回来 */
	XWCORE_API FItemInstance MakeExpander(float CapacityBonus);
}
