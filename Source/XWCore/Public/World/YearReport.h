// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 年报（2.0 落地 C2-1，2026-11-11；卡 COURT/御前日与召见「回合报告」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 不存 | 按回合现拼，不进存档 |
 * | 急报 | 开着的突发案（处理完才能结束这一年，用户 11-08）；火山瞭望塔的「先知道」：有瞭望塔（`VolcanoWarningTurns`）的本国城，附近有活跃的火山 |
 * | 大事 | 编年史里本国看得到的、这一年的、要布告的条目（`IsVisibleTo`、`ShouldNotice`：原来一条条弹的布告并进年报） |
 * | 进展 | 这一年递上来的差事禀报；开着的神谕牌到第几次临世为止 |
 * | 知悉 | 这一年递上来、只有「知悉」一种诉求的奏章（不进案卷册，D7-3） |
 * | 犹格之国以外 | 只给犹格之国拼 |
 */

enum class EYearReportColumn : uint8 { Urgent = 0, Major, Progress, Inform, Num };
XWCORE_API const TCHAR* GetYearReportColumnId(EYearReportColumn Column);

/** 年报的一行 */
struct FYearReportLine
{
	EYearReportColumn Column = EYearReportColumn::Inform;
	FString Text;
	/** 点了去哪：案的线号、城（没有为空） */
	int32 Case = INDEX_NONE;
	FCityHandle City;
};

namespace XWYearReport
{
	/** 第 Turn 回合（那一年）的年报，按栏、栏里按先后；急报与神谕牌看现在。界面在推进以后看上一年：Turn = 现在 − 1 */
	XWCORE_API void Build(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out);
}
