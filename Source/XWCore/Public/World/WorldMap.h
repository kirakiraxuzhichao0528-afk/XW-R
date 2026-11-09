// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Hex/HexGrid.h"
#include "World/TileTypes.h"

class FWorldMap;

/**
 * 地块变更通知。
 * @param TileIndex  变更的格子
 * @param Changes    变更的类型（位标志，可能是多种变更的合并）
 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTileChanged, int32 /*TileIndex*/, ETileChangeFlags /*Changes*/);


/**
 * ============================================================================
 * FWorldMap  —— 世界地图
 * ============================================================================
 *
 * 网格拓扑（FHexGrid）+ 地块内容（TArray<FTile>）+ 变更广播。
 *
 * 【为什么写入必须走 Setter】
 *   设计文档架构原则 1：**地图是活的**。地形会被神性改变、资源会被神明播撒、
 *   神迹会后天诞生。所有依赖地块的缓存（区域相邻加成、AI 选址评估、寻路）
 *   都必须能在地块变更时**局部失效重算**。
 *
 *   所以读取可以直接拿 const 引用，但**写入必须走 Setter**，由 Setter 发出变更通知。
 *   Setter 会先比较新旧值，值没变就不广播 —— 避免无意义的缓存失效。
 *
 * 【批量修改】
 *   地图生成会一次写光 4500 格，逐格广播是纯浪费。
 *   用 FWorldMapBulkScope 把这段包起来：期间只累积脏标记，退出作用域时一次性广播。
 *   作用域可嵌套（内层退出不触发，只有最外层退出才广播）。
 * ============================================================================
 */
class XWCORE_API FWorldMap
{
public:
	FWorldMap() = default;

	/** 按尺寸初始化，所有格子重置为默认值（大洋 / 平地 / 无地貌） */
	void Initialize(int32 InWidth, int32 InHeight);

	/** 是否已初始化 */
	bool IsValid() const { return Grid.IsValid() && Tiles.Num() == Grid.GetTileCount(); }

	// --- 隐藏带子（2.0 落地 B8c / B2-7）：地图最南边几行 ---------------------
	/** 带子占几行（读档时从底下往上数；没有 = 0） */
	int32 GetArenaRows() const { return ArenaRows; }
	/** 大地图几行（不含带子） */
	int32 GetMainHeight() const { return Grid.GetHeight() - ArenaRows; }
	/** 只含大地图的网格（渲染、画格子的图层用，和加带子以前一模一样） */
	FHexGrid GetMainGrid() const { return FHexGrid(Grid.GetWidth(), GetMainHeight()); }
	/** 这一格在带子里 */
	bool IsArenaTile(int32 TileIndex) const { return Grid.IsValidIndex(TileIndex) && Tiles[TileIndex].bArena; }
	/** 标成带子的一格：bVoid = 深渊（地图生成用） */
	void SetArenaTile(int32 TileIndex, bool bVoid);
	/** 带子的行数（地图生成填完带子后调） */
	void SetArenaRows(int32 Rows) { ArenaRows = Rows; }

	// --- 拓扑 -------------------------------------------------------------

	const FHexGrid& GetGrid() const { return Grid; }
	int32 GetTileCount() const { return Tiles.Num(); }

	// --- 读取 -------------------------------------------------------------

	const FTile& GetTile(int32 TileIndex) const
	{
		check(Grid.IsValidIndex(TileIndex));
		return Tiles[TileIndex];
	}

	/** 只读访问全部地块。用于批量扫描（渲染、统计、AI）。 */
	TConstArrayView<FTile> GetTiles() const { return Tiles; }

	// --- 写入（全部会发出变更通知） ---------------------------------------

	void SetTerrain(int32 TileIndex, ETerrainType NewTerrain);
	void SetElevation(int32 TileIndex, EElevationType NewElevation);
	void SetFeature(int32 TileIndex, EFeatureType NewFeature);
	void SetResource(int32 TileIndex, FResourceId NewResource);
	void SetImprovement(int32 TileIndex, FImprovementId NewImprovement);

	/** 改良「已破坏」（d4-c）。没有改良时设不上；换改良（`SetImprovement`）会清掉 */
	void SetImprovementPillaged(int32 TileIndex, bool bPillaged);

	/** ⭐ 铺路 / 拆路（M5.3）。道路是商人往返踩出来的副产品 */
	void SetRoad(int32 TileIndex, bool bHasRoad);
	void SetLandmark(int32 TileIndex, FLandmarkId NewLandmark);

	/** 高度层与坡（2026-09-26）。地图生成时写一次，之后不变，所以不广播变更 */
	const FTileTerrace& GetTerrace(int32 TileIndex) const
	{
		check(Grid.IsValidIndex(TileIndex));
		return Terraces[TileIndex];
	}
	void SetTerrace(int32 TileIndex, const FTileTerrace& NewTerrace);

