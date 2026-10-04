// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"

class FXWWorld;
struct FCivObservation;
struct FCityObservation;

/**
 * 规则兜底（AI 第 c 步起，计划 `docs/基地/3-计划/AI.md`，规格 `14-AI与指令`「规则兜底」）。
 *
 * 大模型没覆盖到的身份、大模型超时或出错、长跑与场景测试，都由它下令。
 * 每回合在「回合开始」的结尾跑一次（和玩家行动同一个窗口）：每个文明先王、再各城主。
 * 只看观察层给的局面与候选，下令走 `XWCommand::Issue`（来源「规则」），随机只用模拟随机流。
 * c2 王：研究、外交；c3 城主：排产、购买、项目、买地、动荡下令、开商路。
 */

/** 一个文明的规则兜底统计（不进存档；长跑末尾打印） */
struct FRuleStats
{
	int32 Issued = 0;
	int32 Succeeded = 0;
	/** 按动词数下了几条（下标 = ECommandVerb） */
	TArray<int32> ByVerb;
};

namespace XWRules
{
	/** 回合开始的结尾调：开关关着什么都不做 */
	XWCORE_API void RunTurn(FXWWorld& World);

	/** 王的决定：拿局面，给出要下的指令 */
	XWCORE_API void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders);

	/** 城主的决定：拿本城局面，给出要下的指令。Rand = 模拟随机流（开商路要不要渗透） */
	XWCORE_API void DecideGovernor(const FXWWorld& World, const FCityObservation& Observation, FRandomStream& Rand, TArray<FXWCommand>& OutOrders);

	/** 统计汇总成几行中文（长跑末尾、开发命令用） */
	XWCORE_API void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines);
}
