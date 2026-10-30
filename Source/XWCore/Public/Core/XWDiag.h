// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 长跑诊断：分阶段计时与玩法计数（第一版落地 L8c1-3、L8c1-4，2026-10-26 用户定）
 * ============================================================================
 *
 * 只给长跑用（`XW.Sim.Run` 开、跑完关）；平常关着，计时与计数都只判断一下开关就返回。
 * 只记不写：不碰世界状态、不取随机数，开着关着长跑结果一样。
 *
 *   · 计时：`XW_DIAG_SCOPE("名字")` 记这一段花了多久、调了几次；`XW_TICK(调用)` 把一行系统调用包起来记（名字就是那行代码）。
 *   · 计数：`XWDiag::Count(类别, Id, 文明下标)` 记某件事发生了一次（覆盖表读，见 `World/SimStats`）。
 * ============================================================================
 */
namespace XWDiag
{
	XWCORE_API bool IsOn();
	/** 开 / 关；开的时候清掉之前的计时与计数 */
	XWCORE_API void SetOn(bool bOn);

	// --- 计时 ---

	XWCORE_API void AddTime(const TCHAR* Name, double Seconds);

	/** 现在在哪一段计时里（最里层的 `XW_DIAG_SCOPE` 名字；不在任何一段里是空） */
	XWCORE_API const TCHAR*& CurrentScopeRef();

	struct FScope
	{
		const TCHAR* Name;
		const TCHAR* Parent;
		double Start;
		explicit FScope(const TCHAR* InName) : Name(InName), Parent(CurrentScopeRef()), Start(IsOn() ? FPlatformTime::Seconds() : -1.0) { CurrentScopeRef() = InName; }
		~FScope() { CurrentScopeRef() = Parent; if (Start >= 0.0) { AddTime(Name, FPlatformTime::Seconds() - Start); } }
	};

	/** 记一次「Callee 是在哪一段计时里被调的」（`[XW.Perf]` 里列调它最多的几段；性能取样用，L9c） */
	XWCORE_API void CountCaller(const TCHAR* Callee);

	/** 打一截 `[XW.Perf]`：这 `Turns` 回合里每回合平均花多少毫秒、调几次，最贵的 `Top` 项；打完清零 */
	XWCORE_API void DumpTimes(int32 Turn, int32 Turns, int32 Top = 30);

	// --- 计数 ---

	struct FCount
	{
		int32 Total = 0;
		/** 文明下标（`FCivilizationHandle::Index`）→ 次数；不属于哪国的记在 INDEX_NONE */
		TMap<int32, int32> ByCiv;
	};

	XWCORE_API void Count(FName Category, FName Id, int32 CivIndex);
	/** 类别 → Id → 次数 */
	XWCORE_API const TMap<FName, TMap<FName, FCount>>& GetCounts();
}

#define XW_DIAG_SCOPE(Name) XWDiag::FScope PREPROCESSOR_JOIN(XWDiagScope, __LINE__)(TEXT(Name))
#define XW_TICK(Call) do { XW_DIAG_SCOPE(#Call); Call; } while (0)
