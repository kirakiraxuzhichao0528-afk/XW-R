// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 1 步：临世外壳之外的三张（规格-01 第四节 E1 ~ E3）。
 * E1 进入临世提醒（样张 01）：第 N 次临世、上一张神谕完成没有、祈愿几份（急几份）；「进入临世」「先看地图」。
 * E2 结束临世确认（样张 09 第一屏）：还有没处理的祈愿时，一份一行写不处理会怎样（照 CaseAsks.csv 的 Default，金 = 不算坏、红 = 坏）。
 * E3 年份横幅（样张 09 第二屏）：结束临世之后，「第 N 年 · 临世结束」+ 四个小读数，停 3 秒自己淡出或左键关。
 * 流程接上以前（第 91 问甲）都由开发命令打开：XW.UI.Show CourtEntry / CourtEnd / CourtBanner。
 */
namespace XWC3CourtDialogs
{
	void ShowEntry();
	/** 「结束临世」：有没处理的先确认，没有直接散朝、出横幅 */
	void ShowEndConfirm();
	void ShowBanner();
}
