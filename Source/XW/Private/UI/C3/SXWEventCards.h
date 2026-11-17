// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 10 步：大事弹卡（规格-10 第三节之二，样张 c3-flow/12）。竖卡一张一件（弹卡层，背后压暗）：
 *   缎带标题（红：本国的损失与战事；紫：神、外神、末日；好事暂用红缎带，没有金缎带贴图）、编年史那一句、三四行栏（规则拼得出的才画，10-5 甲）、
 *   「查看位置」（镜头移过去，卡缩到左边）·「继续」；卡下「第 i / n 张 · 看完出第 N 年年报」。
 * 来源 `XWChronicle::GetUrgentFor`。流程没接时只在开发命令打开；10b 接到「结束这一年 → 大事卡 → 年报」。
 */
namespace XWC3EventCards
{
	/** 出第 Turn 回合的大事队列（INDEX_NONE = 上一回合）；看完调 OnDone（没有大事直接调）。返回有几张 */
	int32 Show(int32 Turn = INDEX_NONE, FSimpleDelegate OnDone = FSimpleDelegate());
	/** 开发命令：取最近一条那一种的编年史出一张（截图用） */
	void ShowOne(FName Card);
	bool IsOpen();
}
