// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 开局的数值（`Params.csv` 的 YogStart 段） */
struct FYogStartParams
{
	/** 选首都时标几个推荐城址（用户 2026-10-09 定 5） */
	int32 RecommendedSites = 5;
	/** 推荐城址之间至少隔几格（2.0 落地 B1-3，占位；比建城最小间距大，免得 5 处挤在一起） */
	int32 RecommendedSpacing = 6;
	/** 开局只看得见 5 处候选城址各几格（2.0 落地 B1-3，世界构造第六节「开局视野」） */
	int32 CandidateSight = 3;
	/** 开局宽限（第一版落地 L8a，用户定乙）：前几回合别国不对犹格文明宣战、巢穴的斥候不盯犹格的城 */
	int32 GraceTurns = 20;
};
