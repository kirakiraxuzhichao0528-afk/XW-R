// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "MapGen/MapGenDebugImage.h"
#include "MapGen/MapGenTypes.h"

class FMapGenContext;

/**
 * ============================================================================
 * 地图生成参数表（MF.4 从编辑器调试面板抽出）
 * ============================================================================
 *
 * 【是什么】FMapGenParams 里「给人调」的那些参数：分组、中文名、范围、读写方式。
 *    开局向导第一页据此生成控件。
 *
 * 【为什么手写不反射】要分组、要挑着暴露、要中文名和合理范围 ——
 *    而且 UPROPERTY 元数据打包后不存在，FMapGenParams 也不是 USTRUCT。
 *
 * 【⚠️ 不在表里的】
 *   - `CivilizationCount`（文明数量）：用户 2026-09-16 定「是测试用的」，不给玩家调。
 *     它只影响起始点投放；真开局已不校验起始点（FWorldGenResult::ValidateForNewGame，用户 2026-09-16 定），
 *     直开局与测试仍用 Validate() 的起始点检查，取默认值 8。
 *
 * ⭐ 只依赖 Core（FText / TFunction），不破坏 XWCore 不依赖 Engine 的约束。
 * ============================================================================
 */
struct XWCORE_API FMapGenParamEntry
{
	FText Label;
	TFunction<float(const FMapGenParams&)> Get;
	TFunction<void(FMapGenParams&, float)> Set;
	float Min = 0.0f;
	float Max = 1.0f;
	bool bIsInteger = false;

	/** MF.6：稳定键名（存「上次的开局设置」用）—— ⚠️ 改名会让旧存档里这一项读不回来 */
	FName Key;
};

struct XWCORE_API FMapGenParamGroup
{
	FText Title;
	TArray<FMapGenParamEntry> Entries;

	/** 常用组默认展开，细调组默认折叠 —— 防止选项堆积 */
	bool bExpandedByDefault = false;
};

namespace XWMapGenParams
{
	/** 全部分组（首次调用时建好，之后复用） */
	XWCORE_API const TArray<FMapGenParamGroup>& GetGroups();

	/** 表里一共多少项 */
	XWCORE_API int32 CountEntries();

	/**
	 * 单张图的统计摘要（原编辑器面板那几行）：
	 * 耗时、格数、陆地 / 丘陵 / 山脉 / 临河比例、湖泊、资源、大陆、神迹、起始点、语义标签。
	 */
	XWCORE_API FString BuildStatsSummary(const FMapGenContext& Context, double GenerationMs);
}

namespace XWMapGenDebug
{
	/** 视图的界面显示名（GetViewName 是导出 BMP 用的文件名，不适合给人看） */
	XWCORE_API FText GetViewDisplayName(EMapGenDebugView View);
}
