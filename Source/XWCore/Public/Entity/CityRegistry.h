// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/CityTypes.h"

class FEntityRegistry;
class FHexGrid;
class FMapOccupancy;
class FWorldMap;

/**
 * ============================================================================
 * FCityRegistry —— 城市的所有权中心
 * ============================================================================
 *
 * 与 FEntityRegistry 同样的思路：**跨对象的一致性由这里保证**。
 *
 * 城市涉及三重双向引用：
 *   城市 ↔ 文明     文明知道自己有哪些城
 *   城市 ↔ 市民     人知道自己在哪座城，城知道自己有谁
 *   城市 ↔ 地块     一格只能属于一座城
 *
 * 让调用方自己维护这三重关系，必然会有漏。
 * 尤其"一格只能属于一座城" —— 漏了会出现两座城同时在同一格上收产出，
 * 而这种 bug 只会表现为"数值不太对"，极难定位。
 * ============================================================================
 */
class XWCORE_API FCityRegistry
{
public:
	void Reset();

	// --- 查询 ---------------------------------------------------------

	FCity* Find(FCityHandle Handle);
	const FCity* Find(FCityHandle Handle) const;

	int32 Num() const { return Cities.Num(); }
	void GetAllCities(TArray<FCityHandle>& OutHandles) const { Cities.GetAllHandles(OutHandles); }

	template <typename TFunc>
	void ForEachCity(TFunc&& Func) const { Cities.ForEach(Forward<TFunc>(Func)); }

	template <typename TFunc>
	void ForEachCityMutable(TFunc&& Func) { Cities.ForEachMutable(Forward<TFunc>(Func)); }

	/** 这一格属于哪座城。无主时返回无效句柄 */
	FCityHandle GetTileOwner(int32 TileIndex) const;

	/**
	 * ⭐ 领土版本号——只在地块归属**真的变了**（`ClaimTile` 新占一格 /
	 * `DestroyCity` 释放地块）时才自增。
	 *
	 * 呈现层（边界高亮，BV-3）拿它跟自己上一次看到的版本比对，不同才重建
	 * 边界线，省得每回合无脑全量重扫。⚠️ 不进存档——旧档加载后版本从 0
	 * 起跳，呈现层的哨兵值天然不等于它，会自然触发一次重建，不需要特殊处理。
	 */
	int32 GetBorderVersion() const { return BorderVersion; }

	/** 某文明的所有城市 */
	void GetCitiesOf(FCivilizationHandle Civilization, TArray<FCityHandle>& OutHandles) const;

	/**
	 * ⭐⭐ 这个文明的**首都** —— ⚠️ 「文明库」就是首都的国库（2026-09-22 用户定）。
	 *
	 * ⭐ 首都没了（城破 / 被占）就退回**按槽位序的第一座城** ——
	 *    ⚠️ 不返回无效句柄，⭐ 否则「挖到的东西直接进库」会在首都一失守时静默丢件。
	 * ⚠️ 一座城都没有时才返回无效句柄。
	 */
	FCityHandle GetCapitalOf(FCivilizationHandle Civilization) const;

	/** 文明的王：首都城主（首都确实是这个文明的）；没有 → 无效句柄（解耦 J3 从外交移来） */

	/**
	 * 在建占格（2026-10-07 用户定；解耦 J6 从生产移来）：这一格是不是哪座城生产队列里区域 / 构筑神迹的目标格。
	 * 被占的格不能再排区域、神迹，不能建改良，市民不能耕（产出暂停）；从队列撤掉就放回。不另存，从队列现算
	 */
	bool IsTileReserved(int32 TileIndex) const;

	// --- 建城 ---------------------------------------------------------

	/**
	 * 这一格是不是合法的建城点（**只看地点，不看人**）。
	 *
	 * 条件：陆地、非山脉、非湖、无主、且与已有城市的距离达标。
	 */
	/**
	 * ⭐ 这一格**临淡水**吗 —— 临河，或邻格有湖（XY-7 从 `FoundCity` 里抽出来共用）。
	 *
	 * ⚠️ **不认绿洲**（文明6 是认的）—— ⭐ 这是抽出前就有的行为，原样保留，本步不改。
	 */
	static bool HasFreshWaterAt(int32 TileIndex, const FWorldMap& Map, const FHexGrid& Grid);

	/** ⭐ 这一格**临海**吗 —— 邻格有海岸（⚠️ 只认 `Coast`，原样保留） */
	static bool IsCoastalAt(int32 TileIndex, const FWorldMap& Map, const FHexGrid& Grid);

