// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 20 步：探索点与神迹（规格-20 三之二，样张 c3-flow/31-探索点与神迹 第二版）。只读面板框（left 112、top 134、1366 × 740），不分页签：
 *   左栏三组折叠（神迹 · 落叶之地 · 树根与残骸），右栏选中那一处的详情（战况、守卫、宝藏、对周边；探查、收获；树根的两栏抉择）。局内只读。
 */
namespace XWC3Explore
{
	/** 打开并选中一处神迹探索点（INDEX_NONE = 神迹组排第一的那一处） */
	void Open(int32 SiteId = INDEX_NONE);
	/** 打开并选中这一格的落叶之地 */
	void OpenLeaf(int32 Tile);
	/** 打开并选中树根 */
	void OpenRoot();
}
