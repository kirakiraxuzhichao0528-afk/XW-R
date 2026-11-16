// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"
#include "UI/C3/XWC3Widgets.h"

class SWidget;
class SXWCourtShell;
struct FDocCase;
struct FKeyEvent;

/**
 * C3 第 3 步：呈册（规格-03，样张 c3-flow/03-呈册）。临世第二段放在外壳中间（S8）：
 *   案台背景；左上内殿执事长（头像、名牌、撕边羊皮纸上一句话；右键出人的菜单）；案上扇开一排祈愿牌（悬停出摘要卡，左键出全文）；
 *   右下主钮「收下祈愿」= 走到下一段（CourtNext）。只看不决定（处理在议事会、召见、批阅文书）。
 */
namespace XWC3Memorials
{
	/** 呈册那一段的页（外壳在这一段时放进中间）；这次没有祈愿时返回「无事」页由外壳自己出 */
	TSharedRef<SWidget> MakePage(const TWeakPtr<SXWCourtShell>& Shell);
	/** 呈册段、有祈愿：这一页管右下主钮与键位，栏画空位 */
	bool OwnsMain();
	/** 一份祈愿的摘要卡（标题「短名 · 主题」，三行：呈报人 · 内容 · 附带敕令）；扇面与祈愿栏共用 */
	XWC3::FTipContent CaseTip(const FDocCase& Case);
	/** 开发命令：停在第一份上（截图用） */
	void DevHoverFirst();
}

