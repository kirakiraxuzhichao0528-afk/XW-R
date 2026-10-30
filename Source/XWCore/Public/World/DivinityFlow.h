// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FGod;

/**
 * ============================================================================
 * 神性的流动（第一版落地 L5a 重写，理性之树）
 * ============================================================================
 *
 * 神性不守恒、不记总账（`C1-01`：神性 = 兵力 = 血）。只有活人能凝聚神性；人死、神死，神性都消散，归于阿撒托斯。
 *
 *   · 神的神性：出生时定上限，吸收理性后上限变大（`GetGodCap`）；每回合自己恢复、信徒供奉，不超过上限（`TickGods`）。
 *     城的神性产出直接来自阿撒托斯，不扣任何神（用户定 L5a-5）。神性降到 0 就陨落（已关的挂起）。
 *   · 神陨落（`ReleaseOnFall`）：它吸收的理性回理性之树（犹格池），神性消散。
 *   · 人的神性上限（凝聚）在序列与晋升（`XWSequence::TickCondense`），当前神性的征兵回补在战斗（`XWCombat::TickRecovery`）。
 *
 * 2026-10-25 删掉的：散落在地上的神性、血肉融合体、陨落时 1/3 进国库、登临神位汲取散落神性。
 * ============================================================================
 */

/** 神性流动的数（`Params.csv` 的 DivinityFlow 段，第一版落地 L5a） */
struct FDivinityFlowParams
{
	/** 神吸收的理性每 1 点让神性上限涨多少（用户定：反推到古神约蒸汽时代才出现，0.4） */
	float GodReasonToCap = 0.4f;
	/** 神每回合自己恢复上限的这个比例 */
	float GodRegenPct = 0.005f;
	/** 每个主信它的活人每回合给它供奉多少神性 */
	float GodOfferingPerBeliever = 0.1f;
	/** 凝聚：有主信的人（祈祷）每回合 */
	float PrayCondense = 0.5f;
	/** 凝聚：在圣堂区当专家（侍奉）每回合 */
	float ServeCondense = 2.0f;
	/** 凝聚：在带「修行」标签的楼所在区域当专家（大圣堂、林中隐所）每回合 */
	float CultivateCondense = 4.0f;
	/** 凝聚：城里的神性浓度，城里每个市民每回合另加 本城神性产出 ÷ 市民数 × 这个（不要求有主信的神；L9c 第三轮） */
	float CityAuraCondense = 0.5f;
	/** 凝聚：城里的神性浓度每人每回合最多加这么多 */
	float CityAuraCondenseMax = 1.0f;
	/** 凝聚：上限每涨 1 点从他那座城的库（首都 = 国库）扣多少神性（用户定：凝聚花国库，恢复不花） */
	float CondenseCost = 1.0f;
	/** 神的恩赐：被这位神注视过、注视度到恩赐线的人，每年神从自己身上给他的神性上限 */
	float GazeGiftPerYear = 20.0f;
};

/** 每位神今年从自己身上给出去的神性（神谕奖励、神的恩赐共用一份年度额度：不超过一年的恢复量；2026-10-26 从神谕挪来） */
struct FWorldGodGiving
{
	int32 Year = INDEX_NONE;
	TMap<FGodHandle, float> Given;
};

namespace XWDivinityFlow
{
	XWCORE_API const FDivinityFlowParams& GetParams();
	/** 这位神今年还能从自己身上给出去多少神性：一年的恢复量（上限 × GodRegenPct + 主信它的人 × GodOfferingPerBeliever，× 一年几回合）减已经给的，留 1 点；犹格的神性是池子，不限 */
	XWCORE_API float GetGiftBudget(FXWWorld& World, FGodHandle God);
	/** 记一笔这位神今年给出去的神性（神谕奖励、恩赐都记） */
	XWCORE_API void NoteGiven(FXWWorld& World, FGodHandle God, float Amount);

	/** 神的神性上限 = 出生上限 + 理性 × `GodReasonToCap`（犹格不涨：理性就是池子） */
	XWCORE_API float GetGodCap(const FGod& God);

	/**
	 * 每回合：每位还活着的神（犹格除外）恢复神性 = 上限 × `GodRegenPct` + 主信它的活人数 × `GodOfferingPerBeliever`，不超过上限；
	 * 神性已经是 0 的标成陨落（之后由文明诞生的 `ReapFallenGods` 收尾，调 `ReleaseOnFall`）
	 */
	XWCORE_API void TickGods(FXWWorld& World);

	/**
	 * 一位神陨落：它吸收的理性全额回理性之树（犹格池），神性消散（不进国库、不散落）。只做一次（`bDivinityReleased`）。
	 * @return 消散了多少神性
	 */
	XWCORE_API float ReleaseOnFall(FGodHandle God, FXWWorld& World);
}
