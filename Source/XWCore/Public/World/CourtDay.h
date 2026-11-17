// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 临世（御前日；2.0 落地 C1-1，2026-11-11；卡 COURT/御前日与召见）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 日历 | 一回合一年，`Aging.TurnsPerCourt`（5）年一次临世：第 1、6、11…… 回合开头（结算之前）有一次临世；从回合数现算，不存 |
 * | 段 | `CourtSegments.csv`：神谕 → 宫务大臣呈册 → 议事会三段固定；密室小议、召见、批阅文书、密令可选、不分先后（用户 11-11）；「用印」省掉，该盖章的当场盖；立了那个机构才有那一段 |
 * | 一次临世 | 犹格之国在该开临世的回合开一次（`Begin`，前置 `IsCourtDue`），固定三段照次序走，之后可选的四样随便去（`GoTo`），「结束临世」（`Finish`，结束前看还有几卷没处理 `CountUnhandled`）就散；托管一段段走完（`Next`）；第一次临世是犹格口吻的教学（汇总第 16 条） |
 * | 存 | 世界一段 `Court`（这是第几次临世、走到哪一段、这次临世用了几次敕令与召见） |
 * | 托管 | 托管时（长跑、现在的游戏里）规则替主角把一次临世按段走完（C1-10 托管临世接着往里加事） |
 */

/** 段表的一行 */
struct FCourtSegmentDef
{
	FName Id;
	int32 Order = 0;
	/** 立了这个机构才有这一段（NAME_None = 开局就有） */
	FName Requires;
	/** 这一段一次临世能用几次的参数名（NAME_None = 不限） */
	FName Limit;
	/** 第一次临世这一段的教学文字键 */
	FName Tutorial;
	/** 固定次序的三段之一（其余可选、不分先后；用户 11-11） */
	bool bFixed = false;
	/** 文字表 `CourtSegments.<Id>.Name` */
	FString DisplayName;
};

/** 一次临世走到哪了（世界一段，存档） */
struct FCourtSession
{
	/** 最近开的是第几次临世（0 = 还没开过） */
	int32 CourtNo = 0;
	/** 正在第几段（这次临世开着的段里的下标）；INDEX_NONE = 不在临世里 */
	int32 Segment = INDEX_NONE;
	/** 这次临世用了几次敕令、几次召见 */
	int32 EdictsUsed = 0;
	int32 SummonsUsed = 0;
	/** 两次临世之间为突发的事召见：哪一年、这一年召见了几位（C1-7） */
	int32 SummonYear = 0;
	int32 SummonsThisYear = 0;

	friend FArchive& operator<<(FArchive& Ar, FCourtSession& S)
	{
		Ar << S.CourtNo << S.Segment << S.EdictsUsed << S.SummonsUsed << S.SummonYear << S.SummonsThisYear;
		return Ar;
	}
};

namespace XWCourtDay
{
	/** 这一回合在日历上的位置 */
	struct FCalendar
	{
		int32 Year = 1;
		int32 CourtNo = 1;     // 第几朝
		bool bCourtBefore = true;   // 这一回合开头（结算之前）有一次临世
	};

	XWCORE_API FCalendar GetCalendarOfTurn(const FXWWorld& World, int32 Turn);
	/** 当前回合开头有临世（不管开没开） */
	XWCORE_API bool IsCourtTurn(const FXWWorld& World);
	/** 当前回合该开临世、还没开（`bCourtBefore` 且这一次还没开过；`Begin` 的前置，C3 10b） */
	XWCORE_API bool IsCourtDue(const FXWWorld& World);

	XWCORE_API const TArray<FCourtSegmentDef>& GetAllSegments();
	/** 这一国现在开着的段（机构立了的），表序 */
	XWCORE_API void GetSegments(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FCourtSegmentDef*>& Out);

	/** 犹格之国是不是正在临世里 */
	XWCORE_API bool IsInCourt(const FXWWorld& World);
	/** 现在在哪一段（不在临世里返回 nullptr） */
	XWCORE_API const FCourtSegmentDef* GetCurrentSegment(const FXWWorld& World);
	/** 这是不是第一次临世（教学，汇总第 16 条） */
	XWCORE_API bool IsTutorial(const FXWWorld& World);

	/** 该开临世的回合、这一次还没开过（`IsCourtDue`）：开一次临世，从第一段开始，次数清零；开了返回 true */
	XWCORE_API bool Begin(FXWWorld& World);
	/** 不看日历开一次临世（场景、开发命令用；Begin 也走它）：第几次临世 +1、从第一段起、次数清零、呈册、神谕抽牌 */
	XWCORE_API void Open(FXWWorld& World);
	/** 去一样可选的段（固定的三段走完以后，可选的随便去；用户 11-11）；去不了返回 false */
	XWCORE_API bool GoTo(FXWWorld& World, FName Segment);
	/** 还开着、没被压下的案有几卷（「结束临世」前提醒） */
	XWCORE_API int32 CountUnhandled(const FXWWorld& World);
	/** 结束临世：散朝，开着的案按诉求走默认走向 */
	XWCORE_API void Finish(FXWWorld& World);
	/** 走到下一段；走完了临世就散，返回 false */
	XWCORE_API bool Next(FXWWorld& World);
	/** 指令 CourtNext 的检查：在临世里、现在是固定的段（可选的四样里没有「下一段」，去别处用 GoTo、散朝用 EndCourt）；不能走时 OutWhy 写原因 */
	XWCORE_API bool CanNext(const FXWWorld& World, FString* OutWhy = nullptr);
	/** 指令 CourtGoTo 的检查：段存在、立了它要的机构、是可选的、固定的三段已走完；不能去时 OutWhy 写原因 */
	XWCORE_API bool CanGoTo(const FXWWorld& World, FName Segment, FString* OutWhy = nullptr);
	/** 这一回合的临世在哪一年之后（临世不占年份，用户 11-12）：开局第 1 回合是 0（第 1 年之前），之后是第 N 年与第 N+1 年之间的 N。读当前回合的历法，开发命令在日历外多开的临世也对得上 */
	XWCORE_API int32 GetYearBeforeCourt(const FXWWorld& World);
}
