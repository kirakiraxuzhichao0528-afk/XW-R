// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 一个文明的规则兜底统计（不进存档；长跑末尾打印） */
struct FRuleStats
{
	int32 Issued = 0;
	int32 Succeeded = 0;
	/** 普通人：派出去几次工作、几次回城（进城成功）、几次遇敌放下工作 */
	int32 Dispatched = 0;
	int32 Returned = 0;
	int32 Retreated = 0;
	/** 探查藏宝点：结算了几处、拿到几件（d5） */
	int32 Explored = 0;
	int32 ExploreGot = 0;
	/** 传教：判定了几次、一共转了几个人（d6） */
	int32 Preached = 0;
	int32 Converted = 0;
	/** 闯神迹：闯了几关、过了几关、通关几个（d7） */
	int32 TrialTries = 0;
	int32 TrialPassed = 0;
	int32 TrialCleared = 0;
	/** 交战（f1）：轮到时出手、空过、撤退各几次；外派的人遇敌人多不撤、直接打几次 */
	int32 BattleAttacks = 0;
	int32 BattlePasses = 0;
	int32 BattleRetreats = 0;
	int32 StoodGround = 0;
	/** 出征（f4）：派出几队、目标没了几次（打掉或走掉）、收队几次（人不够 / 超时） */
	int32 Expeditions = 0;
	int32 ExpeditionDone = 0;
	int32 ExpeditionAborts = 0;
	/** 占城（f5）：进城占下交战国城防空了的城几次 */
	int32 Captures = 0;
	/** 工作为什么结束：原因 → 次数 */
	TMap<FString, int32> JobEnds;
	/** 按动词数下了几条（下标 = ECommandVerb） */
	TArray<int32> ByVerb;
};
