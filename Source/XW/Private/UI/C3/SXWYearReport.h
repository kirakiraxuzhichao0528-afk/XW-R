// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 8 步：年报（规格-08，样张 c3-flow/11-年报 第二版）。居中一张窄卷（600 宽，整页层，两侧露地图）：
 *   红缎带「第 N 年年报」、四个读数（下一次临世 · 神谕 · 神性 ±N · 金币 ±N，后两个悬停按来源列正负）、
 *   四个分页（紧急事项 · 敕令进展 · 世界大事 · 一般奏报），一页一类、一行一件；左键一行去那件事；底行突发件数 · 页码圆点 · 关闭。
 *   右侧画祈愿栏，只放开着的突发（8-5 甲）。局内只读。
 * 游戏流程没接：推进一年后照旧弹旧网页年报；这一页只在开发命令打开（自动弹是 10b 接流程）。
 */
namespace XWC3YearReport
{
	/** 打开第 Turn 回合那一年的年报（INDEX_NONE = 上一年，同 XW.Report）；手上的神谕牌年里完成了还没揭过的先弹揭晓（7-2 甲） */
	void Open(int32 Turn = INDEX_NONE, FSimpleDelegate OnClosed = FSimpleDelegate());
	/** 上一次打开的是哪一回合的年报（常驻层导航「年报」的红点，10-4 甲；没打开过 INDEX_NONE） */
	int32 LastOpenedTurn();
	/** 开发命令（截图用）：切到第几页（0 紧急事项 · 1 敕令进展 · 2 世界大事 · 3 一般奏报） */
	void DevPage(int32 Page);
}
