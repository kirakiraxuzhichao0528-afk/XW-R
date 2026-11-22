// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/CityTypes.h"
#include "World/CityGrowth.h"
#include "World/YieldTypes.h"

struct FCivilizationProgress;

class FCityRegistry;
class FDistrictRegistry;
class FEntityRegistry;
class FHexGrid;
class FWorldMap;
class FXWWorld;

/**
 * 一座城产出的一个来源（C3 第 13 步城市面板：产出格悬停、来源块一行一个；`XWCityYields::Explain` 给）。
 * Kind：Tiles 耕地与市中心（Count = 有人耕的格）· Center 城心金币 · Building 一栋楼（楼表的加成 + 在岗的人，Count = 在岗几人）·
 * Specialist 每个在岗的人另加的 · TileBonus 有人耕的格另从加成拿的 · 其余加成按来源种类（Policy、Wonder、Disaster……，Id 是来源）·
 * Other 百分比类加成合起来的那一截 · GoldScale 金币折算 · Morale 民心那一档 · Resist 抵抗。乘数类记的是它让总数变了多少（正负）
 */
struct FCityYieldSource
{
	FName Kind;
	FName Id;
	FString Name;
	int32 Count = 0;
	FYields Values;
};

/**
 * ============================================================================
 * 城市产出的结算
 * ============================================================================
 *
 * 城市总产出 = 城市中心 + 各市民工作的地块。
 *
 * 【为什么城市中心永远算进来，且不占市民】
 *   沿用文明6：城市中心自带产出，不需要人去工作。
 *   否则人口 1 的城会因为唯一的市民必须站在中心而产出为零。
 *
 * 【一个市民只能工作一格】
 *   由 FCity::WorkAssignments 保证（TMap 天然去重）。
 *   两个市民不能工作同一格由自动分配保证。
 * ============================================================================
 */
namespace XWCityYields
{
	/**
	 * 一座城这一回合的总产出。
	 *
	 * @param GrowthParams 只用其中的城市中心保底产出。
	 *        保底值放在增长参数里，是因为它本质上是**养活人口的下限**，
	 *        而不是地块内容 —— FYieldTable 只描述"这块地长什么样"。
	 */
	XWCORE_API FYields ComputeCityYields(FCityHandle City,
		const FCityRegistry& Cities, const FWorldMap& Map, const FYieldTable& Table,
		const FCityGrowthParams& GrowthParams,
		const FCivilizationProgress* Viewer = nullptr);

	/** 让市民闲置 */
	XWCORE_API void UnassignCitizen(FCityHandle City, FPersonHandle Citizen,
		FCityRegistry& Cities);

	/**
	 * 自动分配所有闲置市民。
	 *
	 * ⚠️⚠️ **两段式：先吃饱，再谈别的。**
	 *
	 *   食物**不是一种可以和生产力换算的产出**，它是生存必需。
	 *   用加权求和给地块打分，会得到这样的结果：
	 *
	 *       1食物2生产力 → 1×2.0 + 2×1.5 = 5.0   ← 被选中
	 *       2食物0生产力 → 2×2.0 + 0     = 4.0
	 *
	 *   于是全城的人都去挖矿，城市静静地饿死。实测就是这样：
	 *   产出 5 食物、消耗 6 食物，净 −1，永远长不了人口。
	 *
	 *   所以：**净食物为负时只看食物**，转正之后才按综合评分挑。
	 *
	 * ⚠️ **必须廉价** —— AI 每回合会为每座城调用它，所以是贪心，不做全局最优。
	 *
	 * @param GrowthParams 提供温饱线所需的每人食耗与城市中心保底食物。
	 *        ⚠️ 这里算出的温饱线必须与 ComputeCityYields 用同一套参数，
	 *           否则会出现"分配时以为吃得饱、结算时却是负的"这种错位。
	 */
	XWCORE_API void AutoAssignCitizens(FCityHandle City,
		FCityRegistry& Cities, const FEntityRegistry& Entities,
		const FWorldMap& Map, const FHexGrid& Grid,
		const FCityFoundingParams& FoundingParams, const FYieldTable& Table,
		const FCityGrowthParams& GrowthParams,
		FDistrictRegistry* Districts = nullptr,   // 给了就跳过在楼里工作的人、收回他们手上的地，并把楼的空工作位和地一起挑（2.0 落地 B5：派工一个入口）
		const TSet<FPersonHandle>* Away = nullptr,   // 在办「占人手」差事（历练）的人：不耕地（2026-10-26 用户定：人不能分身）
		const TSet<int32>* HomeWorkable = nullptr);   // 本来不能耕、对这位神的人放开的格（哈斯塔的山，`HomeBuildSites.csv` 的 Workable；2.0 落地 B5 接 B2-14）

	/**
	 * 这座城的市民能不能被指定去耕这一格（玩家介入 E-7e，指令「耕这一格」）：与自动分配同一套条件——
	 * 在工作范围里、本城领土、不是市中心、地形能耕、不是构筑神迹格 / 区域格 / 在建占着的格。@return 不能的原因；空 = 能
	 */
	XWCORE_API FString CheckWorkTile(FCityHandle City, int32 Tile, const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
		const FCityFoundingParams& FoundingParams, const FDistrictRegistry& Districts, const TSet<int32>* HomeWorkable = nullptr);

	/** 这一格能不能被市民工作（山脉与水域不能） */
	XWCORE_API bool IsTileWorkable(const FTile& Tile, bool bCityWorksWater = false);

	/** 一座城这一回合的产出按来源拆开（只读；与 `XWCityYields::ComputeCityYields` 同一套次序，合计等于它；C3 第 13 步） */
	XWCORE_API void Explain(const FXWWorld& World, FCityHandle City, TArray<FCityYieldSource>& Out);   // bCityWorksWater：城里有带 WaterWork 标签的楼（船坞，3d-6）

	/** 某文明这一回合的总产出（各城累加） */
	XWCORE_API FYields ComputeCivilizationYields(const FXWWorld& World, FCivilizationHandle Civ);

	/** 某座城这一回合的产出 */
	XWCORE_API FYields ComputeCityYields(const FXWWorld& World, FCityHandle City);

	/**
	 * 当场重新派工（在建占格，2026-10-07 用户定甲）：收回耕着区域格、在建占着的格的人，再给闲着的人派工。
	 * 排区域、排构筑神迹成功后调，让那一格的产出从排的那一刻就停（不等回合结算）
	 */
	XWCORE_API void ReassignCitizensNow(FXWWorld& World, FCityHandle City);
}
