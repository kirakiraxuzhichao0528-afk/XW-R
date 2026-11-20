// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"

class SWidget;
class SXWCourtShell;
struct FKeyEvent;

/**
 * C3 第 1 步：临世外壳中间的页（规格-01 S8、S9）。
 * 入口页（样张 05 第一屏）：固定的几段走完停在这里——批阅文书、召见、密室小议、密令一项一行，最下「结束临世」；
 * 各段的页这一步是占位页（大字写段名，一行小字「这一段的页在第 N 步做」），这一段没有事时是真的「无事」页；
 * 可选的四样的页左上一条切换：返回 + 四个小图标。
 */
namespace XWC3CourtHub
{
	TSharedRef<SWidget> MakeHub(const TWeakPtr<SXWCourtShell>& Shell);
	TSharedRef<SWidget> MakeSegmentPage(const TWeakPtr<SXWCourtShell>& Shell, FName Segment, bool bOptional);
	/** 可选阶段子页左上那一条切换：返回 + 四个小图标（Segment 那一格亮）；批阅文书等真页也用 */
	TSharedRef<SWidget> MakeSwitchStrip(const TWeakPtr<SXWCourtShell>& Shell, FName Segment);
	/** 空状态（「无事」）：各页同一套样子——画面正中一行大字 + 一句说明（巡检 F5：Docs、DocsYear 原来各写各的） */
	TSharedRef<SWidget> MakeEmptyState(const FText& Title, const FText& Line);
	/** 殿堂背景（bg/hall）+ 盖掉面板以下那道门拱的两道金竖线：入口页与召见 / 密室小议选人页共用 */
	TSharedRef<SWidget> MakeHallBackdrop();
	/** 入口页的键：上下选、Enter 进 */
	FReply OnHubKey(const FKeyEvent& E);
}
