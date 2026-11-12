// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FTile;

/**
 * ============================================================================
 * 吞舟渊与漂流（内容审核第 9 批，用户 11-12 定乙；分叉 A 甲、B 甲、C 甲、D 乙）
 * ============================================================================
 *
 * 带「卷走」（`ELandmarkEffect::SweepAway`）的天然神迹：
 *   - 站得上那片海的人（会航海、克苏鲁的人、会飞的）都走得进去；怪物进不去。寻路不避开它（AI 的人也会误入）。
 *   - 走进去的那一个人当场被卷到一处随机的远海（深海、没结冰、没有神迹、没人站、离吞舟渊至少 `SweepMinDistance` 格；
 *     随机用世界的「灾害」随机流，世界是确定的）。跟着他的人不跟着卷走。
 *   - 卷走时：移动力清零、「前往」清掉、外派工作撤掉、手上的差事作罢（一直做的那种收尾）。
 *
 * 落在站不住的海上（不会航海）就「漂流」：开一桩漂流差事（占着这个人，规则兜底不调他）；
 *   每年开头不花移动力，往最近的、站得上的陆地漂 `DriftPerYear` 格，挨到陆地就上岸、差事办成；
 *   漂着的每年恐惧 + `AdriftTerror`；不掉血、不死。本国点了航海（站得住了）当场不再困着。
 * ============================================================================
 */

/** 吞舟渊与漂流的参数（`Params.csv` 的 Abyss 段） */
struct FAbyssParams
{
	/** 卷走的落点离吞舟渊至少几格 */
	int32 SweepMinDistance = 15;
	/** 漂流每年漂几格 */
	int32 DriftPerYear = 3;
	/** 漂着的人每年恐惧加多少 */
	float AdriftTerror = 5.0f;
};

namespace XWAbyss
{
	/** 这一格是不是吞舟渊（带「卷走」的神迹） */
	XWCORE_API bool IsAbyssTile(const FTile& Tile);

	/** 刚走到一格之后调：是吞舟渊就把这个人卷走（怪物不卷）；卷走了返回 true */
	XWCORE_API bool SweepIfAbyss(FXWWorld& World, FPersonHandle Person);

	/** 这个人是不是正漂着 */
	XWCORE_API bool IsAdrift(const FXWWorld& World, FPersonHandle Person);

	/** 每回合开头（移动力重置、前往令走完之后，规则之前）：漂着的人往陆地漂、挨到了上岸 */
	XWCORE_API void TickAdrift(FXWWorld& World);
}
