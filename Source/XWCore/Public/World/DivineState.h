// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

// ⭐ `EOracleDisposition` / `FGod` 都在这儿 —— 神谕的产物要带上任务性质
#include "Entity/GodTypes.h"

class FXWWorld;
struct FGod;
struct FRandomStream;

/**
 * ============================================================================
 * 神的状态机 + 特质分化 + 神谕（M6.2）
 * ============================================================================
 *
 * 【⭐ 状态机】
 *
 *     理性到理智线（`FGod::IsLucid`，2026-11-07 起；原「清醒度 = 理性 / 神性」九档已删）
 *
 *     档 0–7  旧日 Outer  ──（比值追平 1.0）──→  档 8  ⭐ 古神 Elder
 *          ↑                                            │
 *          └──── ⚠️⚠️ 退下来 = **自爆** ────────────────┘
 *                （永不再成古神 + 死亡倒计时 → 陨落 Fallen）
 *
 *   ⚠️ 神的实体**不重建**，只是状态在演进（L5-3）。
 *   ⚠️⚠️ **没有「有限理性」这个中间档位**（2026-09-04 用户更正）——
 *      ⭐ 它原本只是描述用语；细粒度全在九档上。
 *
 * 【⭐⭐ 特质：旧日 → 古神时分化出来】（2026-09-01 用户补充）
 *
 *   特质只在这一刻产生（全世界唯一的来源），所以**有限**。
 *   天使登临准神不要求本途径的神先成古神（神卡，用户 11-15 第 54 问乙）。
 *   神没有化身（2026-09-19 用户定），响动 2.0 删了，原来「古神行走于大地」「动用神力往响动里灌」两段作废。
 *
 * ============================================================================
 */

// ⭐ 从神身上分化出来的**特质**是**道具**：`FItemInstance`（Category = "Trait"）——
//    ⭐⭐ 查询走 `XWItems::IsTrait` / `GetTraitsOf` / `GetLooseTraits`。


/** 神的状态机的可调参数。⏳ 全是占位数值 */
struct FDivineStateParams
{
	/**
	 * ⭐ 一位神晋升古神时分化出几份特质。
	 *
	 * ⏳ 占位 **1**（2026-09-04 用户改：2 → 1）——
	 * ⭐ 于是「准神上限 = 已成为古神的神的数量」是**精确的 1 : 1**。
	 */
	int32 TraitsPerGod = 1;

};


namespace XWDivineState
{
	/**
	 * ⭐⭐ 每回合推进所有神的状态。
	 *
	 * @return 这一回合有几位神的状态变了
	 */
	XWCORE_API int32 TickGodStates(FXWWorld& World);
	/** 年头：主信古神的人对犹格文明认同 +（同一阵线，第一版落地 L5c） */
	XWCORE_API void TickYearSameFront(FXWWorld& World);

	/**
	 * ⭐⭐ 让一位神晋升到古神，并**分化出特质**。
	 *
	 * ⚠️ 同时把它变成**地图上的常驻单位**（`Rank = God` 的 `FPerson`）。
	 * @return 分化出了几份特质
	 */
	XWCORE_API int32 AscendToElder(FGodHandle God, FXWWorld& World);


}
