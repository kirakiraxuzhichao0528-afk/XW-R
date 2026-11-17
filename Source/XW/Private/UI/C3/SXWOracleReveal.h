// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 7 步：神谕恩赐揭晓（规格-07，样张没画，照 31 揭晓弹卡的竖卡 + 三张扣着的小牌拼，7-1 甲）。
 * 手上的神谕牌完成的那一刻弹一张竖卡（卡片层，背后压暗）：这张牌、四个花色、缎带「恩赐」、犹格一句、「完成：花色 · 项」，
 *   下面三张扣着的小牌一张张左键翻开（Enter 依次翻）：尊敬 · 神性（实发的数，7-3 甲）· 奖池那一件（没给出写「无」）。
 * 局内只读，恩赐在完成时规则已经发了。揭过没有记在本机（7-4 甲：存档局种子 + 第几次临世 + 完成回合），不进存档。
 */
namespace XWC3OracleReveal
{
	/** 手上那张牌完成了、还没揭过就弹（C3 发完每条指令后、年报之前调；7-2 甲） */
	void MaybeShow();
	/** 有没有完成了还没揭过的牌（年报先让它出） */
	bool Pending();
	/** 开发命令 XW.UI.Show OracleReveal：手上那张已完成的牌照实数演一次（不管揭过没有）；没有就打日志 */
	void ShowForDev();
	/** 开发命令 XW.UI.Show OracleRevealFlip：翻开下一张（截图用，翻完不关） */
	void DevFlip();
}
