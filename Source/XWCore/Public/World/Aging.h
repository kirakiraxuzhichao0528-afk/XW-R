// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/AgingParams.h"

class FXWWorld;
struct FPerson;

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
