// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 15 步：差事（规格-15，样张 c3-flow/24-差事 第五版）。只读面板（Panel 层，left 112、top 134、1366 × 740），不分页签：
 *   左栏三组（敕令差事 · 机构年度职责 · 近 5 年已完成，后者按年再分），右栏选中那一桩：抬头、进度（分段条）、承办与做法、线索（有才出）、
 *   金额、出处；已完成的换成结果。右键一桩：查看差事 · 血脉牵引（亚当在囚时能按：权能，发 YogFate）· 查看承办人 · 查看目标 · 查看出处。
 * 游戏流程不改：只在开发命令 XW.UI.Show Errands [差事 Id] 打开（导航入口第 10 步）。
 */
namespace XWC3Errands
{
	/** 打开；Errand 设了就选中它（INDEX_NONE = 敕令差事组排第一的那一桩） */
	void Open(int32 Errand = INDEX_NONE);
	void Close();
}
