// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 观察层的范围参数（`Params.csv` 的 AI 段） */
struct FAIParams
{
	/** 普通人看周围几格（只列见过的格） */
	int32 ObsRadius = 4;
	/** 「能做的事」里移动候选最多列几格（近的先列） */
	int32 MaxMoveCandidates = 40;
	/** 城主看城中心周围几格（领土最多 5 环，再往外看 1 圈；威胁也按这个范围） */
	int32 CityObsRadius = 6;
	/** 最近发生的事留几回合（含这一回合） */
	int32 EventKeepTurns = 2;
	/** 规则兜底开不开（场景默认关，写 "RuleAI": true 才开） */
	bool bRuleAI = true;
};
