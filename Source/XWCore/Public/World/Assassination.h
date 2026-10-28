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
 * | 私下暗害 | 第一版落地 L8c6-8（用户定 4 甲）：个人目标「复仇」对着某人、对他仇恨到 `PrivatePlotHatred` 的人，每年年头自己出 `PrivatePlotGold` 金币雇人，开一桩刺杀（承办人是他自己，`TryPrivatePlot`）；败露了（差事结束时露过，动手失手也算）：被暗害的一方仇恨 +`PrivatePlotExposedHatred`，他的王对他信任 −`PrivatePlotExposedTrust`（弹劾照奏章的公式随仇恨来） |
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
	/** 私下暗害（L8c6-8）：仇恨到这么多才动手；自己出多少金币；败露后对方仇恨 +、王的信任 − */
	float PrivatePlotHatred = 70.0f;
	float PrivatePlotGold = 30.0f;
	float PrivatePlotExposedHatred = 30.0f;
	float PrivatePlotExposedTrust = 20.0f;
};

namespace XWAssassins
{
	/** 每回合（差事推进之前）：刺客的小队走向目标，到了就动手 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 动手（到了目标身边时叫；场景也能直接叫）：返回办成没有 */
	XWCORE_API bool Strike(FXWWorld& World, int32 ErrandId);

	/** 派系反扑的头领去刺杀主角：开一桩刺杀差事（下令的是头领自己）；开成了返回 true */
	XWCORE_API bool TryFactionPlot(FXWWorld& World, FPersonHandle Leader, FCivilizationHandle Civ, float Strength);

	/** 私下暗害（L8c6-8）：Plotter 对 Victim 开一桩刺杀，自己出钱；开成了返回 true */
	XWCORE_API bool TryPrivatePlot(FXWWorld& World, FPersonHandle Plotter, FPersonHandle Victim);

	/** 年头：个人目标「复仇」、仇恨到线的人私下暗害（规则兜底每回合调，只在年头做；玩家的国也一样，主角不算） */
	XWCORE_API void RunPrivatePlots(FXWWorld& World, FCivilizationHandle Civ);
}