	bool IsValidCitySite(int32 TileIndex, const FWorldMap& Map, const FHexGrid& Grid,
		const FCityFoundingParams& Params) const;

	/**
	 * 收集这一格上属于指定文明、且可作为建城者的人。
	 * @return 找到的人数
	 */
	int32 GatherFoundersAt(int32 TileIndex, FCivilizationHandle Civilization,
		const FEntityRegistry& Entities, const FMapOccupancy& Occupancy,
		TArray<FPersonHandle>& OutFounders) const;

	/** 地点合法 **且** 人数够 */
	bool CanFoundCityAt(int32 TileIndex, FCivilizationHandle Civilization,
		const FEntityRegistry& Entities, const FMapOccupancy& Occupancy,
		const FWorldMap& Map, const FHexGrid& Grid,
		const FCityFoundingParams& Params) const;

	/**
	 * 建城。
	 *
	 * ⚠️ **不消耗任何人。** 本作没有消耗品单位。
	 *    规则是三个同文明的人站在同一格（正好是队伍上限），一起建城。
	 *    这三人从【在地图上】转为【在城里】，成为新城的三个市民 —— 没有人消失。
	 *
	 * 会一并处理：地块归属、市民名册、占位索引（三人离开地图）。
	 *
	 * @return 新城的句柄；条件不满足时返回无效句柄
	 */
	FCityHandle FoundCity(int32 TileIndex, FCivilizationHandle Civilization,
		FEntityRegistry& Entities, FMapOccupancy& Occupancy,
		const FWorldMap& Map, const FHexGrid& Grid,
		const FCityFoundingParams& Params, const FString& CityName);

	// --- 地块归属 -----------------------------------------------------

	/**
	 * 把一格划给某座城。
	 * 已属于别的城时会失败 —— 一格只能属于一座城。
	 */
	bool ClaimTile(FCityHandle City, int32 TileIndex);

	/**
	 * 万门归一（2.0 落地 B9-6b，用户 11-10 定对调）：Moves 里的格两两对调；Moved 里的城跟着它那片地走（城心、领土、做工照映射换），
	 * 没跟着走的城失去这一片里的格（内容已经换走了），跟着走的城留在原地、不在这一片里的格放掉；领土索引整份重建
	 */
	void SwapTerritory(const TMap<int32, int32>& Moves, const TSet<FCityHandle>& Moved);

	/** 把一格从原来的城划给 City（城中心不划；原城在那格上的工作撤掉；2.0 落地 B8-7 战争目标让出神迹那一片） */
	bool TransferTile(FCityHandle City, int32 TileIndex);

	/** 城市的工作范围（3 环，含中心） */
	void GetWorkableTiles(FCityHandle City, const FHexGrid& Grid,
		const FCityFoundingParams& Params, TArray<int32>& OutTiles) const;

	// --- 市民 ---------------------------------------------------------

	/** 把一个人加入城市（新生人口、返城的单位） */
	bool AddCitizen(FCityHandle City, FPersonHandle Person, FEntityRegistry& Entities);

	/** 一个人离开城市（派出去、死亡） */
	bool RemoveCitizen(FCityHandle City, FPersonHandle Person);

	/** 某人在这座城里属于哪座城。不在任何城里则返回无效句柄 */
	FCityHandle GetCityOf(FPersonHandle Person) const;

	// --- 销毁 ---------------------------------------------------------

	/**
	 * 摧毁一座城。会释放它占有的全部地块。
	 * ⚠️ 市民不会自动消失 —— 他们的去向（屠杀、逃散、易主）是玩法决策，
	 *    由调用方处理。
	 */
	bool DestroyCity(FCityHandle Handle);

	friend FArchive& operator<<(FArchive& Ar, FCityRegistry& Registry)
	{
		Ar << Registry.Cities;
		XWArchive::SerializeSorted(Ar, Registry.TileToCity);
		XWArchive::SerializeSorted(Ar, Registry.PersonToCity);
		return Ar;
	}

private:
	TXWRegistry<FCity, FXWCityTag2> Cities;

	/** 地块 → 城市。稀疏存储，只记有主的格 */
	TMap<int32, FCityHandle> TileToCity;

	/** 人 → 他所在的城市 */
	TMap<FPersonHandle, FCityHandle> PersonToCity;

	/** 见 `GetBorderVersion()` */
	int32 BorderVersion = 0;
};
