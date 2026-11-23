// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 交战状态：战斗之外的系统（移动、效果、怪物……）要问的只读查询，放在 L2。
 * 只读世界上已经存着的东西（人身上的攻击次数与交战回合、战斗区域队列、商路），不改任何状态。
 * 卡片：`BASE.CombatState`「交战状态与数值」（同卡还有 `CombatStats` 的纯数值公式）。
 */
namespace XWBattleState
{
	/**
	 * 这个人是**非战斗人员**吗：正在跑商路的商人。
	 *
	 * 不豁免的话，城防炮和别国的队伍分不出"商队"和"敌军"，商人半路死亡、
	 *    路线断、人不归队，整个贸易系统被**静默关掉**（`XW.Trade.Route` 与 `XW.Trade.Penetration` 会红）。
	 *
	 * ⏳ 占位豁免：改成「和我交战的才打」时整个删掉。
	 */
	XWCORE_API bool IsNonCombatant(const FXWWorld& World, FPersonHandle Person);

	/** 这个人这回合已经行动过（出过手或空过）：攻击次数不满 */
	XWCORE_API bool HasActed(const FXWWorld& World, FPersonHandle Person);

	/** 他在哪个区域的队列里；不在返回 INDEX_NONE */
	XWCORE_API int32 FindZoneOf(const FXWWorld& World, FPersonHandle Person);

	/** 交战第几回合：进入交战那个世界回合算第 1 回合；没在交战算第 1 回合 */
	XWCORE_API int32 GetEngagedRound(const FXWWorld& World, FPersonHandle Person);
}
