// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 搬家（2.0 落地 B5-7，世界构造第九节第 3 问）
 * ============================================================================
 *
 * 住不下、没活干的人自己搬去本国有空的城：
 *   每年，住房满了或没空活的城，挑几个没事做的成年人（不是王、城主、官，没在办差事，
 *   不在楼里工作；先挑没分到活的，再挑耕地的、新来的先走），搬去本国走得最近、有住房也有空活的城。
 *   住房没满、只是空活不够时，只搬多出来的那几个没活的。
 *   每城每年最多搬走 `Relocation.MaxPerCityPerYear` 人。
 *
 * 真走过去（汇总第 26 条）：出城、开一桩「搬家」差事（Relocate，占着这个人），
 * 用「前往」令走到目标城旁边，到了进城、差事办成；一年走不到就分几年，路上算「今年在搬家」。
 * 路被挡住（前往令停了）下一年接着走；差事到期还没到就作罢，人留在地图上（规则兜底按没活回城）。
 *
 * 本国都满了（没有一座城有住房和空活），城主才派人去建新城（规则兜底 `DispatchSettler` 读 `CivHasRoom`）。
 * ============================================================================
 */

/** 搬家的参数（`Params.csv` 的 Relocation 段） */
struct FRelocationParams
{
	/** 每座城每年最多搬走几人 */
	int32 MaxPerCityPerYear = 2;
	/** 找新城的范围（格）：0 = 本国所有城，挑走得最近的 */
	int32 SearchRadius = 0;
};

namespace XWRelocation
{
	/** 这座城还能接几个人：住房剩的与空活剩的取小（空活 = 能耕的空格 + 楼里空的工作位 − 城里还闲着的成年人）；Incoming = 已经在路上要来的 */
	XWCORE_API int32 GetRoom(const FXWWorld& World, FCityHandle City, int32 Incoming = 0);

	/** 本国还有没有能接人的城（建城的触发：本国都满了才派人建城） */
	XWCORE_API bool CivHasRoom(const FXWWorld& World, FCivilizationHandle Civ);

	/** 他在不在搬家的路上 */
	XWCORE_API bool IsRelocating(const FXWWorld& World, FPersonHandle Person);

	/** 每回合开头（移动力重置、前往令走完之后，规则之前）：路上的人到了就进城、被挡了接着走；新的一年挑人出发 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
