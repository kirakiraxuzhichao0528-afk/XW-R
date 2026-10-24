// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPerson;

/** 一条移动计划（路径预览、「前往」用） */
struct FMovePlan
{
	/** 走得到 */
	bool bOk = false;
	/** 走不到的原因（bOk 时为空） */
	FString WhyNot;
	/** 路径（含起点和终点） */
	TArray<int32> Tiles;
	/** 每一格第几回合走到（起点 0，这回合走到的 1，下回合 2……） */
	TArray<int32> TurnOf;
	/** 路上第一次进敌方控制区的那一格的下标（会在这里停下，这一回合的移动力清零）；没有为 INDEX_NONE */
	int32 ZocStop = INDEX_NONE;
	/** 一共几回合走到 */
	int32 Turns = 0;
};

/**
 * 移动计划与跨回合目的地（玩家介入 A-6a）。
 *
 * 路径按「移动」令同一套寻路（断崖、上坡、孤台、近海涉水、别国领土、有人站着都算进去），再按每步的消耗切成一回合一回合：
 * 这回合用剩下的移动力，之后每回合用满的；进水格、进敌方控制区的那一格这回合就停；一步比整回合移动力还贵时整回合只走这一步（同 `MovePersonTo`）。
 * 「前往」令把目的地记在人身上（`FPerson::MoveGoal`，进存档），这回合先走到路上能走到的最远一格；
 * 之后每回合开头（移动力重置后、规则之前）接着走：重新找路（路上有了新障碍就绕，用户 2026-10-09 定甲），
 * 到了、找不到路、视野里有敌人、进了交战就停下并清掉目的地（用户定甲）
 */
namespace XWMoveOrders
{
	/** 规划这个人走到 Goal：走不到写原因 */
	XWCORE_API FMovePlan Plan(const FXWWorld& World, FPersonHandle Person, int32 Goal);

	/** 「前往」令的检查与执行：记下目的地，这回合先走一段 */
	XWCORE_API FString CheckGoTo(const FXWWorld& World, FPersonHandle Person, int32 Goal);
	XWCORE_API bool GoTo(FXWWorld& World, FPersonHandle Person, int32 Goal);

	/** 朝目的地走这一回合的那一段；到了或走不了就清掉目的地。返回动没动 */
	XWCORE_API bool Advance(FXWWorld& World, FPersonHandle Person);

	/** 回合开头：待命的人看见敌人等就解除待命（A-7c）；有目的地的人（注册表序）先看要不要停，再接着走。返回走了几个人 */
	XWCORE_API int32 TickGoals(FXWWorld& World);

	/** 他视野里有没有站着的敌人（停下的条件之一） */
	XWCORE_API bool SeesEnemy(const FXWWorld& World, FPersonHandle Person);

	/** 别的系统给控制区加的来源（地块经营的哨堡，L2a-5b）：这一格对 Viewer 算不算敌方控制区 */
	using FZoneOfControlSource = bool (*)(const FXWWorld& World, int32 TileIndex, const FPerson& Viewer);
	XWCORE_API void AddZoneOfControlSource(FZoneOfControlSource Source);

	/** 控制区：站着的敌对者（`FMapOccupancy::IsInHostileZoneOfControl`）加上登记的来源。寻路、移动、规则兜底找路都走这里 */
	XWCORE_API bool IsInHostileZoneOfControl(const FXWWorld& World, int32 TileIndex, const FPerson& Viewer);
}

/** 在 .cpp 里用：`static FXWZoneOfControlRegistrar GReg(&Source);`（移动不回头调登记的一方） */
struct XWCORE_API FXWZoneOfControlRegistrar
{
	FXWZoneOfControlRegistrar(XWMoveOrders::FZoneOfControlSource Source) { XWMoveOrders::AddZoneOfControlSource(Source); }
};