	/** 离板块边界多近（0 远 ~ 255 正在边界上；地图生成写，地震读，2.0 落地 B8b-1）。与 Tiles 平行，不加宽 `FTile` */
	uint8 GetPlateProximity(int32 TileIndex) const { return PlateProximity.IsValidIndex(TileIndex) ? PlateProximity[TileIndex] : 0; }
	void SetPlateProximity(int32 TileIndex, uint8 Value) { if (PlateProximity.IsValidIndex(TileIndex)) { PlateProximity[TileIndex] = Value; } }

	/**
	 * 构筑神迹占的格（2026-09-26，ER-6-9）。稀疏表：只存有神迹的格。
	 *
	 * 放在地图上而不是世界上：区域放置、改良、建城、工作格这几处检查都只拿得到地图。
	 * 神迹归谁 = 这一格归哪座城（城易主，神迹跟着走）。
	 */
	void SetConstructedWonder(int32 TileIndex, FName WonderId);
	FName GetConstructedWonder(int32 TileIndex) const
	{
		const FName* Found = ConstructedWonders.Find(TileIndex);
		return Found ? *Found : NAME_None;
	}
	bool HasConstructedWonder(int32 TileIndex) const { return ConstructedWonders.Contains(TileIndex); }
	/** 这种神迹建在哪一格；没建返回 INDEX_NONE */
	int32 FindConstructedWonder(FName WonderId) const;
	const TMap<int32, FName>& GetConstructedWonders() const { return ConstructedWonders; }

	/**
	 * 在某条边上设置 / 清除河流。
	 *
	 * ⚠️ 一条边被两个格子共享，本函数会**同时写两侧**，
	 *    这样读取时不必去问邻居，`FTile::HasRiverOnEdge()` 永远是局部的、正确的。
	 *
	 * 若该方向越出上下边界（无邻居），则只写本侧。
	 */
	void SetRiverOnEdge(int32 TileIndex, EHexDirection Direction, bool bHasRiver);

	/** 该方向的边上是否有河 */
	bool HasRiverOnEdge(int32 TileIndex, EHexDirection Direction) const
	{
		return GetTile(TileIndex).HasRiverOnEdge(Direction);
	}

	/**
	 * 整格覆写。用于认知快照从真实地图同步。
	 *
	 * ⚠️ 走的是各字段的 Setter 路径，所以「值没变就不广播」的性质仍然成立 ——
	 *    同步时绝大多数格子其实没有变化，逐格暴力广播会把下游缓存全部推倒重算。
	 *
	 * ⚠️ 河流直接按位掩码覆写，**不走 SetRiverOnEdge** ——
	 *    那个接口会连带修改邻居，而这里是"照抄真相"，邻居自会各自同步。
	 */
	void CopyTileFrom(int32 TileIndex, const FTile& Source);

	// --- 变更通知 ---------------------------------------------------------

	/** 订阅地块变更。订阅者应自行按位标志过滤自己关心的变更类型。 */
	FOnTileChanged& OnTileChanged() { return TileChangedDelegate; }

	// --- 序列化 -----------------------------------------------------------

	friend FArchive& operator<<(FArchive& Ar, FWorldMap& Map);

private:
	friend class FWorldMapBulkScope;

	/** 记录一次变更：批量作用域内累积，否则立即广播 */
	void MarkChanged(int32 TileIndex, ETileChangeFlags Changes);

	void EnterBulk();
	void ExitBulk();

	FHexGrid Grid;
	TArray<FTile> Tiles;
	/** 隐藏带子占几行（不进存档：读档时按格子的 bArena 数出来） */
	int32 ArenaRows = 0;

	/** 与 Tiles 平行：高度层与坡。见 `FTileTerrace` */
	TArray<FTileTerrace> Terraces;

	/** 与 Tiles 平行：离板块边界多近（B8b-1） */
	TArray<uint8> PlateProximity;

	/** 构筑神迹：格 → 神迹 Id（稀疏） */
	TMap<int32, FName> ConstructedWonders;

	FOnTileChanged TileChangedDelegate;

	// --- 批量修改的状态 ---
	int32 BulkDepth = 0;

	/** 与 Tiles 等长。批量期间累积每格的脏标记。 */
	TArray<ETileChangeFlags> PendingFlags;

	/** 批量期间被碰过的格子。用 PendingFlags 判空来保证不重复入列。 */
	TArray<int32> PendingIndices;
};


/**
 * 批量修改作用域（RAII）。
 *
 * 期间的所有变更只累积不广播，退出最外层作用域时按格子一次性广播合并后的标志。
 * 地图生成、大范围地形改造都应该用它包起来。
 *
 *     {
 *         FWorldMapBulkScope Scope(Map);
 *         // ... 写 4500 格 ...
 *     }   // ← 这里才广播
 */
class XWCORE_API FWorldMapBulkScope
{
public:
	explicit FWorldMapBulkScope(FWorldMap& InMap)
		: Map(InMap)
	{
		Map.EnterBulk();
	}

	~FWorldMapBulkScope()
	{
		Map.ExitBulk();
	}

	FWorldMapBulkScope(const FWorldMapBulkScope&) = delete;
	FWorldMapBulkScope& operator=(const FWorldMapBulkScope&) = delete;

private:
	FWorldMap& Map;
};

class FXWWorld;

