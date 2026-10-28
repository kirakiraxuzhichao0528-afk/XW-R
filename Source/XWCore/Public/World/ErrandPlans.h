// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"

/**
 * ============================================================================
 * 办敕令的规划网（第一版落地 L8b-3，2026-10-28 用户定 1 甲；数据 `ErrandPlans.json`）
 * ============================================================================
 *
 * 一种差事一张网：子目标（节点）按先后，差事每过 25 进度进下一个；做法写了 Next 就进那个（分叉）。
 * 每个子目标几种做法，做法 = 改差事的参数：进度看哪几项四维、进度快慢、保密度、要花的金币。
 * 承办人每到一个子目标挑一种（决策点 `Errand.Method`：规则兜底按考量挑，开着大模型时本地模型挑）；
 * 这个子目标里败露了，换一种没试过的（被挡了换一条路）。只读内容，状态在差事上（`FErrand::PlanNode` 等）。
 * ============================================================================
 */

struct FErrandMethodDef
{
	FName Id;
	FString DisplayName;
	/** 进度改看这几项四维；空 = 照差事种类表 */
	TArray<EAttribute> Attributes;
	float ProgressPct = 0.0f;
	float Secrecy = 0.0f;
	float Gold = 0.0f;
	/** 胆大的人更爱（正）、谨慎的人更爱（负），−1 ~ 1 */
	float Bold = 0.0f;
	/** 下一个子目标；空 = 按先后 */
	FName Next;
};

struct FErrandNodeDef
{
	FName Id;
	TArray<FErrandMethodDef> Methods;
};

struct FErrandPlanDef
{
	FName Errand;
	TArray<FErrandNodeDef> Nodes;
};

namespace XWErrandPlans
{
	XWCORE_API const FErrandPlanDef* Find(FName ErrandKind);
	XWCORE_API const FErrandNodeDef* FindNode(const FErrandPlanDef& Plan, FName Node);
	XWCORE_API const FErrandMethodDef* FindMethod(FName ErrandKind, FName Node, FName Method);
	/** 从这个子目标走这种做法以后的下一个子目标；没有了返回 NAME_None */
	XWCORE_API FName GetNext(const FErrandPlanDef& Plan, FName Node, FName Method);
}
