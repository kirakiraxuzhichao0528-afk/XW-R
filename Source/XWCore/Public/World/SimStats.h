// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * ============================================================================
 * 长跑统计（第一版落地 L8c1-3 ~ L8c1-6，2026-10-26 用户定；规则兜底卡「长跑统计」）
 * ============================================================================
 *
 * `XW.Sim.Run` 开局后 `Begin`、每回合末 `OnTurnEnd`、跑完 `PrintSummary`。只读不写，前缀都不是 `[XW.Sim]`，不进基线比对。
 *
 *   · `[XW.Perf]`  每 50 回合：各系统每回合花多少毫秒、调几次（`Core/XWDiag`）。
 *   · `[XW.Econ]`  每 50 回合：每国城数、人口、粮食、区域、各项产出、国库、各阶人数、时代；全局的人、怪物、巢穴、关系条数。
 *   · `[XW.Coverage]` 跑完：照覆盖表 `AI/Coverage.csv` 数每类玩法发生了几次、哪几国做的、没发生的、核心玩法没到下限的、刷屏的。
 *   · `[XW.Branch]` 跑完：每国的政体、教义、做过的事；两两比做过的事的分布，太像的列出来（分叉量尺）。
 * ============================================================================
 */
namespace XWSimStats
{
	XWCORE_API void Begin(const FXWWorld& World);
	XWCORE_API void OnTurnEnd(const FXWWorld& World);
	XWCORE_API void PrintSummary(const FXWWorld& World);
	/** 现在就打一份 `[XW.Econ]`（沙盘的 Report 步骤用，数值统一调 T2），格式与长跑每 50 年的同一份 */
	XWCORE_API void PrintEconNow(const FXWWorld& World);
}
