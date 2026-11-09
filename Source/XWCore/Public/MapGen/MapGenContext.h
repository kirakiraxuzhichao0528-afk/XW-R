// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenTypes.h"
#include "MapGen/SemanticTags.h"
#include "World/TileTypes.h"

/**
 * ============================================================================
 * FMapGenContext  —— 地图生成的中间数据
 * ============================================================================
 *
 * 所有 Pass 都读写它。每个 Pass 的签名统一为「读 Context → 写 Context」，
 * 因此可以单独构造、单独测试、单独可视化、可跳过。
 *
 * 【随机性的分发 —— 这一条很重要】
 *   每个 Pass 用 MakeStream(PassIndex) 取自己**独立的**随机流，
 *   而不是共用一个全局流。
 *
 *   为什么：共用一个流的话，改动某个 Pass 的抽取次数会让**后面所有 Pass**
 *   的随机序列整体错位 —— 你只想调一下板块数量，结果整张图的资源分布全变了，
 *   调参会变成一场噩梦。
 *
 *   独立流保证：**改一个 Pass 的参数，只影响它自己和依赖它的下游。**
 * ============================================================================
 */
class XWCORE_API FMapGenContext
{
public:
	FMapGenContext() = default;

	/** 按参数分配所有场。会清空既有数据。 */
	void Initialize(const FMapGenParams& InParams);

	bool IsValid() const { return Params.IsValid() && Height.IsValid(); }

	const FMapGenParams& GetParams() const { return Params; }

	int32 GetFieldWidth() const { return FieldWidth; }
	int32 GetFieldHeight() const { return FieldHeight; }
	int32 GetFieldCellCount() const { return FieldWidth * FieldHeight; }

	/**
	 * 取某个 Pass 专属的随机流。
	 * 同一个 (地图种子, PassIndex) 恒得同一个流。
	 */
	FRandomStream MakeStream(int32 PassIndex) const;

	/** 把栅格坐标转成归一化的 [0,1) 横向 / [0,1] 纵向位置 */
	FORCEINLINE float NormalizedX(int32 X) const { return static_cast<float>(X) / static_cast<float>(FieldWidth); }
	FORCEINLINE float NormalizedY(int32 Y) const
	{
		return (FieldHeight > 1) ? static_cast<float>(Y) / static_cast<float>(FieldHeight - 1) : 0.0f;
	}

	/** 纬度：赤道为 0，两极为 1 */
	FORCEINLINE float LatitudeFactor(int32 Y) const
	{
		return FMath::Abs(NormalizedY(Y) * 2.0f - 1.0f);
	}

	// --- 高分辨率栅格上的场 ---------------------------------------------

	/** Pass 1 产出：每格属于哪个板块 */
	TArray<int16> PlateId;

	/** Pass 1 产出：离板块边界有多近。1 = 正在边界上，0 = 远离边界 */
	FScalarField BoundaryProximity;

	/** Pass 1 产出：边界的相对运动。正 = 碰撞（隆起），负 = 张裂（下陷） */
	FScalarField Convergence;

	/** Pass 1 产出：板块列表 */
	TArray<FPlateInfo> Plates;

	/** Pass 2 产出：归一化到 [0,1] 的高度场 */
	FScalarField Height;

	/**
	 * Pass 2 产出：**高分辨率栅格上**的海平面（归一化高度）。
	 * ⚠️ 不是参数，是按 TargetLandRatio 从高度分布反推出来的。
	 *
	 * 只服务于气候模拟（哪里蒸发、哪里降雨）。**不要用它判断游戏地图上的水陆** ——
	 * 那要用 HexSeaLevel。
	 */
	float SeaLevel = 0.0f;

	/** 高度是否在海平面之上 */
	FORCEINLINE bool IsLand(int32 CellIndex) const { return Height[CellIndex] > SeaLevel; }

	/** Pass 3 产出：温度场 [0,1]，1 = 最热 */
	FScalarField Temperature;

	/**
	 * Pass 4 产出：纬向风。正 = 吹向东，负 = 吹向西，绝对值为风力。
	 * 只做东西向 —— 雨影主要由纬向风产生（安第斯、落基山皆如此）。
	 */
	FScalarField WindZonal;

	/** Pass 5 产出：降水场 [0,1] */
	FScalarField Rainfall;

	// --- 降采样到 Hex 之后的数据 ----------------------------------------
	// 从这里开始，数据的单位是**六边形格**，不再是高分辨率栅格。

	int32 GetHexTileCount() const { return Params.HexWidth * Params.HexHeight; }

	TArray<float> HexHeight;
	TArray<float> HexTemperature;
	TArray<float> HexRainfall;

	/** 起伏（平地 / 丘陵 / 山脉）：丘陵按丘陵度、山按脊线 / 高地山群 / 平原孤山三种来源挑（L9c 地图 M1） */
	TArray<EElevationType> HexElevation;

