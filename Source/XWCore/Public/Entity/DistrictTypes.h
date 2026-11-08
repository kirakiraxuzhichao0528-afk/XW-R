// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/TileTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 楼格（2.0 落地 B5，2026-11-08）
 * ============================================================================
 *
 * 一格一栋楼：一条功能线（祭祀、学问、军营……）在一座城里只占一格，原地升级
 * （先祖石碑 → 祈祷殿 → 大圣堂）。原来的「区域」（一格一种区域、上面摞几栋楼、
 * 区域里的专家）整个换成这个。
 *
 * ⚠️ 类型名沿用 `FDistrict` / `FDistrictRegistry` / `FDistrictHandle`：
 *    59 个源文件读它，改名没有玩法上的意义；这里的 District 就是「楼格」。
 *
 * 首都的城心记一格「王座」（Palace，线 Throne），不算格数；分城的城心不记。
 * 楼的线、级、效果、工作位都在楼表 `Buildings.csv`（`XWBuilding`）。
 * ============================================================================
 */

/** 一格楼 */
struct FDistrict
{
	/** 在哪一格 */
	int32 TileIndex = INDEX_NONE;

	/** 属于哪座城 */
	FCityHandle City;

	/** 现在这一级是哪一栋（楼表 Id）；线和级从楼表查 */
	FName Building;

	/** 在这栋楼里工作的人（人数上限读楼表 `WorkerSlots`） */
	TArray<FPersonHandle> Workers;

	/** 这格到没到这一栋：同一条线、级不低于它（升级以后「有祈祷殿」照样为真） */
	XWCORE_API bool HasBuilding(FName Id) const;

	/** 这格是哪条线（楼表里没有这栋时为空） */
	XWCORE_API FName GetLine() const;

	/** 这格是第几级（楼表里没有这栋时为 0） */
	XWCORE_API int32 GetLevel() const;

	friend FArchive& operator<<(FArchive& Ar, FDistrict& District)
	{
		Ar << District.TileIndex;
		Ar << District.City;
		Ar << District.Building;
		Ar << District.Workers;
		return Ar;
	}
};


/** 楼格与地块经营的规则参数 */
struct FDistrictParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 District 段，这里只有字段与说明

	/** 楼必须在城市的这个环数之内。与 WorkRadius 一致 */
	int32 MaxDistanceFromCenter;

	/** 生产队列修复一块已破坏的改良要多少生产力（ER-6-11d d4-c2，用户定一律 20，占位） */
	float ImprovementRepairCost;

	/** 派人修改良开工时付的金币，按改良的档（第一版落地 L2a-5b：40 / 60 / 90，占位） */
	float ImprovementGoldTier1;
	float ImprovementGoldTier2;
	float ImprovementGoldTier3;

	/** 地块经营的期限 = 差事种类的默认回合 × 这个数 */
	int32 TileWorkDeadlineFactor;

	/** 买东西的价 = 剩余生产力 × 这个数（金币） */
	float PurchaseGoldPerProduction;

	/** 每座城城心的基础金币（原区域表 CityCenter 一行；B5 区域表删了搬到这里） */
	float CityCenterGold;

	/** 位置条件 `WithinFeature:<地貌>` 的半径（火山瞭望塔要在火山几格内） */
	int32 WithinFeatureRadius;
};


/** 为什么建不了这栋楼 —— UI 要能告诉玩家具体原因 */
enum class EDistrictPlacementResult : uint8
{
	Ok = 0,
	InvalidCity,
	InvalidTile,
	TooFarFromCenter,
	NotOwnedByCity,
	/** 这一格已经有别的楼 */
	TileAlreadyHasDistrict,
	/** 这座城已经有这条线（升级要在原来那格） */
	CityAlreadyHasThisDistrict,
	TileIsCityCenter,
	TerrainNotAllowed,
	/** 城里人数不够这一级（`MinPop`） */
	PopulationTooLow,
	/** 这一格是构筑神迹 */
	TileHasWonder,
	/** 楼表里没有这一栋 */
	UnknownBuilding,
	/** 新建只能建第一级；升级只能升到这条线的下一级 */
	WrongLevel,
	/** 位置条件不合（`Placement`：挨水、火山几格内……） */
	BadPlacement,
	/** 只能建在首都 */
	CapitalOnly,
	/** 只能建在封地主城 */
	FiefSeatOnly,

	Num
};

XWCORE_API const TCHAR* GetPlacementResultName(EDistrictPlacementResult Result);
