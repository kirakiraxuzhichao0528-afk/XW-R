// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 空间影响骨架（骨架-空间，2026-10-19 用户定；`C0-15`、`C1-12`）：「某处对周围几格有影响」、距离与衰减都走这里，系统不自己数格子。
 *
 * 地图有高低差（高度层、坡、断崖），所以距离有四种（`ESpatialDistance`）。范围写在目录 `Ranges.csv`（Id、距离、半径、衰减），
 * 各系统按 Id 取用。查询的结构借 UE EQS「生成候选 → 筛」；有障碍的范围用限步洪水填充（借 Red Blob Games），
 * 结果与遍历顺序无关、按距离再按格号 / 句柄排好（`C0-04`）。
 *
 * 网格（`FHexGrid`）、地图生成、移动寻路、视野这些底层本身就是算距离的地方，不走这里（骨架卡登记为例外）。
 */

/** 距离怎么算 */
enum class ESpatialDistance : uint8
{
	Hex = 0,    // 格距：纯六边形格数
	Cliff,      // 断崖距离：格距 + 两端高度层差 N（N ≥ 2）时多算 N − 1（与战斗射程同一套）
	Walk,       // 步行距离：按真实地图寻路的规矩（断崖、坡、水、地形）一步步走过去要几步，走不到不算
	Adjacent,   // 相邻：六个邻格，隔着断崖（高度层差 ≥ 2）的不算；半径只认 0 / 1

	Num
};

/** 随距离怎么衰减（返回 0 ~ 1 的权重，反比例外） */
enum class ESpatialFalloff : uint8
{
	None = 0,     // 不衰减：范围内都是 1
	Linear,       // 线性：1 − 距离 / (半径 + 1)
	Inverse,      // 反比：1 / 距离（距离 0 算 1；公民压力那种「人口 ÷ 距离」）
	Exponential,  // 指数：参数 ^ 距离（参数默认 0.5）

	Num
};

XWCORE_API const TCHAR* GetSpatialDistanceId(ESpatialDistance Kind);
XWCORE_API const TCHAR* GetSpatialFalloffId(ESpatialFalloff Falloff);

/** 范围目录 `Ranges.csv` 的一行 */
struct FRangeDef
{
	FName Id;
	ESpatialDistance Distance = ESpatialDistance::Hex;
	int32 Radius = 0;
	ESpatialFalloff Falloff = ESpatialFalloff::None;
	float FalloffParam = 0.5f;
};

/** 范围里的一格 / 一个人 / 一座城，带距离 */
struct FSpatialTileHit { int32 Tile = INDEX_NONE; int32 Distance = 0; };
struct FSpatialPersonHit { FPersonHandle Person; int32 Distance = 0; };
struct FSpatialCityHit { FCityHandle City; int32 Distance = 0; };

/** 影响合计的一个来源：在哪一格、有多大 */
struct FSpatialSource { int32 Tile = INDEX_NONE; float Value = 0.0f; };

namespace XWSpatial
{
	XWCORE_API const TArray<FRangeDef>& GetRanges();
	XWCORE_API const FRangeDef* FindRange(FName Id);

	/** 两格之间按某种距离算；走不到 / 不相邻返回 INDEX_NONE。步行距离最多搜 MaxSteps 步 */
	XWCORE_API int32 GetDistance(const FXWWorld& World, int32 From, int32 To, ESpatialDistance Kind, int32 MaxSteps = 32);

	/** 中心 Radius 以内的格（含中心，按距离再按格号排） */
	XWCORE_API void GetTilesWithin(const FXWWorld& World, int32 Center, int32 Radius, ESpatialDistance Kind, TArray<FSpatialTileHit>& Out);
	/** 范围里在地图上的人（怪物也算；Filter 为空 = 都要） */
	XWCORE_API void GetPeopleWithin(const FXWWorld& World, int32 Center, int32 Radius, ESpatialDistance Kind, TArray<FSpatialPersonHit>& Out,
		TFunctionRef<bool(FPersonHandle)> Filter = [](FPersonHandle) { return true; });
	/** 范围里的城（按市中心格算） */
	XWCORE_API void GetCitiesWithin(const FXWWorld& World, int32 Center, int32 Radius, ESpatialDistance Kind, TArray<FSpatialCityHit>& Out,
		TFunctionRef<bool(FCityHandle)> Filter = [](FCityHandle) { return true; });

	/** 按范围目录的 Id 取（读不到 Id 返回 false、Out 为空） */
	XWCORE_API bool GetTilesInRange(const FXWWorld& World, FName RangeId, int32 Center, TArray<FSpatialTileHit>& Out);

	/** 距离 → 权重 */
	XWCORE_API float Falloff(ESpatialFalloff Kind, int32 Distance, int32 Radius, float Param);
	XWCORE_API float Falloff(const FRangeDef& Range, int32 Distance);

	// 保留：周边加成重做（神的专属区域、相邻加成按距离衰减求和）
	/** 影响合计：Σ 来源值 × 衰减（只算范围内的来源；按来源顺序累加，结果与遍历顺序无关） */
	XWCORE_API float SumInfluence(const FXWWorld& World, FName RangeId, int32 Center, const TArray<FSpatialSource>& Sources);

	/**
	 * 格的筛选（借 Unciv 的 tileFilter）：`City` 有城（市中心）· `Capital` 首都的市中心 · `Water` 水 ·
	 * `Terrain.<Id>` · `Feature.<Id>` · `District.<类型 Id>` 有这种区域；格的效果条件「在某物 N 格内」「周围有几格某物」用它
	 */
	XWCORE_API bool MatchesTileFilter(const FXWWorld& World, int32 Tile, const FString& Filter);
	XWCORE_API bool IsKnownTileFilter(const FString& Filter);
}
