// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SBox;

/**
 * ============================================================================
 * 工坊（WS.3，2026-09-19 用户定）
 * ============================================================================
 *
 * ⚠️⚠️ **不叫「创意工坊」**（用户 2026-09-19 改名）——
 *    ⭐ 那个词在 Steam 语境里是**联网分享 MOD**，
 *    ⚠️ 而本作**纯单机、不做联机架构**（决策记录 · 项目定位）。
 *       玩家点进去只看到本地捏人，会觉得东西没做完。
 *
 * 【布局】左侧一条竖排选项 + 右侧内容区。
 *   ⚠️ 与主菜单的「标题居中、按钮横排」不同是**刻意**的：
 *      ⭐ 主菜单是入口，工坊是二级页，竖排更适合将来加条目。
 *
 * 【⭐ 只放「角色制作」一项】（用户 2026-09-19 定）
 *   ⚠️⚠️ **不摆一列点不动的置灰按钮** —— ⭐ 这个工程里反复出现同一条判断：
 *      「一个永远不成立的东西比没有更误导人」
 *      （删 `bOffstage`、删「消灭」手段、不给外观留空字段都是它）。
 *   ⭐ 后续内容用**一行注脚**交代，不占一个假按钮的位置。
 *
 * 【⚠️ 点「角色制作」要换关卡】
 *   捏人要 3D 舞台（`L_XWMakerStage`），⭐ 而这里是前端关卡 `L_XWFront`。
 *   ⚠️ 所以这一页**只抛事件**，切关卡由前端 PlayerController 做 ——
 *      与「新游戏」是同一条路子（本页不认识关卡，也不该认识）。
 * ============================================================================
 */
class XW_API SXWWorkshopPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWWorkshopPage) {}
		/** 点了「角色制作」—— ⚠️ 由宿主切到捏人台 */
		SLATE_EVENT(FSimpleDelegate, OnOpenCharacterMaker)
		/** 返回主菜单 */
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	/** 竖排里的条目。⏳ 现在只有一项 —— 加条目就加在这里 */
	enum class EEntry : uint8
	{
		CharacterMaker,

		Num
	};

	TSharedRef<SWidget> BuildSidebar();
	TSharedRef<SWidget> BuildContent() const;

	void SelectEntry(EEntry Entry);

	EEntry Selected = EEntry::CharacterMaker;

	TSharedPtr<SBox> ContentHost;

	FSimpleDelegate OnOpenCharacterMaker;
	FSimpleDelegate OnClose;
};
