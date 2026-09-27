// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * ⭐⭐ 战场形状：队内站位与攻击距离（战斗与途径系统 · 阶段 2）
 * ============================================================================
 *
 * 【⭐ 这一层从哪儿来】
 *
 *   用户 2026-09-19 定：演算器**照搬率土之滨**，而率土的队伍是
 *   **一条线**上的三个位置，不是三个并列的槽：
 *
 * ```
 * 我方后(3) 我方中(2) 我方前(1) │ 敌方前(1) 敌方中(2) 敌方后(3)
 * ```
 *
 *   ⭐⭐ **攻击距离 = 我方位序 + 敌方位序 − 1**，取值 1~5。
 *      前打前 = 1；⭐ 后打后 = 5（率土官方攻略：「我方大营想攻击到
 *      敌方大营，需要五格的攻击距离」）。
 *
 * 【⭐⭐ 为什么要自己造一个抽象战场】
 *
 *   ⚠️ 本作的三个人是**站在同一个六边形格子上**的（`TileStackLimit = 3`），
 *      ⭐ 地图距离全是 0 —— 拿地图距离当攻击距离，整层直接塌掉。
 *   ⭐ 所以用户定：「**演算器自带一个小战场**」。
 *
 * 【⭐⭐ 站位**不进 `FPerson`**，不进存档】
 *
 *   ⚠️ 它回答的是「**这一场怎么排**」，不是「这个人是什么」。
 *      ⭐ 进了 `FPerson` 就要进存档、要在地图移动时维护，
 *      ⚠️ 而它只在开打那一刻有意义。
 *
 * 【⚠️⚠️ 当前所有人的攻击距离都是 1 —— 这是**已知的中间状态**】
 *
 *   用户 2026-09-19 定：「**根据装备来吧，后面做装备系统，武器会决定
 *   攻击距离，如果不带武器默认 1**」。⏳ 装备系统还没有 →
 *   `GetWeaponRange` 恒返回 1 → 于是：
 *
 * ```
 * 前 vs 前 = 1   ⭐ 打得到
 * 前 vs 中 = 2   ⚠️ 打不到
 * 后 vs 后 = 5   ⚠️ 打不到
 * ```
 *
 *   ⚠️⚠️ **只有两边的前位能互相普攻，中位和后位全程站着。**
 *
 *   ⭐ 缓解在率土的原规则里：**攻击距离只约束普通攻击** ——
 *      主动战法 / 领域 / 被动**不受它限制**（率土的战法是「选定敌军 N 人」，
 *      不看距离）。⏳ 等阶段 7 途径能力做出来，中后位靠术式照样输出。
 *
 *   ⚠️⚠️ **所以在那之前，演算器跑出来会是很空的 —— 那不是演算器的 bug。**
 *      🔗 挂起 H-50（装备系统）。
 *
 * 【⚠️ 不做兵种，也不做克制】
 *
 *   用户 2026-09-19：「克制的话我们是不需要兵种概念的」。
 *   ⭐ 于是率土伤害公式里的 `兵种克制率` 那一项**恒为 1**，
 *      同兵种加成（2 人 +5% / 3 人 +10%）也一并不做。🔗 H-45 已划掉。
 * ============================================================================
 */


/**
 * ⭐ 队内的三个位置（用户 2026-09-19 定：「就前中后就好了」）。
 *
 * ⚠️ 顺序即位序 —— ⭐ `GetAttackDistance` 直接拿下标算，别重排。
 */
enum class EBattleSlot : uint8
{
	Front = 0,   // 前
	Middle,      // 中
	Back,        // 后

	Num
};

XWCORE_API const TCHAR* GetBattleSlotName(EBattleSlot Slot);

/** ⭐ 一队最多几个人 —— ⚠️ 与 `FCombatParams::TileStackLimit` 是同一个 3 */
inline constexpr int32 GetBattleSlotCount() { return (int32)EBattleSlot::Num; }


/**
 * ⭐⭐ 攻击距离 = 我方**有效位序** + 敌方**有效位序** − 1。
 *
 * ```
 * 位序：前 = 1，中 = 2，后 = 3
 * 前打前 = 1 ｜ 前打后 = 3 ｜ 后打后 = 5
 * ```
 *
 * ⚠️ 它是**对称**的：`A 打 B` 与 `B 打 A` 距离相同 ——
 *    ⭐ 谁打得到谁只取决于**各自的武器射程**。
 */
inline constexpr int32 GetAttackDistanceBetweenRanks(int32 FromRank, int32 ToRank)
{
	return FromRank + ToRank - 1;
}

/** ⭐ 最远的那个距离（满编时后打后 = 5）—— 面板与校验用 */
inline constexpr int32 GetMaxAttackDistance()
{
	return GetAttackDistanceBetweenRanks(
		(int32)EBattleSlot::Num, (int32)EBattleSlot::Num);
}


/**
 * ⭐ 一支上场的队伍 —— **三个槽，每槽 0 或 1 个人**。
 *
 * ⚠️ 空槽是合法的（两个人也能打），⭐ 所以每处遍历都要判 `IsSet()`。
 */
struct FBattleTeam
{
	FPersonHandle Slots[(int32)EBattleSlot::Num];

	FPersonHandle Get(EBattleSlot Slot) const { return Slots[(int32)Slot]; }

	bool IsEmpty() const
	{
		for (const FPersonHandle& Handle : Slots)
		{
			if (Handle.IsSet()) { return false; }
		}
		return true;
	}

	int32 Num() const
	{
		int32 Count = 0;
		for (const FPersonHandle& Handle : Slots)
		{
			if (Handle.IsSet()) { ++Count; }
		}
		return Count;
	}

	/** ⭐ 这个人站在哪个槽 —— ⚠️ 不在队里返回 `EBattleSlot::Num` */
	EBattleSlot FindSlotOf(FPersonHandle Handle) const
	{
		for (int32 Index = 0; Index < (int32)EBattleSlot::Num; ++Index)
		{
			if (Slots[Index] == Handle) { return (EBattleSlot)Index; }
		}
		return EBattleSlot::Num;
	}
};

// ⚠️ 2026-09-27（ER-6-11d d1-d）：`XWFormation`（射程占位、`FormTeam` 排位、位序距离、`CanReach`）随旧 3v3 演算器退役删除（靠 Git 兜底）。
//    上面的 `EBattleSlot` / `FBattleTeam` 只因效果执行器还在用才留着，d2 改成按地图挑目标时一起删。射程见 `XWEquip::GetWeaponRange`。
