// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * 御前日的日历（2.0，2026-11-04；卡 DevDocs/2-Systems/COURT/御前日.md）。
 * 一回合一个月，`Aging.TurnsPerCourt` 回合一朝：第 1、4、7…… 回合是御前日。全部从回合数现算，不存。
 * 保留：御前日流程定下来以后用，现在没有调用方。
 */
namespace XWCourtDay
{
	/** 这一回合在日历上的位置 */
	struct FCalendar
	{
		int32 Year = 1;
		int32 Month = 1;
		int32 CourtNo = 1;     // 第几朝
		bool bCourtDay = true;
	};

	XWCORE_API FCalendar GetCalendar(const FXWWorld& World);
	XWCORE_API FCalendar GetCalendarOfTurn(const FXWWorld& World, int32 Turn);
}
