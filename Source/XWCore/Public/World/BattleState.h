// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 交战状态（解耦 J7）：战斗之外的系统（移动、效果、怪物……）要问的只读查询，从战斗里搬下来放在 L2。
 * 只读世界上已经存着的东西（人身上的攻击次数与交战回合、战斗区域队列、商路），不改任何状态。
 * 卡片：`BASE.CombatState`「交战状态与数值」（同卡还有 `CombatStats` 的纯数值公式）。
 */
namespace XWBattleState
{
	/**
	 * ⚠️⚠️ 这个人是**非战斗人员**吗（M7.4 被测试逼出来的）。
	 *
	 * ⭐⭐ 起因：城防炮与 AI 开战接上之后，`XW.Trade.Route` 与
	 *    `XW.Trade.Penetration` **当场变红** —— 日志写着
	 *    「**商人半路死亡 → 路线断，人不归队**」。
	 *
	 * ⚠️ 根子在 M1 那条占位规则：「**外国人一律视为敌对**」——
	 *    ⭐ 我们还没有外交，⚠️ 于是 AI 的队伍和城防炮都分不出
	 *       "商队"和"敌军"，⭐⭐ 整个贸易系统被**静默关掉**。
	 *
	 * ⏳ 所以给正在跑商路的商人开一个豁免（⚠️ 我拟的占位规则）。
	 *
	 * ⚠️⚠️ **失控者不受这条约束** —— ⭐ 他谁都打，商人也不例外：
	 *    那是「无差别」的本意，⚠️ 而且失控不是文明做的决定。
	 *
	 * 🔗 L6 外交上线后这个函数就该删掉，⭐ 改成「和我交战的才打」。
	 */
	XWCORE_API bool IsNonCombatant(const FXWWorld& World, FPersonHandle Person);

	/** 这个人这回合已经行动过（出过手或空过）：攻击次数不满 */
	XWCORE_API bool HasActed(const FXWWorld& World, FPersonHandle Person);

	/** 他在哪个区域的队列里；不在返回 INDEX_NONE */
	XWCORE_API int32 FindZoneOf(const FXWWorld& World, FPersonHandle Person);

	/** 交战第几回合（ER-6-11g c5b）：进入交战那个世界回合算第 1 回合；没在交战算第 1 回合 */
	XWCORE_API int32 GetEngagedRound(const FXWWorld& World, FPersonHandle Person);
}
