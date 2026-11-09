// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Vision/VisionTypes.h"
#include "World/WorldMap.h"

class FCityRegistry;

class FEntityRegistry;
class FHexGrid;
class FMapOccupancy;
struct FCivilizationProgress;
struct FResourceDefinition;

/**
 * ============================================================================
 * FCivilizationKnowledge —— 一个文明「以为的世界」
 * ============================================================================
 *
 * ⭐ **这是设计里"AI 会误判"的实现基座。**
 *
 * 一份 FWorldMap 的**副本**。可见的格子每回合从真实地图同步，
 * **不可见的格子保持最后一次看到的样子**。
 *
 * 这一份数据结构同时实现三件事：
 *   1. 三态迷雾（未探索 / 已探索不可见 / 可见）
 *   2. "已探索但不可见时，显示最后看到的样子"
 *   3. **AI 基于它以为的世界做决策**
 *
 * 【为什么用完整副本而不是只存差异】
 *   完整副本：8 文明 × 4536 格 × 16 字节 ≈ 580KB。加上记忆约 1.3MB。
 *   只存差异省内存，但复杂得多。这点内存换实现的简单非常值 ——
 *   而且这份副本本身就是"AI 眼里的世界"，调试时能直接可视化出来对比。
 *
 * 【AI 必须只读这里，不读真实地图】
 *   这是纪律问题：只要有一处 AI 图省事直接查了真相，
 *   "AI 会误判"就变成了"AI 偶尔会误判"，而那比完全不误判更糟 ——
 *   行为不可解释，调也没法调。
 * ============================================================================
 */
class XWCORE_API FCivilizationKnowledge
{
public:
	/** 按地图尺寸初始化。全图未探索。 */
	void Initialize(int32 Width, int32 Height);

	bool IsValid() const { return BelievedMap.IsValid(); }

	// --- 认知中的地图 -------------------------------------------------

	/** 这个文明**以为**的地图。AI 应当只读这个，不读真相。 */
	const FWorldMap& GetBelievedMap() const { return BelievedMap; }
	FWorldMap& GetBelievedMapMutable() { return BelievedMap; }

	// --- 迷雾 ---------------------------------------------------------

	ETileVisibility GetVisibility(int32 TileIndex) const
	{
		return Visibility.IsValidIndex(TileIndex)
			? Visibility[TileIndex] : ETileVisibility::Unexplored;
	}

	bool IsExplored(int32 TileIndex) const
	{
		return GetVisibility(TileIndex) != ETileVisibility::Unexplored;
	}

	bool IsVisible(int32 TileIndex) const
	{
		return GetVisibility(TileIndex) == ETileVisibility::Visible;
	}

	int32 GetExploredCount() const;
	int32 GetVisibleCount() const;

	// --- 对他人的记忆 -------------------------------------------------

	const FLastKnownOccupant& GetLastKnownOccupant(int32 TileIndex) const;

	/**
	 * 这个文明认为这一格有什么资源（2026-09-26，ER-6-3 1-e）。
	 *
	 * 两条都过才算有：**见过**（认知地图里有这格）且**学会认**（`XWResources::IsVisibleTo`）。
	 * ⚠️ 认知地图抄的是整格真相、资源也在里面，科技层在这里查 ——
	 *    于是学会放牧的那一刻，所有见过的格上的马一起冒出来（文明6 就是这样）。
	 * ⭐ AI 与一切「替文明做判断」的逻辑查资源只走这里，不读真相。
	 */
	const FResourceDefinition* GetPerceivedResource(int32 TileIndex,
		const FCivilizationProgress& Progress) const;

	// --- 情报层级 -----------------------------------------------------

	/**
	 * 对某个文明的情报层「额外授予」：间谍、犹格的权柄这类直接给某一层的来源（现在还没有来源在写）。
	 * ⚠️ 这只是一部分。**实际情报层只认 `XWDiplomacy::GetIntelLevel`**（= max(额外授予, 外交算出来的)），
	 *    别处一律不要直接读这里（外交 w3，用户 2026-10-03 定「只留一份说法」）。
	 */
	EIntelLayer GetIntelGrant(FCivilizationHandle Target) const;
	void SetIntelGrant(FCivilizationHandle Target, EIntelLayer Level);


	// --- 更新 ---------------------------------------------------------

