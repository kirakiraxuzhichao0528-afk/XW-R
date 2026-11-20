// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 战斗区域与出手队列（ER-6-11d d2-a，规格 07「战斗区域与出手顺序」）。
 *
 * 交战中的单位（发起攻击或受到伤害后 `DisengageTurns` 回合内）按相距 ≤ `Combat.ZoneRadius` 连成区域；
 * 交战中、能出手的城（城防减伤大于 0、有出手守军）也进队列，位置按市中心、排序按出手守军（d3-b）。
 * 每个区域排一条出手队列：一个单位动完下一个才动。不在任何区域里的单位随时行动。
 *
 * 时序：`RunTurns` 停在下一回合的「回合开始」之后，玩家（命令行）在那里行动，所以
 *   回合开始  重置移动力与攻击次数 → `BeginRound`：分区域、排队列，推进到第一个要等命令的人；
 *            不在区域里的怪物自由行动
 *   玩家行动  按队列逐个行动（自由单位随时）
 *   回合结算  `FinishRound`：没轮到的人走完（怪物自动行动，其他人空过），清空区域 → 战斗结算、安宁度失控……
 */
struct FBattleZone
{
	/** 出手队列 */
	TArray<FPersonHandle> Order;

	/** 现在轮到第几个；等于 `Order.Num()` 表示走完了 */
	int32 Cursor = 0;

	/**
	 * 和 `Order` 一一对应：这一格是城就填城（d3-b），人填空句柄。
	 * 城那一格的 `Order` 是它的出手守军，轮到时按当时的出手守军刷新。
	 */
	TArray<FCityHandle> Cities;

	FCityHandle CityAt(int32 Index) const { return Cities.IsValidIndex(Index) ? Cities[Index] : FCityHandle(); }

	friend FArchive& operator<<(FArchive& Ar, FBattleZone& Z)
	{
		Ar << Z.Order << Z.Cursor << Z.Cities;
		return Ar;
	}
};

namespace XWBattle
{
	// 「这回合行动过没有」「在哪个区域」两个查询在「交战状态与数值」：`XWBattleState::HasActed` / `FindZoneOf`（解耦 J7）

	/** 这个区域现在轮到谁；走完了返回空句柄 */
	XWCORE_API FPersonHandle GetCurrentActor(const FXWWorld& World, int32 Zone);

	/** 他现在能不能行动：不在任何区域里，或正轮到他 */
	XWCORE_API bool IsTurnOf(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 攻击之后调用：双方都已记为交战。
	 * 被打的人这回合还没行动、也不在任何区域里：攻击者在区域里就按排序插进那个区域还没出手的那段；
	 * 攻击者也是自由的，就当场开一个新区域（攻击者算已行动）。自由的攻击者打了区域里的人，记进那个区域（算已行动）。
	 */
	XWCORE_API void OnEngaged(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target);

	/** 正轮到的人空过：攻击次数与移动力清零，队列往下走 */
	XWCORE_API bool Pass(FXWWorld& World, FPersonHandle Person);

	/** 正轮到的城空过（d3-b） */
	XWCORE_API bool PassCity(FXWWorld& World, FCityHandle City);

	/** 推进所有区域：跳过已行动 / 倒下 / 不在地图上的人，轮到怪物就让它自动行动，停在第一个要等命令的人 */
	XWCORE_API void AdvanceAll(FXWWorld& World);

	/** 回合结算开头：这一轮没轮到的人走完，清空区域 */
	XWCORE_API void FinishRound(FXWWorld& World);

	/** 回合开始（重置之后）：分区域、排队列、推进；不在区域里、还没行动的怪物自由行动 */
	XWCORE_API void BeginRound(FXWWorld& World);

	/** 轮到一个人时替他行动的登记方（心气崩溃的人，第一版落地 L7b）：做了返回 true，算他行动过；战斗不回头调登记方 */
	using FAutoAct = bool (*)(FXWWorld& World, FPersonHandle Person);
	XWCORE_API void AddAutoAct(FAutoAct Act);

	/** 每轮排好出手队列之后、推进之前叫（C3 第 19 步观战记录）：只许读 */
	using FRoundListener = void (*)(const FXWWorld& World);
	XWCORE_API void AddRoundListener(FRoundListener Listener);
}

/** 在 .cpp 里用：`static FXWBattleAutoActRegistrar GAct(&Act);` */
struct XWCORE_API FXWBattleAutoActRegistrar
{
	explicit FXWBattleAutoActRegistrar(XWBattle::FAutoAct Act) { XWBattle::AddAutoAct(Act); }
};
