// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 楼一格一栋：建、升级要看世界的那些条件（2.0 落地 B5，世界构造第九节第 9 问；系统卡 LAND.Districts）。
 *
 * | 条件 | 说明 |
 * | --- | --- |
 * | 新建 | 只能建第一级；本城领土、离城心 `District.MaxDistanceFromCenter` 格内、不是城心、空格、不是构筑神迹、这座城还没有这条线（`FDistrictRegistry::CanPlaceDistrict`） |
 * | 升级 | 原地：这一格是本城这条线，正好低一级 |
 * | 地形 | 陆地，不是山、不是神迹；各神的人另能建的地形看 `HomeBuildSites.csv`（B2-14 的数据，规则在这里） |
 * | 位置条件 | 楼表 `Placement`（船坞挨水、火山瞭望塔火山几格内） |
 * | 只在某城 | 楼表 `Only`：首都、封地主城（`XWOffices::IsFiefSeat`） |
 * | 人数 | 城里人数 ≥ 楼表 `MinPop`（现算） |
 *
 * 王座（Palace）不占格：首都就有，`CityHasBuilding` 认它。解锁、排产、买在生产（`XWProduction`）。
 */

/** `HomeBuildSites.csv` 的一行：某位神的人能在别人建不了的地形上建楼、修改良（B2-14 数据，B5 接规则） */
struct FHomeBuildSite
{
	/** 途径 Id（Path.Deep 等） */
	FName Path;
	/** Terrain / Feature / Elevation */
	FName Kind;
	/** 那一种的英文 Id */
	FName Site;
	/** 一格一栋的楼都能建 */
	bool bAllBuildings = false;
	/** 只许这几条楼线（`bAllBuildings` 为假时） */
	TArray<FName> Lines;
	/** 能修哪些改良 */
	TArray<FName> Improvements;
	/** 建楼、修改良不砍掉地貌（伊格不砍树） */
	bool bKeepFeature = false;
	/** 这一格本来不可工作，对这位神的人放开（只限本国领土） */
	bool bWorkable = false;
	/** 画面用哪一套模型（美术需求） */
	FName Look;
};

namespace XWBuildingTiles
{
	/** 王座的楼表 Id */
	XWCORE_API FName GetPalaceId();

	/** 这座城有没有到这一栋：王座 = 是首都；别的 = 这条线到了这一级或更高 */
	XWCORE_API bool CityHasBuilding(const FXWWorld& World, FCityHandle City, FName BuildingId);

	/** 这座城这条线那一格（没有返回空句柄） */
	XWCORE_API FDistrictHandle FindLine(const FXWWorld& World, FCityHandle City, FName Line);

	/** 这一格对这个文明（按主信的神）有没有 `HomeBuildSites.csv` 的一行；没有返回 nullptr */
	XWCORE_API const FHomeBuildSite* FindHomeSite(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile);

	/** 这座城领土里对这位神的人放开耕作的格（`HomeBuildSites.csv` 的 Workable：哈斯塔的山；B2-14 数据，2.0 落地 B5 接规则）。派工时和本来能耕的格合起来 */
	XWCORE_API void GetHomeWorkable(const FXWWorld& World, FCityHandle City, TSet<int32>& Out);

	/** 这一格是这座城的、对这位神的人放开耕作（Workable）；能不能耕还要和 `XWCityYields::IsTileWorkable` 合起来看 */
	XWCORE_API bool IsHomeWorkable(const FXWWorld& World, FCityHandle City, int32 Tile);

	/** 这一栋能不能建在这一格（新建）或升到这一级（升级）；Ok 以外是原因。不查解锁和国库（生产查） */
	XWCORE_API EDistrictPlacementResult CanBuild(const FXWWorld& World, FCityHandle City, int32 Tile, FName BuildingId);

	/** 建成：新建（清掉这格的改良，地貌照 `KeepFeature`）或原地升级。不再查条件；返回那一格 */
	XWCORE_API FDistrictHandle Build(FXWWorld& World, FCityHandle City, int32 Tile, FName BuildingId);

	/** 这座城现在能建的：每条线下一步（还没有的线列出能放的格，有了的列出升级那一格）。不查解锁 */
	XWCORE_API void GetOptions(const FXWWorld& World, FCityHandle City, TArray<TPair<FName, int32>>& Out);
}
