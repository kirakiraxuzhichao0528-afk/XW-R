// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 刺杀（第一版落地 L7b，卡片 LAND.Combat「补战斗」、COURT.Edicts；方案 `Plans/方案草稿/L7b-战斗补充.md` 小步 4）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 敕令 | 「刺杀」（密谕、外交 2）：差事 `Assassinate`（暗中、保密度 30、期限 8、要走路）；承办人 + 至多 1 个队员；目标是别国的一个人 |
 * | 潜近 | 小队走到目标身边（目标在城里就走到城边）；进城不用交战（暗中），每回合照差事判败露 |
 * | 动手 | 到了打一场小仗：刺客先手，两回合；目标身边的护卫（同城本国二级以上职位的人、结义、挚爱，至多 `MaxGuards` 个）替他挨打（援护），活着的护卫和目标还手 |
 * | 办成 | 两回合内目标倒下：当场处死，凶手是承办人 |
 * | 失手 | 刺客倒下就成了目标那国的囚（俘获）；没办成一律算败露（密谕泄露：目标仇恨王、目标国关系值降） |
 * | 派系 | 拥立派系被驳反扑时（L3d-5），头领对主角的王位动了心思：主角的国里的拥立派系、实力够了的，头领自己去刺杀主角（`TryFactionPlot`） |
 * ============================================================================
 */

struct FAssassinParams
{
	/** 护卫至多几个 */
	int32 MaxGuards = 3;
	/** 打几回合 */
	int32 Rounds = 2;
	/** 派系头领去刺杀主角：派系实力 ≥ 王的这么多倍 */
	float FactionPlotStrength = 1.0f;
};

namespace XWAssassins
{
	/** 每回合（差事推进之前）：刺客的小队走向目标，到了就动手 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 动手（到了目标身边时叫；场景也能直接叫）：返回办成没有 */
	XWCORE_API bool Strike(FXWWorld& World, int32 ErrandId);

	/** 派系反扑的头领去刺杀主角：开一桩刺杀差事（下令的是头领自己）；开成了返回 true */
	XWCORE_API bool TryFactionPlot(FXWWorld& World, FPersonHandle Leader, FCivilizationHandle Civ, float Strength);
}
