// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 年龄与寿命的数值（`Params.csv` 的 Aging 段；玩家介入 A-3h，2026-10-09 用户定） */
struct FAgingParams
{
	/** 几回合长一岁 */
	int32 TurnsPerYear = 1;   // 2.0 落地 B0-1：一回合一年
	/** 几回合一朝（2.0）：三个月一个御前日 */
	int32 TurnsPerCourt = 5;   // 2.0 落地 B0-1：五年一次临世
	/** 凡人寿命上下浮动多少（岁）：每人出生就定，从他的句柄推出来，不动世界的随机流；中间多、两头少（三角分布） */
	float MortalVariance = 50.0f;
	/** 过了寿命以后，每多活一年老死的几率多这么多（第 1 年这么多，第 2 年两倍……到 1 为止） */
	float DeathChancePerYear = 0.1f;
	/** 衰老（2.0 落地 B3-2，世界构造第七节）：从寿命的这一比例起四维一年年往下掉；凡人寿命中值 60，乘出来 50 岁，超凡者按自己寿命同一比例 */
	float DeclineStartShare = 0.8333f;
	/** 衰老那几年每年四维掉几成（占位） */
	float DeclinePerYear = 0.01f;
	/** 过了寿命的这一比例以后掉得快 */
	float DeclineLateShare = 0.9f;
	/** 快到寿命那几年每年掉几成（占位） */
	float DeclineLatePerYear = 0.03f;
};
