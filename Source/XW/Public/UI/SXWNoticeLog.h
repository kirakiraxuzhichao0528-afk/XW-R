// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

#include "Game/XWNoticeLog.h"

/**
 * ============================================================================
 * ⭐⭐ 布告日志面板（NB.2）—— 「**并且保留日志**」的那一半
 * ============================================================================
 *
 * 【⭐ 入口只有 L 键】（2026-09-20 用户定：「L 键 只要快捷键别动暂停菜单」）
 *   ⚠️ 暂停菜单**不加这一页**。
 *
 * 【⭐ 每次打开现建】⚠️ 日志会变（又弹了新的、读了别的档），
 *   ⭐⭐ 现建比留一个控件再刷新简单，而且不会有「打开时是旧的」这种状态。
 *
 * 【⚠️ 句子在这里才出现】
 *   ⭐ 日志里存的是 Id + 参数，⚠️ 这里查一次文本表才拼成话 ——
 *   ⭐⭐ 所以**改文案，旧存档里的日志跟着改**。
 *   ⚠️ 查不到那条 Id（文案被删了）时显示「（文本已不存在：<Id>）」，**不留空白**。
 * ============================================================================
 */
class XW_API SXWNoticeLog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWNoticeLog) {}
		/** ⚠️ 最旧的在前；⭐ 面板自己倒过来显示（最新在上） */
		SLATE_ARGUMENT(TArray<FXWNoticeRecord>, Records)
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	FSimpleDelegate OnClose;
};
