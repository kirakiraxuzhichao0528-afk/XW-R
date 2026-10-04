// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 规则兜底的权重与阈值表 `AIRules.csv`（AI 第 c 步起）：一行一条「类别、键、值」。
 * 类别：研究解锁 · 研究加分 · 产出权重 · 排产区域 · 阈值（各类的键见表头注释）。阈值一行都不能少。
 */
namespace XWAIRules
{
	/** 某一类里某个键的权重；表里没写返回 Default（「没写的卡算 1 分」这类规则用） */
	XWCORE_API float GetWeight(const TCHAR* Kind, FName Key, float Default);

	/** 阈值（表里必须有，加载时查过） */
	XWCORE_API float GetThreshold(const TCHAR* Key);
}
