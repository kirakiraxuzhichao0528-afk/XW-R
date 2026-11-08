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

/**
 * 年龄与寿命（玩家介入 A-3h）：每 `TurnsPerYear` 回合所有活着的人（怪物除外）长一岁；
 * 过了寿命以后每年按几率老死（越老越容易），走 `KillPerson`（理性还犹格池、王城主继承、编年史照常）。
 * 衰老（2.0 落地 B3-2）：过了寿命的 `DeclineStartShare` 四维（当前值）每年掉 `DeclinePerYear`，最后一成寿命掉 `DeclineLatePerYear`；不老死的人不衰老。
 * 寿命 = 序列表的寿命（重做落地 3b：凡人 80 · 信徒 200 · 司祭 300 · 主教 600 · 天使 2000，准神及以上不老死）；凡人再按句柄上下浮动。几率也按句柄和年龄推，不动世界的随机流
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
