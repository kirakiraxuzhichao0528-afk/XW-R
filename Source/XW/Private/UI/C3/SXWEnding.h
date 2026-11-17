// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 25 步：结局与本朝史（规格-25，样张 c3-flow/15-结局）。整页层两屏：
 *   结局横幅（结 局 · 结局名 · 一句氛围字 · 第 N 年 / 时代 / 第 N 次临世 · 本朝史 · 留在地图 · 读档 · 返回主菜单）；
 *   本朝史（按时代折叠，一行「年 · 类别 · 事」，读 XWStoryEngine::GetReignRows）与这一局的世界（分组折叠，读 GetWorldSummary）。
 * 世界已结束时读真实结局；没结束时按给的 Cause 预览，不改世界。
 */
namespace XWC3Ending
{
	/** Cause 空 = 世界已结束就用真实结局，没结束预览 YogMadness；bHistory = 直接开第二屏 */
	void Open(FName Cause, bool bHistory);
	void Close();
	bool IsOpen();
}
