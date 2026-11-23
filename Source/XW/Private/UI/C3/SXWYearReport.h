// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 年报（规格-08，样张 c3-flow/11-年报 第二版）。居中一张窄卷（600 宽，整页层，两侧露地图）：
 *   红缎带「第 N 年年报」、四个读数（下一次临世 · 神谕 · 神性 ±N · 金币 ±N，后两个悬停按来源列正负）、
 *   四个分页（紧急事项 · 敕令进展 · 世界大事 · 一般奏报），一页一类、一行一件；左键一行去那件事；底行突发件数 · 页码圆点 · 关闭。
 *   右侧画祈愿栏，只放开着的突发。局内只读。
 * 入口：推进一年后在大事卡之后自动弹（GameMode）；常驻层导航「年报」、编年史页的年报链接。
 */
namespace XWC3YearReport
{
	/** 打开第 Turn 回合那一年的年报（INDEX_NONE = 上一年，同 XW.Report）；手上的神谕牌年里完成了还没揭过的先弹揭晓 */
	void Open(int32 Turn = INDEX_NONE, FSimpleDelegate OnClosed = FSimpleDelegate());
	/** 上一次打开的是哪一回合的年报（常驻层导航「年报」的红点；没打开过 INDEX_NONE） */
	int32 LastOpenedTurn();
	/** 开发命令（截图用）：切到第几页（0 紧急事项 · 1 敕令进展 · 2 世界大事 · 3 一般奏报） */
	void DevPage(int32 Page);
}
