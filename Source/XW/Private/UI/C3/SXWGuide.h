// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;

/**
 * C3 第 1 步 E4：第一次临世的教学（规格-01 第四节；样张 14，用户 11-15 第 50 问甲）。
 * 必走 3 步（压暗别处、只亮讲到的那一项、点完才能动）+ 第一次碰到才出的 3 条提示（不压暗、不拦操作，「知道了」之后不再出）。
 * 步骤是数据 `Content/XW/Data/Tutorial.csv`；「已经看过」记在本机设置（GameUserSettings），不进存档；
 * 「新手指引」开关这一步是控制台变量 `xw.ui.guide`（默认开），设置页第 23 步再接。
 * 外壳的控件用 Id 登记（Mark），教学表按 Id 找。
 */
namespace XWC3Guide
{
	/** 登记一个能被教学点亮的控件（Court.S1、Court.Uses、Court.End、Court.Oracle、Court.Bars、Court.Map） */
	void Mark(FName Id, const TSharedRef<SWidget>& Widget);
	/** 外壳打开：第一次临世（bForce = 不看）走必走的步里「开场时」的那几步 */
	void Start(bool bForce);
	/** 固定的几段走完、停在入口页：必走的「结束临世」那一步 */
	void OnHub();
	/** 走到了下一段：第一次时出提示 */
	void OnNextSegment();
	/** 必走的步正在进行（外壳别的操作不响应） */
	bool IsBlocking();
}
