// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FEntityRegistry;
struct FPerson;
class FHexGrid;

/**
 * ============================================================================
 * FMapOccupancy —— 「哪一格上有谁」的索引
 * ============================================================================
 *
 * 【为什么要索引，不直接遍历所有人】
 *   控制区判定、战斗、拾取、AI 的威胁评估，都会高频问"这格上有谁"。
 *   每次都遍历全部的人，在 AI 每回合成千上万次查询下会很难看。
 *
 * 【这是派生数据】
 *   真相在 `FPerson::TileIndex`。本索引可以随时从注册表重建。
 *   所以它**不进存档** —— 读档后 Rebuild 一次即可，
 *   避免存了两份可能不一致的数据。
 *
 * 【稀疏存储】
 *   一个文明二十来人，八个文明也才百余人，而地图有四千多格。
 *   用 TMap 只存有人的格子，比开一个四千多项的数组更合适。
 */
class XWCORE_API FMapOccupancy
{
public:
	/** 从注册表重建整个索引 */
	void Rebuild(const FEntityRegistry& Registry);

	void Reset() { TileToPeople.Reset(); }

	/** 某人从一格移到另一格。From 或 To 为 INDEX_NONE 表示离开/进入地图 */
	void OnPersonMoved(FPersonHandle Person, int32 FromTile, int32 ToTile);

	/** 某人离开地图（进城、死亡） */
	void OnPersonRemoved(FPersonHandle Person, int32 FromTile);

	/** 这格上的所有人 */
	TConstArrayView<FPersonHandle> GetPeopleAt(int32 TileIndex) const;

	bool IsOccupied(int32 TileIndex) const { return GetPeopleAt(TileIndex).Num() > 0; }

	/** 这格上有没有不属于指定文明的人 */
	bool HasForeignerAt(int32 TileIndex, FCivilizationHandle Viewer,
		const FEntityRegistry& Registry) const;

	/**
	 * 这格是否处在**敌对者的控制区**内 —— 即它自身或相邻格上有**站着的**、与 Viewer 敌对的人
	 * （口径 `XWRelations::BlocksZoneOfControl`：敌对的挡，外交关系「戒备」的也挡。外交 w1）。
	 * 倒下的人不施加控制区。
	 */
	bool IsInHostileZoneOfControl(int32 TileIndex, const FPerson& Viewer,
		const FEntityRegistry& Registry, const FHexGrid& Grid) const;

	int32 GetOccupiedTileCount() const { return TileToPeople.Num(); }

	/**
	 * MF.7 存档：直接存每格的人列表 —— ⚠️ 不用 Rebuild 重建，
	 * 同格多人的先后顺序会影响后续逻辑，重建出来的顺序和原来不一定一样。
	 */
	friend FArchive& operator<<(FArchive& Ar, FMapOccupancy& Occ)
	{
		XWArchive::SerializeSorted(Ar, Occ.TileToPeople);
		return Ar;
	}

private:
	TMap<int32, TArray<FPersonHandle>> TileToPeople;
};
