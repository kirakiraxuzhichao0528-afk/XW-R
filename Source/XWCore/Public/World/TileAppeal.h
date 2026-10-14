// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"

class FHexGrid;
class FWorldMap;
class FDistrictRegistry;

/**
 * ============================================================================
 * 魅力度（M5.4，⭐ 按文明6 的规则）
 * ============================================================================
 *
 * 【⚠️ 这个字段一直在，但从来没人算过它】
 *   `FTile::Appeal` 从 M0 就存在，`WorldMapBuilder` 里挂着一条
 *   「⏳ Appeal（魅力度）暂不填」—— 于是它**恒为 0**，
 *   而所有读它的地方（本来也没有）都读到 0。
 *
 *   ⭐ 又一个"系统不报错地关着"的例子，只是这次它从没被接上过。
 *
 * 【⭐ 为什么本作需要它】
 *   L0-2 定的是「**人类需要美好**」。
 *   ⭐ 一座被矿山和工业区围住的城，人心是真的会散的 ——
 *      魅力度是八条忠诚度压力源之一（L2-7）。
 *
 * 【⭐⭐ 必须增量重算】
 *   魅力度依赖**相邻一圈**的地貌 / 改良 / 区域，而那些东西会变
 *   （建矿山、建工业区、砍森林）。
 *
 *   ⚠️ 全量重算是几千格 × 6 邻居，每回合跑一次很贵。
 *   ⭐ 所以走 `ETileChangeFlags` 的变更广播：地块一变，
 *      **把它和它的邻居一起标脏**，下次读的时候再算。
 *      与 M3.2 的相邻加成缓存同一套思路。
 * ============================================================================
 */

/** 魅力度的档位（文明6 真值，2026-09-01 查证） */
enum class EAppealBand : uint8
{
	Disgusting = 0,   // 恶心   ≤ −4
	Uninviting,       // 不宜   −3 ~ −2
	Average,          // 一般   −1 ~ 1
	Charming,         // 迷人   2 ~ 3
	Breathtaking,     // 惊艳   ≥ 4

	Num
};

XWCORE_API const TCHAR* GetAppealBandName(EAppealBand Band);
XWCORE_API EAppealBand GetAppealBand(int32 Appeal);


/**
 * 魅力度的可调参数。
 *
 * ⚠️⚠️ 这些是**文明6 真值**。2026-09-24 按 civilopedia `concepts/cities_11`（社区和魅力）逐条重核，
 *    见 `docs/基地/4-参照/参照-文明6地形与地貌.md` 第五节。不要凭印象改。
 */
struct FAppealParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Appeal 段（ER-6-10D D-6），这里只有字段与说明

	/** 单元格处于山脉之上 +4。⚠️ 这是**一项加值**，周围的加减照样算（原先写成「恒为 4、不受周围影响」，与页面不符） */
	int32 MountainAppeal;

	/** 每个相邻的树林 */
	int32 WoodsBonus;

	/** 每个相邻的海岸（湖泊不在这里，走 RiverOrLakeBonus） */
	int32 WaterBonus;

	/** 每个相邻的山脉 */
	int32 MountainNeighborBonus;

	/** 每个相邻的绿洲 */
	int32 OasisBonus;

	/** 单元格位于河流或湖泊上 —— 只算一次 */
	int32 RiverOrLakeBonus;

	/** 每个相邻的自然奇观（本作的神迹） */
	int32 NaturalWonderBonus;

	/** 每个相邻的雨林 / 沼泽 / 泛滥平原 */
	int32 UnpleasantFeaturePenalty;

	/** 每个相邻的矿山 / 采石场 */
	int32 ExtractiveImprovementPenalty;

	/** 每个相邻的工业区 / 军营 / 机场 / 太空港 */
	int32 UglyDistrictPenalty;

	/** 每个相邻的圣地 / 剧院广场 / 娱乐中心 / 自然保护区 */
	int32 PleasantDistrictBonus;
};


namespace XWAppeal
{
	/**
	 * ⭐ 算一格的魅力度（全量，不走缓存）。
	 *
	 * ⭐ 山脉格自身 +4，再照常加减周围（civilopedia cities_11）。
	 */
	XWCORE_API int32 Compute(int32 TileIndex, const FWorldMap& Map,
		const FHexGrid& Grid, const FDistrictRegistry& Districts,
		const FAppealParams& Params);

	/**
	 * ⭐⭐ 把标脏的格子重算一遍。
	 *
	 * @return 实际改变了几格
	 */
	XWCORE_API int32 RecomputeDirty(FWorldMap& Map, const FHexGrid& Grid,
		const FDistrictRegistry& Districts, const FAppealParams& Params,
		TSet<int32>& DirtyTiles);

	/** 一座城领土内的平均魅力 —— ⭐ 忠诚度那一条压力源要用 */
	XWCORE_API float ComputeAverage(const TArray<int32>& Tiles, const FWorldMap& Map);

	/**
	 * 「这种改良是不是采掘类（拉低魅力）」的判定（解耦 J4）：改良在自己的 cpp 里用
	 * `FXWAppealExtractiveRegistrar` 登记，魅力不回头调改良。有一个说是就算；没人登记时一律不算。
	 */
	using FExtractiveImprovementCheck = bool (*)(FImprovementId Id);
	XWCORE_API void AddExtractiveCheck(FExtractiveImprovementCheck Check);
}

/** 在 .cpp 里用：`static FXWAppealExtractiveRegistrar GReg(&IsExtractive);` */
struct XWCORE_API FXWAppealExtractiveRegistrar
{
	explicit FXWAppealExtractiveRegistrar(XWAppeal::FExtractiveImprovementCheck Check) { XWAppeal::AddExtractiveCheck(Check); }
};
