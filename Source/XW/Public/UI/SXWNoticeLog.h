// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

#include "Game/XWNoticeLog.h"
#include "World/Chronicle.h"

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
DECLARE_DELEGATE_OneParam(FOnXWNoticeLogTab, int32);

/** 「剧情」页签的一条（A-3f3）：由玩家控制器从世界的剧情记录整理好 */
struct FXWStoryLogRow
{
	int32 Turn = 0;
	/** 文明名（发生时的快照；没有文明为空） */
	FString Civ;
	/** 是犹格文明（玩家）的 */
	bool bYog = false;
	FString Summary;
	/** 选了什么（选项原文，「 → 」连；没有抉择为空） */
	FString Choices;
	/** 0 = AI 选的 · 1 = 玩家选的 · 2 = 还在等玩家选 · 3 = 大模型选的 · 4 = 还在等大模型选（A-3i） */
	int32 Status = 0;
	/** 大模型给的理由（Status 3） */
	FString Reason;
};

/**
 * 编年史重构 C2（2026-10-06）：面板分两页「布告」「编年史」。编年史页按分组筛选（全部 / 文明 / 人物 / 世界 / 神），
 * 句子由 `XWChronicle::Describe` 现拼（改了文本表旧存档跟着变），重要度 3 的整行换醒目的颜色。
 * 编年史由调用方按玩家（犹格文明）的视角筛好再传进来
 */
class XW_API SXWNoticeLog : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWNoticeLog) : _InitialTab(0) {}
		/** ⚠️ 最旧的在前；⭐ 面板自己倒过来显示（最新在上） */
		SLATE_ARGUMENT(TArray<FXWNoticeRecord>, Records)
		/** 编年史（已按视角筛好，最旧的在前） */
		SLATE_ARGUMENT(TArray<FChronicleEntry>, Chronicle)
		/** 剧情记录（最旧的在前，A-3f3） */
		SLATE_ARGUMENT(TArray<FXWStoryLogRow>, Stories)
		/** 打开时停在哪一页：0 布告 / 1 编年史 / 2 剧情 */
		SLATE_ARGUMENT(int32, InitialTab)
		SLATE_EVENT(FOnXWNoticeLogTab, OnTabChanged)
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	/** 按当前页、当前分组重建列表 */
	void RebuildList();
	void SetTab(int32 Tab);

	FSimpleDelegate OnClose;
	FOnXWNoticeLogTab OnTabChanged;
	TArray<FXWNoticeRecord> Records;
	TArray<FChronicleEntry> Chronicle;
	TArray<FXWStoryLogRow> Stories;
	int32 Tab = 0;
	/** 剧情页的筛选：空 = 全部 · 犹格 · 别国 */
	FString StoryFilter;
	/** 编年史页的分组筛选；空 = 全部 */
	FString Group;
	TSharedPtr<class SScrollBox> List;
};
