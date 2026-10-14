// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 规则兜底的交战姿态表 `AI/Tactics.csv`（g6a）：给交战中的人选一种姿态，决定打不打、撤不撤 */
namespace XWAITactics
{
	/** 交战姿态撤不撤（g6a） */
	enum class ETacticRetreat : uint8
	{
		Rule,     // 照规则：打不着又看得见敌人就撤，出征的不撤
		Never,    // 不撤：打不着就往敌人那边走
		Always    // 撤：出征的也撤
	};

	/** 交战的一种姿态（`AI/Tactics.csv`，g6a） */
	struct FTacticDef
	{
		FName Id;
		FString Name;
		/** 给大模型看的说明 */
		FString Note;
		/** 打不打（不打 = 叶子「打」什么都不做） */
		bool bFight = true;
		ETacticRetreat Retreat = ETacticRetreat::Rule;
		/** 只打离本国城中心这么多格以内的敌人；INDEX_NONE = 不限 */
		int32 CityRange = INDEX_NONE;
	};

	/** 姿态表（按表的顺序） */
	XWCORE_API const TArray<FTacticDef>& GetTactics();
	XWCORE_API const FTacticDef* FindTactic(FName Id);
}