	/**
	 * 按当前视野刷新认知。
	 *
	 * @param VisibleTiles 此刻能看见的格子
	 * @param Truth        真实地图
	 * @param Registry     用于解析格子上的人属于谁
	 * @param Occupancy    用于查格子上有谁
	 * @param CurrentTurn  记录"上次看到是第几回合"
	 */
	void RefreshFromVisibility(const TSet<int32>& VisibleTiles,
		const FWorldMap& Truth,
		const FEntityRegistry& Registry,
		const FMapOccupancy& Occupancy,
		int32 CurrentTurn);

	friend FArchive& operator<<(FArchive& Ar, FCivilizationKnowledge& Knowledge);

private:
	FWorldMap BelievedMap;
	TArray<ETileVisibility> Visibility;
	TArray<FLastKnownOccupant> LastKnownOccupants;

	TMap<FCivilizationHandle, EIntelLayer> IntelGrants;
};


/**
 * ============================================================================
 * FKnowledgeSystem —— 所有文明的认知
 * ============================================================================
 *
 * 每回合为每个文明重算视野、刷新认知。
 */
class XWCORE_API FKnowledgeSystem
{
public:
	void Reset();

	/** 为某文明建立认知（开局时调用） */
	void InitializeCivilization(FCivilizationHandle Civilization, int32 Width, int32 Height);

	const FCivilizationKnowledge* Find(FCivilizationHandle Civilization) const;
	FCivilizationKnowledge* Find(FCivilizationHandle Civilization);

	int32 Num() const { return Knowledge.Num(); }

	/**
	 * 算出某文明此刻能看见哪些格。
	 *
	 * 视野源是它**在地图上**的人，和它的城：城中心按站在那格的人算，本城的领土全部可见（旧 H-157）。
	 * 站得高看得远（丘陵/山脉加成）。Cities 为空时只算人。
	 * CitySight：城中心额外加的视野半径（效果骨架 `VisionRadius`，3d-7，由调用方算好传进来；空 = 不加）。
	 * ⏳ 尚未实现视线遮挡，见 FVisionParams 的说明。
	 */
	static void ComputeVisibleTiles(FCivilizationHandle Civilization,
		const FEntityRegistry& Registry,
		const FWorldMap& Truth,
		const FHexGrid& Grid,
		const FVisionParams& Params,
		TSet<int32>& OutVisibleTiles,
		const FCityRegistry* Cities = nullptr,
		const TMap<FCityHandle, int32>* CitySight = nullptr);

	/** 刷新一个文明的认知。ExtraTiles：调用方另算的额外视野（使节常驻的首都，2.0 落地 B8-5；空 = 不加） */
	void RefreshCivilization(FCivilizationHandle Civilization,
		const FEntityRegistry& Registry,
		const FWorldMap& Truth,
		const FMapOccupancy& Occupancy,
		const FHexGrid& Grid,
		const FVisionParams& Params,
		int32 CurrentTurn,
		const FCityRegistry* Cities = nullptr,
		const TMap<FCityHandle, int32>* CitySight = nullptr,
		const TSet<int32>* ExtraTiles = nullptr);

	/** 刷新所有文明的认知（ExtraTiles 按文明给） */
	void RefreshAll(const FEntityRegistry& Registry,
		const FWorldMap& Truth,
		const FMapOccupancy& Occupancy,
		const FHexGrid& Grid,
		const FVisionParams& Params,
		int32 CurrentTurn,
		const FCityRegistry* Cities = nullptr,
		const TMap<FCityHandle, int32>* CitySight = nullptr,
		const TMap<FCivilizationHandle, TSet<int32>>* ExtraTiles = nullptr);

	friend FArchive& operator<<(FArchive& Ar, FKnowledgeSystem& System)
	{
		XWArchive::SerializeSorted(Ar, System.Knowledge);
		return Ar;
	}

private:
	TMap<FCivilizationHandle, FCivilizationKnowledge> Knowledge;
};

/**
 * 格的视野来源（第一版落地 L9b，哨石场）：本国城领土里的这一格给多少视野（按站在那格的人算，基础视野 + 它；没有 = 0）。
 * 改良那边登记，视野不回头调改良
 */
namespace XWVision
{
	using FTileSightFn = int32 (*)(const FTile& Tile);
	XWCORE_API void SetTileSight(FTileSightFn Fn);
}

/** 在 .cpp 里用：`static FXWTileSightRegistrar GSight(&TileSight);` */
struct XWCORE_API FXWTileSightRegistrar
{
	explicit FXWTileSightRegistrar(XWVision::FTileSightFn Fn) { XWVision::SetTileSight(Fn); }
};
