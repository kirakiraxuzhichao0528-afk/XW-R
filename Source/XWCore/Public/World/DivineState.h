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
 *     清醒度 = 理性 / 神性，映射到**九档**（与九个时代同刻度）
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
 *   ⚠️⚠️ **没有古神就没有准神** —— 准神必须容纳特质，
 *      而特质只在这一刻产生。
 *
 *   ⭐ 特质**有限**，于是有「抢夺特质」；
 *      能容纳本途径的、也能容纳**相邻途径**的，于是有「转途径」。
 *
 * 【⭐⭐ 古神行走于大地】
 *
 *   落地上古神就是一个 `FPerson`，`Rank = ESequenceRank::God` ——
 *   ⭐ **复用统一的人实体**（架构原则 6）。它能走、能被看见、能被杀。
 *
 *   ⚠️⚠️ 「动用神力被禁止」不是一条 if 判断，是**代价**：
 *      它会往响动里灌一大笔（⏳ M6.4 接上）。
 *      ⭐ **禁令不是规则写死的，是代价写死的。**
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

	/** ⭐ 古神动用神力时往响动里灌多少。⏳ M6.4 接上 */
	float GodPowerClamor = 50.0f;
};


namespace XWDivineState
{
	/**
	 * ⭐⭐ 每回合推进所有神的状态。
	 *
	 * @return 这一回合有几位神的状态变了
	 */
	XWCORE_API int32 TickGodStates(FXWWorld& World);

	/**
	 * ⭐⭐ 让一位神晋升到古神，并**分化出特质**。
	 *
	 * ⚠️ 同时把它变成**地图上的常驻单位**（`Rank = God` 的 `FPerson`）。
	 * @return 分化出了几份特质
	 */
	XWCORE_API int32 AscendToElder(FGodHandle God, FXWWorld& World);


	/** ⭐ 这份特质还没人要吗 —— 给「抢夺特质」用 */
	XWCORE_API void GetAvailableTraits(const FXWWorld& World,
		TArray<FItemHandle>& OutTraits);
}
