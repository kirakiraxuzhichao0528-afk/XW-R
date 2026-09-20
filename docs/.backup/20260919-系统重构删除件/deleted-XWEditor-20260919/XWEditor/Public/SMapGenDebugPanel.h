// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

/**
 * ============================================================================
 * 地图生成 · 批量统计面板（编辑器）
 * ============================================================================
 *
 * ⭐ 2026-09-16（MF.4）起只剩**批量统计**（用户定）：
 *    参数栏、预览图、各 Pass 中间视图、「在关卡中生成 3D 地图」都迁到了
 *    游戏开局向导第一页（SXWMapGenPage）；参数表在 XWCore/MapGen/MapGenParamTable。
 *
 * 【批量统计用什么参数】生成器的**默认参数**（FMapGenParams{}），只换种子（用户定 A）。
 *    ⏳ MF.6 有了「记住上次的开局设置」之后，再改为读游戏里上次用的参数。
 *
 * 【为什么还留在编辑器】同步跑几百上万张图，靠 FScopedSlowTask 出进度条与取消 ——
 *    是纯开发工具，不该进游戏。
 * ============================================================================
 */
class SMapGenDebugPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMapGenDebugPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static const FName TabId;

private:
	/**
	 * ★ 批量统计 —— M0 的验收标准。
	 *
	 * 连续生成 N 张图，累加统计后写报告。⭐ 累加口径在 XWCore 的
	 * FMapGenBatchStats 里，与自动化测试共用同一份实现。
	 *
	 * ⚠️ 同步跑，用 FScopedSlowTask 出进度条并支持取消 ——
	 *    一万张要十几分钟，没有进度和取消是不能用的。
	 */
	FReply OnBatchStatsClicked();

	/** 批量统计的张数。默认 200 约十几秒；一万张是 M0 方案里的目标值 */
	int32 BatchCount = 200;

	/** 起始种子：第 i 张用 BaseSeed + i */
	int32 BaseSeed = 0;

	/** 上一次批量统计的报告 */
	FString LastBatchReport;
};
