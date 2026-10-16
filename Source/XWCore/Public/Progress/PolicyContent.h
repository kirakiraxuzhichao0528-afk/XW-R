// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Progress/PolicyTypes.h"

/**
 * ============================================================================
 * 政体表 / 政令表（2026-09-26，ER-6-4）
 * ============================================================================
 *
 * 内容照 `docs/基地/1-规格/附表/星位图-远古.md` 第八、九节：
 *   政体只有远古的「部族」（律令解锁，等级 0）；政令 14 张（文明6 远古 17 张去掉 3 张伟人卡）。
 * 1 级以上的政体（集权 / 分封 / 多王）逐个时代设计。
 *
 * ⚠️ 表里的政体、政令都要有节点解锁 —— 没有节点提到的一律锁着（2026-09-26 起的规则）。
 * ⏳ 政令名里还有文明6 原名，内容定了再改（旧 H-135）。
 * ============================================================================
 */

namespace XWPolicy
{
	XWCORE_API const TArray<FGovernmentDef>& GetGovernments();
	XWCORE_API const TArray<FPolicyCardDef>& GetPolicyCards();
	XWCORE_API const FGovernmentDef* FindGovernment(FName Id);
	XWCORE_API const FPolicyCardDef* FindCard(FName Id);
}
