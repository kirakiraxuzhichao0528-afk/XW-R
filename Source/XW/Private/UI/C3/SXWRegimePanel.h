// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 14 步：教廷（规格-14，样张 c3-flow/22-教廷 第四版）。只读面板（Panel 层，left 112、top 134、1366 × 740）：
 *   页头「教廷」+ 氛围字 + 读数（正统性 · 恩威恨 · 集权 · 圣职）、三个页签（机构与神官 · 国策 · 朋党与领主）。
 *   机构与神官：十二阶竖轨 + 选中机构的抬头与折叠块（设立效果 · 本机构神官 · 王庭 · 各城城主 · 年度职责（含对账小表））。
 *   国策：国策槽一行 + 九组。朋党与领主：王与储君、朋党（不满条）、领主（按截留 / 不驻城与爵等）。
 * 局内只读：任免、立撤国策、减免、宽宥、封爵都在临世的谕令单。游戏流程不改：只在开发命令 XW.UI.Show Regime 打开（导航入口第 10 步）。
 */
namespace XWC3Regime
{
	/** 打开：Page 0 机构与神官 · 1 国策 · 2 朋党与领主；Institution 设了就选中它（年度职责默认展开） */
	void Open(int32 Page = 0, FName Institution = NAME_None);
	void Close();
}
