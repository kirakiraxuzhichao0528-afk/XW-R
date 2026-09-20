// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

/**
 * ============================================================================
 * ⭐⭐ 事件布告卡片（NB.1）—— 屏幕正中的那个文本盒子
 * ============================================================================
 *
 * 【⭐ 用户原话】「一个文本盒子，用来告知玩家信息，需要**出现在屏幕中央**」
 *
 * 【⭐ 形态】（2026-09-20 用户定：模态）
 *
 *   全屏压暗 + 居中面板 + 标题 + 正文 + 「知道了」。
 *   ⚠️ **要点确认才关** —— ⭐ 开局那条屏障必须被读到，不能几秒后自己飘走。
 *
 * 【⭐ 排队】⚠️ 一次只显示一条。剩下的排在后面，右下角显示「1 / 3」。
 *   ⚠️ 队列本身**不在这个控件里** —— ⭐ 它在 `AXWDemoPlayerController`，
 *      这里只负责画当前这一条、并在点了之后回调。
 *
 * 【⚠️ Esc 被这里吃掉】⭐ 不能让它掉进暂停菜单 ——
 *   ⚠️ 玩家按 Esc 的意思是「关掉眼前这个东西」，不是「打开另一个」。
 *
 * 🔗 日志面板是 NB.2（⭐ 用户定：**只做 L 键**，不动暂停菜单）。
 * ============================================================================
 */
class XW_API SXWNoticeCard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWNoticeCard) {}
		SLATE_ATTRIBUTE(FText, Title)
		SLATE_ATTRIBUTE(FText, Body)
		/** ⭐ 队列里的第几条 / 共几条；⚠️ 总数 ≤ 1 时不显示 */
		SLATE_ATTRIBUTE(int32, Index)
		SLATE_ATTRIBUTE(int32, Total)
		/** 点「知道了」/ 按 Enter · 空格 · Esc */
		SLATE_EVENT(FSimpleDelegate, OnDismiss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TAttribute<int32> Index;
	TAttribute<int32> Total;
	FSimpleDelegate OnDismiss;
};
