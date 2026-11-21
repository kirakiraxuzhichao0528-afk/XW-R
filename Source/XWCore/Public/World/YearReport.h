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
 * | 四栏（用户 11-11） | 今年急报、天下见闻、谕令进展、知悉；神谕牌放页头 |
 * | 今年急报 | 开着的突发案（处理完才能结束这一年，用户 11-08）；火山瞭望塔的「先知道」：有瞭望塔（`VolcanoWarningTurns`）的本国城，附近有活跃的火山 |
 * | 天下见闻 | 编年史里本国看得到的、这一年的、要布告的条目（`IsVisibleTo`、`ShouldNotice`：原来一条条弹的布告并进年报） |
 * | 谕令进展 | 这一年递上来的差事禀报；机构办了什么（第 188 问甲）：这一年结束、有经手人的差事按经手人一人一行（办成几件、没办成几件，下一行按种类数；在路上、一直做的、作罢的不算） |
 * | 知悉 | 这一年递上来、只有「知悉」一种诉求的奏章（不进案卷册，D7-3） |
 * | 页头 | 开着的神谕牌到第几次临世为止 |
 * | 犹格之国以外 | 只给犹格之国拼 |
 */

/** 今年急报 · 天下见闻 · 谕令进展 · 知悉 · 页头（神谕牌） */
enum class EYearReportColumn : uint8 { Urgent = 0, News, Orders, Inform, Header, Num };
XWCORE_API const TCHAR* GetYearReportColumnId(EYearReportColumn Column);

/** 年报的一行 */
struct FYearReportLine
{
	EYearReportColumn Column = EYearReportColumn::Inform;
	/** 一整句（`XW.Report` 打印用） */
	FString Text;
	/** 点了去哪：案的线号、城（没有为空） */
	int32 Case = INDEX_NONE;
	FCityHandle City;
	/** 给界面分开画的（C3 第 8 步）：标题、下一行一句（可空）、图标种类（Sudden · Volcano · News · Errand · Inform · Account）、地块（火山）、奏章 Id（知悉）、急不急 */
	FString Title;
	FString Sub;
	FName Icon;
	int32 Tile = INDEX_NONE;
	int32 Memorial = INDEX_NONE;
	bool bUrgent = false;
};

namespace XWYearReport
{
	/** 第 Turn 回合（那一年）的年报，按栏、栏里按先后；急报与神谕牌看现在。界面在推进以后看上一年：Turn = 现在 − 1 */
	XWCORE_API void Build(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FYearReportLine>& Out);
}
