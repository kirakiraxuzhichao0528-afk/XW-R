// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

// `FGod` 在这儿
#include "Entity/GodTypes.h"
#include "World/DivineStateParams.h"

class FXWWorld;
struct FGod;
struct FRandomStream;

/**
 * ============================================================================
 * 神的状态机 + 特质分化
 * ============================================================================
 *
 * 【状态机】
 *
 *     旧日 Outer  ──（理性到理智线，`FGod::IsLucid`）──→  古神 Elder
 *
 *     古神不跌回旧日；神性降到 0 就陨落 Fallen（`XWDivinityFlow::TickGods`）。
 *
 *   神的实体不重建，只是状态在演进。
 *
 * 【特质：旧日 → 古神时分化出来】
 *
 *   特质只在这一刻产生（全世界唯一的来源），所以有限。
 *   天使登临准神不要求本途径的神先成古神（神卡）。
 *   神没有化身。
 *
 * ============================================================================
 */

// 从神身上分化出来的特质是道具：`FItemInstance`（Category = "Trait"）——
//    查询走 `XWItems::IsTrait` / `GetTraitsOf` / `GetLooseTraits`。



namespace XWDivineState
{
	/**
	 * 每回合推进所有神的状态。
	 *
	 * @return 这一回合有几位神的状态变了
	 */
	XWCORE_API int32 TickGodStates(FXWWorld& World);
	/** 年头：主信古神的人对犹格文明认同 +（同一阵线） */
	XWCORE_API void TickYearSameFront(FXWWorld& World);

	/**
	 * 让一位神晋升到古神，并分化出特质。
	 *
	 * @return 分化出了几份特质
	 */
	XWCORE_API int32 AscendToElder(FGodHandle God, FXWWorld& World);


}
