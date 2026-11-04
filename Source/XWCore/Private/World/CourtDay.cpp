// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CourtDay.h"

#include "World/XWWorld.h"

namespace XWCourtDay
{

FCalendar GetCalendarOfTurn(const FXWWorld& World, int32 Turn)
{
	const int32 PerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
	const int32 PerCourt = FMath::Max(1, World.AgingParams.TurnsPerCourt);
	const int32 Index = FMath::Max(0, Turn - 1);   // 第 1 回合是开局的第 1 年 1 月，也是第 1 朝
	FCalendar C;
	C.Year = Index / PerYear + 1;
	C.Month = Index % PerYear + 1;
	C.CourtNo = Index / PerCourt + 1;
	C.bCourtDay = Index % PerCourt == 0;
	return C;
}

FCalendar GetCalendar(const FXWWorld& World)
{
	return GetCalendarOfTurn(World, World.GetCurrentTurn());
}

} // namespace XWCourtDay
