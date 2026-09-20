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
 *      不看距离）。⏳ 等阶段 7 途径能力做出来，中后位靠战法照样输出。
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


namespace XWFormation
{
	/**
	 * ⏳⏳ 这个人的**武器射程** —— ⚠️ **目前恒为 1**。
	 *
	 * > 用户 2026-09-19：「根据装备来吧，后面做装备系统，
	 * >   **武器会决定攻击距离，如果不带武器默认 1**」
	 *
	 * ⚠️⚠️ 装备系统**还不存在**，所以这里是一个**登记在册的占位** ——
	 *    ⭐ 接上装备系统时改的应该**只有这一个函数**。
	 *
	 * ⚠️⚠️ **一个要提前定的冲突**（阶段 2 查到）：
	 *    ⭐ 外观层**已经有武器槽了**（`AppearanceTypes.h` 的右手 / 左手分组，
	 *       剑 / 斧 / 弓 / 弩 都在，还有「右手是弓或弩时左手强制空，
	 *       那是双手武器」）。
	 *    ⚠️ 但外观是**旁表**，R5 明确定过「**模拟层一次都不读它**」——
	 *       ⭐⭐ 于是装备系统必须决定**武器归谁管**：
	 *       ⚠️ 两边各存一套的话，会出现**画面上拿着弓、战斗里算空手**。
	 *    🔗 挂起 H-50。
	 */
	XWCORE_API int32 GetWeaponRange(const FXWWorld& World, FPersonHandle Person);

	/**
	 * ⭐⭐ 把一群人排进三个槽 —— ⚠️ **必须确定性**。
	 *
	 * > 用户 2026-09-19：「**先写死一条，以后交给玩家手排**」
	 *
	 * ```
	 * ① 攻击距离大的  →  站**后**
	 * ② 距离相同      →  ⭐ 序列高的站**前**（距离一样时，站前面才打得到）
	 * ③ 再相同        →  按句柄（Index, Generation）—— ⚠️ 确定性兜底
	 * ```
	 *
	 * ⭐⭐ 这条规则**两头都退化得对**：
	 *   - 有装备时：弓弩类自动靠后（⭐ 与率土玩家手排的习惯一致）
	 *   - ⚠️ 现在全员距离 1：全部落到第 ② 条 →
	 *     ⭐ **强者顶在前位打架**，而不是把天使之王藏在后面干看着
	 *
	 * ⚠️⚠️ 不确定的话同一场仗算两遍结果不同 ——
	 *    ⭐ 而那会直接打穿 `XW.Core.Determinism`，
	 *    ⚠️ 症状却只是"这一局怎么和上一局不一样"。
	 *
	 * ⚠️ 超过 3 个人时**只有前 3 个上场**（按上面的序）——
	 *    ⏳ 「一场打几个编队」是**逐队打**（M7a 记过），那在阶段 3。
	 *
	 * @return 实际排进去几个人
	 */
	XWCORE_API int32 FormTeam(const FXWWorld& World,
		const TArray<FPersonHandle>& Candidates, FBattleTeam& OutTeam);

	/**
	 * ⭐⭐ **有效位序**（1 ~ 3）—— ⚠️ **倒下的人不占攻击距离**。
	 *
	 * > 用户 2026-09-19：「率土的规则是，**前面的人倒下了，就不占用攻击距离了**，
	 * >   也就是说中军 1 攻击距离也能打到对方前锋了」
	 *
	 * ```
	 * 有效位序 = 自己前面（更靠前的槽）**还站着的人数** + 1
	 * ```
	 *
	 * ⭐ 例：我方中位（槽 2），前位已倒 → 前面站着 0 人 → **有效位序 1**；
	 *    敌方前位还站着 → 有效位序 1 → ⭐⭐ 距离 = 1 + 1 − 1 = **1，打得到**。
	 *
	 * ⚠️⚠️ 没有这一条的话，**前位一倒双方就僵住** ——
	 *    ⭐ 射程 1 下谁都够不着谁，白打满 8 回合然后判平局。
	 *    ⚠️ 这不是理论问题：阶段 4 的观测读数「8 回合只有 9 下挥击」就是它。
	 */
	XWCORE_API int32 GetEffectiveRank(const FXWWorld& World,
		const FBattleTeam& Team, EBattleSlot Slot);

	/**
	 * ⭐ 站在 `MySlot` 的人打 `FoeSlot` 要多远 —— ⚠️ 两边都按**有效位序**算。
	 */
	XWCORE_API int32 GetLiveAttackDistance(const FXWWorld& World,
		const FBattleTeam& MyTeam, EBattleSlot MySlot,
		const FBattleTeam& FoeTeam, EBattleSlot FoeSlot);

	/**
	 * ⭐ `MySlot` 上的人，够不够得着对面 `FoeSlot`。
	 *
	 * ⚠️ 只管**普通攻击** —— ⭐ 主动战法 / 领域不受距离约束（率土原规则）。
	 */
	XWCORE_API bool CanReach(const FXWWorld& World,
		const FBattleTeam& MyTeam, EBattleSlot MySlot,
		const FBattleTeam& FoeTeam, EBattleSlot FoeSlot);
}
