// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 21 步：时代横幅（规格-21 三之一 A1 ~ A10；样张没画，照 15 结局第一屏的版式拼）。模态层全屏：小字「新 时 代」、大字某时代、
 * 紫色一句（占位）、胶囊「第 N 年」、最先升到某阶的人（众神时代写同时在世的准神）、下一个时代还差几人、这个时代的星 N 颗 · 星位图 ›、「继续」。
 * 一局每个时代一次（界面自己记，不进存档）；不自己淡出，按「继续」/ Enter / 左键空处才关（21-9 甲）。
 * 出的时机：结束这一年的结算之后最先出，再接大事卡、年报（21-1 甲，`XWC3EventCards::Show` 开头问 `IsDue`）。
 */
namespace XWC3EraBanner
{
	/** 这一年（Turn 回合的结算）进了新时代、还没出过横幅；远古不出 */
	bool IsDue(int32 Turn);
	/** 出现在这个时代的横幅（记成出过）；关了调 OnClosed */
	void Show(FSimpleDelegate OnClosed = FSimpleDelegate());
	/** 开发命令：XW.UI.Show EraBanner [Ancient / Classical / Steam / Gods]（默认现在的时代；没进过打日志；不改世界、不记出过） */
	void ShowDev(const FString& Era);
	bool IsOpen();
}
