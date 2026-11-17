// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 20 步：集市（规格-20 三之一，样张 c3-flow/26-集市 第四版）。只读面板框（left 112、top 134、1366 × 740）：
 *   页头（缎带「集市」、氛围句、本国在售 N 件 · 下一场拍卖会第 N 年年头）+ 两个页签：
 *   货单（全国一张，五组折叠：装备 · 理性之叶 · 宝图与图纸抄本 · 奇珍 · 战略资源；一件一行，城是一列）、
 *   拍卖会（左栏拍品按种类折叠，右栏选中那件的出价、本国出价来源、上一场）。局内只读，没有买卖、出价的钮。
 */
namespace XWC3Market
{
	/** Page 0 货单 · 1 拍卖会；Lot = 拍卖会页选中哪件（INDEX_NONE = 排第一的那件） */
	void Open(int32 Page = 0, int32 Lot = INDEX_NONE);
}
