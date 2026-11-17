// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * C3 第 17 步：外交（规格-17，样张 c3-flow/23-外交 第六版）。只读面板（面板层，框 left 112 · top 134 · 1366 × 740）：
 *   页头（红缎带「外交」、氛围句、已接触 · 交战 · 盟友）、两个页签（诸国 · 战事）、关闭。
 *   诸国：左边小关系图 + 一国一行（情报 · 主神 · 实力 · 关系签 + 态度签），最后一行迷雾；右边那一国的抬头与四块（关系 · 往来 · 使节与盟约 · 神与准神）。
 *   战事：左边本国交战中 · 停战中 · 别国之间三组；右边那一场的抬头与三块（目标与战果 · 盟友与附庸 · 这场仗的编年史）。
 * 局内只读：没有改世界的钮；对外的敕令只在临世谕令单里下。规格第九节 17-1 ~ 17-11 全部照甲。
 */
namespace XWC3Diplomacy
{
	enum class ETab : uint8 { Nations, Wars };
	/** 打开外交；Civ 设了就选它（战事页选本国与它的那一场） */
	void Open(ETab Tab = ETab::Nations, FCivilizationHandle Civ = FCivilizationHandle());
	/** 开发命令：按文明登记表下标选一国（INDEX_NONE = 列表第一国） */
	void OpenDev(ETab Tab, int32 CivIndex);
	/** 开发命令（截图用）：停在诸国页第一个「交战中」签的悬停上 */
	void DevHoverWar();
	/** 国的右键菜单（头一行「国名 · 主神 · 态度」─ 查看国家 ─ 在地图上显示首都 · 编年史）；第 11 步 XWC3Menus 落地后搬过去 */
	TSharedRef<class SWidget> CivMenu(FCivilizationHandle Civ);
	/** 国名链接（左键开外交选它，右键出上面那张菜单） */
	TSharedRef<class SWidget> CivLink(FCivilizationHandle Civ, bool bBig = false);
}
