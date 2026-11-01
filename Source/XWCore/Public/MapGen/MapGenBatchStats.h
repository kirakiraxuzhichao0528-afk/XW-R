// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/TileTypes.h"

class FMapGenContext;

/**
 * ============================================================================
 * FMapGenBatchStats  —— 批量生成的统计
 * ============================================================================
 *
 * 【为什么必须有这个】
 *   地图生成器是本项目里**最难「看出对不对」**的部分。
 *   四个种子全绿，只能说明那四张图没问题；而真正会咬人的是
 *   「一千张里有三张神迹放不满」这种事 —— 肉眼永远撞不见。
 *
 *   所以 M0 的验收标准从一开始就定的是**统计**而不是抽查。
 *
 * 【为什么放在 XWCore 而不是编辑器里】
 *   ⭐ 累加逻辑是纯计算，不碰 Engine。放这里的话，
 *      编辑器按钮和将来的自动化测试**共用同一份统计口径** ——
 *      否则两边的数字会慢慢对不上，而那种偏差没人会发现。
 *
 * 【用法】
 *      FMapGenBatchStats Stats;
 *      for (每张图) { Generate(...); Accumulate(Context, 耗时, Stats); }
 *      FString Report = Stats.ToReport();
 * ============================================================================
 */
struct XWCORE_API FMapGenBatchStats
{
	/** 已累加的地图张数 */
	int32 MapCount = 0;

	// --- 海陆 -------------------------------------------------------------
	float LandRatioSum = 0.0f;
	float LandRatioMin = TNumericLimits<float>::Max();
	float LandRatioMax = 0.0f;

	/** 目标陆地占比。⚠️ 取自第一张图的参数，用于算偏差 */
	float TargetLandRatio = 0.0f;

	// --- 群系与起伏（累计格数，输出时除以总格数） ---------------------------
	int64 TerrainCells[(int32)ETerrainType::Num] = {};
	int64 FeatureCells[(int32)EFeatureType::Num] = {};
	int64 HillCells = 0;
	int64 MountainCells = 0;
	int64 LandCells = 0;
	int64 TotalCells = 0;

	// --- 水文 -------------------------------------------------------------
	/** 河段数（边）。⚠️ 一条边被两格各记一次，输出时已除以 2 */
	int64 RiverEdgeHalves = 0;
	int64 LandNextToRiverCells = 0;
	int64 LakeCells = 0;
	/** 河边落差（2026-11-01 河谷）：两侧都是陆地的河边条数；其中两侧层不同的；同层但起伏不同（丘陵 / 山挨着别的）的；河谷削低的格；孤台格 */
	int64 RiverBankEdges = 0;
	int64 RiverTierCliffEdges = 0;
	int64 RiverReliefWallEdges = 0;
	int64 RiverValleyLowered = 0;
	int64 StrandedTiles = 0;

	// --- 神迹（硬约束满足率是 M0 验收的核心指标） ---------------------------
	/** 总数达标 **且** 每块够大的大陆都有的图数 */
	int32 LandmarkConstraintOkMaps = 0;
	int64 LandmarkRetryTotal = 0;
	int32 LandmarkRetryMax = 0;
	int64 LandmarkTotal = 0;

	// --- 起始点 -----------------------------------------------------------
	/** 数量达标且互不重复的图数 */
	int32 StartConstraintOkMaps = 0;

	/**
	 * 各图**图内**起始点评分的方差之和。
	 * ⭐ 量的是「同一局里各文明起得公不公平」，不是跨图比较。
	 */
	double StartScoreVarianceSum = 0.0;

	// --- 语义地标 ---------------------------------------------------------
	int32 SemanticTagPresentMaps = 0;
	int64 SemanticTagTotal = 0;

	// --- 地形混合与起伏（L9c 地图 M1）：城址 = 每隔 4 行 4 列取一格能建城的陆地，看它半径 2（19 格）---
	int64 SiteCount = 0;
	int64 SiteTerrainKinds = 0;      // 累计：城址里有几种陆地地形
	int64 SiteComboKinds = 0;        // 累计：几种「地形 + 起伏」
	int64 SiteFullKinds = 0;         // 累计：几种「地形 + 起伏 + 地貌」（林子、雨林、沼泽……也算）
	int64 SiteMultiTier = 0;         // 有 ≥ 2 个高度层的城址数
	double LargestTerrainPatchShare = 0.0;   // 累计每张图：同一种地形最大连片 ÷ 陆地
	int64 LargestHillPatch = 0;      // 累计每张图：丘陵最大连片格数
	int64 LargestMountainPatch = 0;  // 累计每张图：山最大连片格数
	int64 LargestPlain = 0;          // 累计每张图：最大一片「平地、草原或平原、没有林子沼泽」
	int64 LowlandMountains = 0;      // 累计：高度低于陆地中位数的山格

	// --- 内容兜底（L9c 地图 M2）---
	int32 MapsAllLandmarks = 0;      // 神迹表里的全放下了的图数
	int32 MapsAllResources = 0;      // 每种资源都够下限的图数
	int64 LandmarkCarvedTotal = 0;   // 就地改出来的神迹座数
	int64 LandmarkCarvedTileTotal = 0;
	int64 ResourceTopUpTotal = 0;    // 补放的资源处数
	int64 ResourceCarvedTileTotal = 0;

	// --- 资源与耗时 -------------------------------------------------------
	int64 ResourceCells = 0;
	double TotalMs = 0.0;
	double MaxMs = 0.0;

	/** 生成后 Context 结构不完整的图数（应恒为 0） */
	int32 MalformedMaps = 0;

	/** 输出一份可读的文本报告 */
	FString ToReport() const;
};

namespace XWMapGenBatch
{
	/** 把一张已生成的图累加进统计 */
	XWCORE_API void Accumulate(const FMapGenContext& Context, double ElapsedMs,
		FMapGenBatchStats& InOutStats);
}
