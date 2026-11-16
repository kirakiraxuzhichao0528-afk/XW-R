// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"

class SWidget;
class SXWCourtShell;
struct FKeyEvent;

/**
 * C3 第 2 步：神谕（规格-02，样张 c3-flow/02-神谕）。临世第一段「神谕」放在外壳中间（S8）：
 *   第一屏结算上一张（完成：火漆 + 恩赐；未完成：暗火漆 + 惩罚，不满条上红的那截是这次涨的）；
 *   第二屏出新牌（大牌 + 四个花色圆托，悬停出做法与犹格的话；「换一张」发 SwapOracle，「确认」走到下一段 CourtNext）。
 * 顶条神谕入口（S3）左键开神谕浮层：小牌 + 四个花色各一行 + 期限与不满。
 */
namespace XWC3Oracle
{
	/** 神谕那一段的页（外壳在这一段时放进中间） */
	TSharedRef<SWidget> MakePage(const TWeakPtr<SXWCourtShell>& Shell);
	/** 现在是哪一屏：0 = 不在神谕段或这次没有牌（外壳照常）、1 = 结算上一张、2 = 出新牌 */
	int32 Screen();
	/** 这一页自己管右下主钮与键位（外壳把自己的「继续」和键位收起） */
	bool OwnsMain();
	/** 外壳转来的键：Enter 继续 / 确认，R 换一张 */
	FReply OnKey(const FKeyEvent& E);
	/** 顶条神谕入口左键：神谕浮层（卡片层；Esc 或点别处关） */
	void ShowOverlay();
	/** 开发命令：结算再看一遍（XW.UI.Show Oracle）；跳过结算、第二屏停在第一个亮的花色上（XW.UI.Show OracleHover，截图用） */
	void ResetSeen();
	void DevHoverFirstLit();
}
