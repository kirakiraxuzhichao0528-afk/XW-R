// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPerson;

/** 年龄与寿命的数值（`Params.csv` 的 Aging 段；玩家介入 A-3h，2026-10-09 用户定） */
struct FAgingParams
{
	/** 几回合长一岁 */
	int32 TurnsPerYear = 2;   // 2026-10-17 用户定 2 回合 1 年（原 10）
	/** 凡人寿命的中值（岁） */
	float MortalLifespan = 80.0f;
	/** 凡人寿命上下浮动多少（岁）：每人出生就定，从他的句柄推出来，不动世界的随机流 */
	float MortalVariance = 20.0f;
	/** 每升一档序列加的寿命，逐档累加：初阶 · 中阶 · 高阶 · 圣徒 · 天使（准神及以上不老死） */
	float RankBonus[5] = { 10.0f, 20.0f, 30.0f, 500.0f, 3000.0f };
	/** 过了寿命以后，每多活一年老死的几率多这么多（第 1 年这么多，第 2 年两倍……到 1 为止） */
	float DeathChancePerYear = 0.1f;
};

/**
 * 年龄与寿命（玩家介入 A-3h）：每 `TurnsPerYear` 回合所有活着的人（怪物除外）长一岁；
 * 过了寿命以后每年按几率老死（越老越容易），走 `KillPerson`（理性还犹格池、王城主继承、编年史照常）。不衰退。
 * 寿命 = 凡人寿命（中值 ± 浮动，按句柄定）+ 序列逐档累加的年数；准神及以上不老死。几率也按句柄和年龄推，不动世界的随机流
 */
namespace XWAging
{
	/** 这一回合是不是年头（回合数是 `TurnsPerYear` 的整数倍）：长岁、人际、立场、淡忘的每年结算都认它（关系网络卡「模块分工」） */
	XWCORE_API bool IsNewYear(const FXWWorld& World);

	/** 这个人的寿命（岁）；不老死的返回负数 */
	XWCORE_API float GetLifespan(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person);

	/** 回合结算里调：到了长岁的回合就长一岁、判老死。返回这回合老死了几个 */
	XWCORE_API int32 Tick(FXWWorld& World);
}
