// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 家族：婚配（重做落地第 2 步 2b；卡片 LAND.Family）
 * ============================================================================
 *
 * 血缘、婚姻的数据与读写口在亲属（`World/Kin.h`）；这里是「谁和谁结婚、什么时候离婚」的规则：
 *   每年年头（人际、立场、淡忘之后）：每座城里成年、未婚、不是近亲的市民配对 —— 恋人先配（双方爱慕取小的高的先），
 *   没有恋人的、双方好感都到 MarryAffectionLine 也配（搭伙过日子）；同性可婚（不生孩子，2c）。主角不参加自动配对。
 *   再看已婚的：任一方对另一方好感低于 DivorceAffectionBelow，并且厌恶到 DivorceDislikeLine 或仇恨到 DivorceHatredLine，就离婚。
 *   赐婚（指令 `ArrangeMarriage`）：王指定本国两人结婚，走听令（按被赐婚的第一个人判），算政治联姻。
 * 结婚、离婚发世界事件（Married / Divorced），喜悦、好感走人际的事件表。精英由大模型定婚事在第 7 步。
 * ============================================================================
 */

/** 家族的数值（`Params.csv` 的 Family 段） */
struct FFamilyParams
{
	/** 多少岁成年（2026-10-18 用户定 16，2 回合 1 岁） */
	int32 AdultAge = 16;
	/** 没有恋人时，双方好感都到这里也配（搭伙过日子，用户定甲） */
	float MarryAffectionLine = 40.0f;
	/** 离婚：任一方好感低于这个，并且厌恶到 / 仇恨到下面的线（用户定甲） */
	float DivorceAffectionBelow = 10.0f;
	float DivorceDislikeLine = 50.0f;
	float DivorceHatredLine = 30.0f;
};

namespace XWFamily
{
	/** 成年了吗 */
	XWCORE_API bool IsAdult(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 两人能不能结婚：都活着、不是怪物、成年、都没有现任配偶、不是同一个人、不是近亲（三代以内）。
	 * 不能时 OutWhy 写原因 Id：Gone / NotAdult / Married / SamePerson / CloseKin
	 */
	XWCORE_API bool CanMarry(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName* OutWhy = nullptr);

	/** 结婚并发世界事件「结婚」（bArranged = 赐婚，算政治联姻） */
	XWCORE_API bool Wed(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bArranged, FName Reason);

	/** 每年年头：各城配对，再看要不要离婚 */
	XWCORE_API void TickYear(FXWWorld& World);
}
