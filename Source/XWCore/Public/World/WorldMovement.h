// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "World/CityPass.h"

class FXWWorld;
struct FPerson;

/**
 * 人在地图上的移动、站格、出城 / 进城、移动力（实现在 `WorldMovement.cpp`）。
 * 与 `Movement/MovementRules.h` 同一个命名空间：那边是不读世界的纯规则，这里是读写 `FXWWorld` 的操作。
 */
namespace XWMovement
{
	/**
	 * ⭐⭐ 这个人的移动参数 —— ⚠️ **天使会飞**（M6.5）。
	 *
	 * ```
	 * Rank >= Angel  →  bFlying：无视地形消耗 + 能跨水域（用户定：丙）
	 * ```
	 *
	 * ⚠️⚠️ **凡是给某个人算路的地方都要走这个函数**，别直接用 `MovementParams` ——
	 *    ⭐ 直接用的话，天使会按凡人的规则走：飞行标记摆在那儿**从来不生效**，
	 *       而且**不报错**（第十个休眠件就是这么来的）。
	 */
	XWCORE_API FMovementCostParams GetMovementParamsFor(const FXWWorld& World, FPersonHandle Person);

	/** 世界的移动参数，路按现在的世界时代（内容审核第 9 批：路随时代升级，全世界的路一起升） */
	XWCORE_API FMovementCostParams GetBaseMovementParams(const FXWWorld& World);

	/** 这个人这回合的移动力上限：有效敏捷算出 1~5，夹进序列范围，会飞再加（信条等加成不在这里）。怪物返回自己现有的 */
	XWCORE_API float ComputeMaxMovement(const FXWWorld& World, const FPerson& Person);

	/** 平时一年能走多远（2.0 落地 B5：4 ~ 20 格，按有效敏捷分档；怪物照旧用 MaxMovement） */
	XWCORE_API float ComputeYearlyMovement(const FXWWorld& World, const FPerson& Person);

	/** 这个人这一回合满的移动力：在交战里是战斗移动力（MaxMovement），平时是一年的路程；都加效果骨架 Movement */
	XWCORE_API float GetTurnMovement(const FXWWorld& World, FPersonHandle Handle);

	/**
	 * 规划一条路径（不实际移动）。
	 *
	 * @param bAvoidBlocked ⭐ XY-6：把「这个人站不上去的格子」当障碍绕开。
	 *                      ⚠️ 默认关 —— 现有调用方行为不变。
	 */
	XWCORE_API FPathResult PlanPath(const FXWWorld& World, FPersonHandle Person, int32 GoalTile,
		bool bRespectMovementBudget = true, bool bAvoidBlocked = false);

	/**
	 * 把人移到目标格，消耗移动力。
	 *
	 * 会一并处理：位置、占位索引、移动力扣减、该文明的视野刷新。
	 *
	 * @return 是否发生了移动。无路可达或移动力不足时返回 false
	 *
	 * ⭐⭐ **移动成功时会顺手把原格上同文明的重伤者一起带走**
	 *    （2026-09-19 用户定，阶段 5）：
	 *
	 * ```
	 * 赢了 / 平局  →  重伤的人**跟随队伍移动**（回城恢复伤兵、脱离重伤）
	 * 输了（全队重伤）→  ⚠️ 没人带得动 → 躺在原地等处置
	 *                    ⭐ 但别的队伍走过来仍然可以把他们带回城
	 * ```
	 *
	 * ⚠️⚠️ 这是**跟随**，不是自主移动 —— ⭐「重伤不能移动」那道闸仍然在，
	 *    ⚠️ 挡的是他自己走；被队友带走是另一回事。
	 */
	XWCORE_API bool MovePersonTo(FXWWorld& World, FPersonHandle Person, int32 GoalTile);

	/** 直接把人放到某格（初始化、传送、事件用），不消耗移动力 */
	XWCORE_API bool PlacePersonAt(FXWWorld& World, FPersonHandle Person, int32 TileIndex);

	/**
	 * 出城（2026-09-26 用户定：人有城中 / 城外两种形态）。
	 *
	 * 撤专家岗、撤地块工作、摘出市民名单，站到市中心格上。出城的人**不算这座城的人口**。
	 * 城主出城不空缺，加成照旧；但他不在城中，就不当守军、不进继承人选。
	 */
	XWCORE_API ECityPassResult LeaveCity(FXWWorld& World, FPersonHandle Person, int32 PreferredTile = INDEX_NONE);

	/** 出城的检查（不改世界；`LeaveCity` 先调它）。OutTile = 会站到哪一格（AI 第 b2 步抽出来） */
	XWCORE_API ECityPassResult CanLeaveCity(const FXWWorld& World, FPersonHandle Person, int32 PreferredTile = INDEX_NONE, int32* OutTile = nullptr);

	/** 进城：站在**自家文明任意一座城**的市中心格上就能进，成为那座城的市民，离开地图 */
	XWCORE_API ECityPassResult EnterCity(FXWWorld& World, FPersonHandle Person);

	/** 进城的检查（不改世界；`EnterCity` 先调它）。OutCity = 会进哪座城；bOutCapture = 要先占下它（AI 第 b2 步抽出来） */
	XWCORE_API ECityPassResult CanEnterCity(const FXWWorld& World, FPersonHandle Person, FCityHandle* OutCity = nullptr, bool* bOutCapture = nullptr);

	/**
	 * ⭐ 把人从地图上**撤下来**（XY-9：排队的人不占格）。
	 *
	 * ⚠️ 只清坐标与占位，**不改状态、不改归属** —— ⭐ 于是 `IsOnMap()` 为 false，
	 *    游荡、呓语、开国者几步都会自动跳过他，不需要新的状态值。
	 */
	XWCORE_API bool TakePersonOffMap(FXWWorld& World, FPersonHandle Person);

	/**
	 * ⭐⭐ 这个人**站得上**那一格吗（L5-2 的 1UPT / 3 人同格，M7.2）。
	 *
	 * > 「**结队时最多 3 个角色共占一格**，否则 1UPT」
	 *
	 * ```
	 * 同文明  →  ⭐ 最多 3 个（一支队伍）
	 * 异文明  →  ⚠️ 一个都不行（这才是 1UPT 的本意）
	 * ```
	 *
	 * ⚠️⚠️ 在 M7.2 之前 `FMapOccupancy` **没有任何上限** ——
	 *    ⭐ 一格上想站几个站几个，1UPT 从来没被约束过。
	 *
	 * ⚠️ 无归属的人（外神化身、亚当、流浪者）算**各自独立的一方**：
	 *    ⭐ 他们不结队，所以一格只容得下一个。
	 */
	XWCORE_API bool CanStandAt(const FXWWorld& World, FPersonHandle Person, int32 TileIndex);
}
