// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;

/**
 * C3 第 9 步：常驻层（规格-09，样张 c3-flow/10 页头 + _shared/alerts-y6）。这一步只有页头与警报行；第 10 步往里加左侧导航、祈愿栏、世界动向、权能栏、结束这一年。
 *   页头：年份格 + 临世与神谕 · 金币（±上一年、私库）· 神性 · 科技 · 外神，每格悬停出明细（9-1 ~ 9-7 甲）；
 *   三种样子：大地图六格；只读面板开着四格（不带增减）；年报开着两格（9-3 甲）；临世里不画（外壳自己的顶条）。
 *   警报行：页头下方正中，`XWAlerts::Collect` 一类一个，左键去、右键「忽略这一条」（记在本次运行，件数变多再出，9-8 甲）。
 * 打开时把旧顶栏藏起，关了恢复（9-11 甲）。
 */
namespace XWC3Hud
{
	enum class EMode : uint8 { Auto, Full, Compact, Report };

	/** 打开常驻层（挂在 SXWLayerHost 的 Resident）；Mode 不是 Auto 时页头固定成那个样子（截图用） */
	void Open(EMode Mode = EMode::Auto);
	void Close();
	bool IsOpen();
	/** 常驻层的根（第 10 步往里加块） */
	TSharedPtr<SWidget> GetRoot();
	/** 左侧导航一项怎么打开（各面板那一步登记；没登记的灰着写「第 N 步」）。Item：Report · Person · Church · Diplomacy · Stars · Errands · Market · Chronicle */
	void SetNavHandler(FName Item, FSimpleDelegate Open);
	/** 「结束这一年」被按（钮、Enter、旧网页结束回合）：临世或别的页开着不走；该开临世出进入提醒；有突发不走；否则结束这一年 */
	void PressEndYear();
	/** 地图左键 / 右键（控制器转来，C3 第 11 步）：在选权能目标或万门归一时用掉这一下；右键没在选就出右键菜单 */
	void OnMapClicked(int32 Tile);
	void OnMapRightClick(int32 Tile);
	/** 正在瞄权能或万门归一选片（这时左键地图归权能，不开面板） */
	bool IsAiming();
	/** 世界动向加一条（年里新发生的，如放大招；过年清空，10-3 甲） */
	void PushFeed(const FText& Line, int32 Tile);
}