	/** 内容兜底（L9c 地图 M2）：就地改出来的神迹几座、改了几格；补放的资源几处、为它改了几格 */
	int32 LandmarkCarved = 0;
	/** 台地工序的河谷削低了几格（2026-11-01） */
	int32 RiverValleyLowered = 0;
	int32 LandmarkCarvedTiles = 0;
	int32 ResourceTopUps = 0;
	int32 ResourceCarvedTiles = 0;

	/** 大平原（盆地）：1 = 这格在低频噪声圈出的大平原里，不撒孤山与台地、丘陵少放（L9c 地图 M1） */
	TArray<uint8> HexBasin;

	/** Pass 7 产出：基础地形 */
	TArray<ETerrainType> HexTerrain;

	/** Pass 7 产出：地貌 */
	TArray<EFeatureType> HexFeature;

	/** 地质 Pass 产出：每格离板块边界多近（0 ~ 255，留到地图上给地震读，2.0 落地 B8b-1） */
	TArray<uint8> HexPlateProximity;

	/**
	 * Pass 8 产出：河流。低 6 位对应 EHexDirection 的 6 条边。
	 * 布局与 FTile::RiverEdges 一致，M0.3e 转写进 FWorldMap 时可直接搬。
	 * ⚠️ 一条边被两格共享，两侧都要写（与 FWorldMap::SetRiverOnEdge 同一约定）。
	 */
	TArray<uint8> HexRiverEdges;

	// --- Pass 9 大陆标记 -------------------------------------------------
	/**
	 * 每格所属的大陆编号；水域为 INDEX_NONE。
	 * 神迹的"每大陆至少一个"、起始点的公平分配、语义地标的"最大的大陆"都要用它，
	 * 所以单独算一次共享。
	 */
	TArray<int32> HexContinentId;

	/** Pass 15 高度层与坡（2026-09-26）。见 `FTileTerrace` */
	TArray<FTileTerrace> HexTerrace;

	/** Pass 15 顺手记的：这一格是不是本块陆地「走得通的主体」那一片（1 = 是）；出生点评分用（2026-10-03） */
	TArray<uint8> HexWalkMainPiece;

	/** Pass 17 树根（2.0 落地 B2-3）：这一格是不是树根（1 = 是）；树根中心格（理性之树投影正中） */
	TArray<uint8> HexTreeRoot;
	int32 TreeCenterTile = INDEX_NONE;
	FORCEINLINE bool IsTreeRoot(int32 HexIndex) const { return HexTreeRoot.IsValidIndex(HexIndex) && HexTreeRoot[HexIndex] != 0; }

	/** 每个大陆的格数，下标即大陆编号 */
	TArray<int32> ContinentSizes;

	// --- Pass 10~13 的产出 -----------------------------------------------

	/** Pass 10 产出：资源。指向占位资源表的下标，INDEX_NONE = 无 */
	TArray<int32> HexResource;

	/** Pass 11 产出：每个神迹的锚点格（第一格）。下标与下面两项对齐 */
	TArray<int32> LandmarkTiles;

	/** Pass 11 产出：每个神迹是神迹表里的第几种（= XWLandmarks::GetAll() 的下标） */
	TArray<int32> LandmarkDefIndices;

	/** Pass 11 产出：每个神迹占的全部格子（第一格是锚点） */
	TArray<TArray<int32>> LandmarkShapes;

	/** Pass 11 产出：每个神迹分到的中立术式（ER-4-3b） */
	TArray<TArray<FName>> LandmarkRewards;

	/** Pass 12 产出：各文明的起始格 */
	TArray<int32> StartPositions;

	/** Pass 12 的中间产物：每格作为起始点的评分（调试可视化用） */
	TArray<float> HexStartScore;

	/** Pass 13 产出：语义地标。剧情事件靠它引用"地方"而不是坐标 */
	FSemanticTagTable SemanticTags;

	/** 神迹投放时的重试次数，用于验收统计 */
	int32 LandmarkPlacementRetries = 0;

	/**
	 * ★ **Hex 分辨率上**的海平面 —— 游戏地图水陆判定的唯一依据。
	 *
	 * 为什么不能沿用 SeaLevel：降采样时高度**偏向了最大值**（为了保住山脉不被平均掉），
	 * 整体被抬高，直接沿用会让实际陆地占比高于目标。
	 * 玩家玩的是 hex 地图，所以目标陆地占比必须落在 hex 上才算数。
	 */
	float HexSeaLevel = 0.0f;

	/** Hex 分辨率下是否为陆地 */
	FORCEINLINE bool IsHexLand(int32 HexIndex) const
	{
		return HexHeight.IsValidIndex(HexIndex) && HexHeight[HexIndex] > HexSeaLevel;
	}

private:
	FMapGenParams Params;
	int32 FieldWidth = 0;
	int32 FieldHeight = 0;
};
