// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/CityTypes.h"
#include "World/ReasonPool.h"
#include "World/YieldTypes.h"

class FCityRegistry;
class FEntityRegistry;

/**
 * ============================================================================
 * 城市增长
 * ============================================================================
 *
 * 【人口增长会真的诞生一个「人」】
 *   不是把某个数字加一。新市民有姓名、出身、人格、以及**理性天赋** ——
 *   他从此刻起就是一个可以被派出去、被培养、被献祭的具体的人。
 *
 * 【住房是硬上限】
 *   人口接近上限时增长骤降，超过则停滞。沿用文明6。
 *   「临淡水才好长」这条规则在 M2.1 建城时就已经用上了 M0 的河流数据。
 * ============================================================================
 */

struct FCityGrowthParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 CityGrowth 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * 长到下一个人口所需的食物：`Base + PerPop × (人口−1)^指数`
	 *
	 * ⚠️ 早先写成 `Base × 人口^指数`，在人口 3 时就要 78 食物 ——
	 *    而三人城的早期净食物只有 +1，等于 78 回合才长一个人，实测直接卡死。
	 *    改成文明6 式的"基础 + 增量"，人口 3 时约 38 食物。
	 */
	float BaseFoodToGrow;
	float FoodPerPopStep;
	float FoodGrowthExponent;

	/**
	 * ⭐ 城市中心的保底食物。
	 *
	 * 城市中心代表**聚居地本身**，不需要人去工作。
	 *
	 * ⚠️ 三人建城起步就要喂 3 个人（6 食物），而全平原地区每块地只产 1 食物 ——
	 *    实测：产出 5、消耗 6，新城开局就饿死，永远长不了人口。
	 *
	 *    文明6 的城市中心只给 2 食物，但那里新城是 1 人口。
	 *    **建城人口改了，这个数就必须跟着改**，否则症状只是"人口不涨"，
	 *    很难看出是起步产出撑不住。
	 *
	 *    地块食物已在 FYieldTable 里整体加过一档，所以这里只需兜底
	 *    沙漠/雪原这种真正的绝地，不必再替宜居地形补差价。
	 */
	float CityCenterFoodFloor;

	/** 城市中心的保底生产力 —— 建在雪原上的城也不该什么都造不了 */
	float CityCenterProductionFloor;

	/**
	 * ⭐⭐ 首都的**宫殿**产出（照文明6）。
	 *
	 * ⚠️ 这不是可选的调味料 —— 它是文明6 里金币的主要来源。
	 *    300 回合长跑实测：没有它，第 75 回合国库就归零，
	 *    所有带维护费的建筑被逐个强制拆光，建筑系统等于关闭。
	 */
	// ⚠️ 宫殿的具体产出**在建筑表里**（XWBuilding 的 "Palace"），不在这里。
	//    它是一栋真实的建筑，挂在首都的城市中心区域上，还带安抚物格子。

	/**
	 * ⭐ 文明6 的住房阶梯（真实数值）：
	 *
	 *     住房 − 人口 >= 2   →  100%
	 *     住房 − 人口 == 1   →   50%
	 *     住房 − 人口 == 0   →   25%
	 *     住房 <  人口       →    0%
	 */
	float GrowthAtOneHeadroom;
	float GrowthAtHousingCap;

	/**
	 * 到达住房上限时是否仍以 GrowthAtHousingCap 的速度爬。
	 * ⚠️ true = 文明6 的行为（还能爬）；false = 完全停滞。
	 */
	bool bHardStopAtHousing;

	/** 每个市民每回合消耗多少食物 */
	float FoodPerCitizen;
};


class FXWWorld;

namespace XWCityGrowth
{
	/** 长到下一个人口需要多少食物 */
	/** FoodPercent：增减百分数（信条 · 新生 −10，ER-6-11f b1） */
	XWCORE_API float GetFoodRequiredForNextPop(int32 CurrentPopulation,
		const FCityGrowthParams& Params, float FoodPercent = 0.0f);

	/**
	 * 住房造成的增长倍率 [0,1]。
	 * 接近上限时减速，超过则为 0。
	 */
	XWCORE_API float GetHousingGrowthMultiplier(int32 Population, float Housing,
		const FCityGrowthParams& Params);

	/**
	 * 一座城这一回合的增长结算。
	 *
	 * 会一并处理：食物收支、食物累积、人口增长（诞生新的人）、
	 * 新人的理性天赋与从全局池取理性。
	 *
	 * @param OutNewborn 若诞生了新人口，写回它的句柄
	 * @return 是否诞生了新人口
	 */
	/**
	 * ⭐⭐ 从**出生池**取一个人（S5 / 2026-09-20）。
	 *
	 * ⭐ 用户定：「剩下所有的角色都是通过**城市的人口增长**投放的」——
	 *    所以工坊里做好的那批人，是在这里进世界的。
	 *
	 * ⚠️⚠️ 为什么是**回调**而不是直接传一个人进来：
	 *   ⭐ `TickCityGrowth` 要先查粮食，**可能这回合根本不长人**。
	 *      调用前就从池子里取的话，⭐⭐ **没长出人的回合也会白白消耗一个名额**。
	 *   ⚠️ 而"事后覆盖"更糟：池子已经按随机那个人的容量付过钱了，
	 *      ⭐⭐ 覆盖会让**理性守恒当场破**。
	 *
	 * @return 取到了没有；⚠️ 返回 false 时调用方会退回 `RollDefault`
	 */
	using FTakeAuthoredPerson = TFunctionRef<bool(FPerson&, FAppearance&)>;

	/**
	 * ⭐⭐ 从这座城的**排队名单**里取一个已经存在的人（XY-9）。
	 *
	 * ⭐ 用户定：排队的信徒**优先于**亚当的出生池。
	 * ⚠️ 返回 true 时 `Out` 是一个**已经存在**的人 —— 入城是转移，不是出生。
	 */
	using FTakeImmigrant = TFunctionRef<bool(FPersonHandle& Out)>;

	XWCORE_API bool TickCityGrowth(FCityHandle City, const FYields& CityYields,
		FCityRegistry& Cities, FEntityRegistry& Entities, FReasonPool& ReasonPool,
		FRandomStream& Stream, const FCityGrowthParams& GrowthParams,
		const FReasonTraitParams& ReasonParams,
		/**
		 * ⭐⭐ **外部**给的增长倍率 —— ⚠️ 现在是**安宁度 × 忠诚度**两者之积。
		 *
		 * ⚠️ 由调用方算好传进来 —— ⭐ 与 `CityYields` 同一个模式：
		 *    本函数拿不到 `World`，而那两样都要扫别处才算得出来。
		 * ⚠️⚠️ 都不生效时**必须传 1.0**。
		 */
		float ExternalGrowthMultiplier,
		float GrowthFoodPercent,   // 人口增长所需食物 ±%（信条 · 新生，ER-6-11f b1）
		FTakeAuthoredPerson TakeAuthored, FTakeImmigrant TakeImmigrant,
		FPersonHandle& OutNewborn, FAppearance& OutAppearance, bool& bOutFromPool,
		bool& bOutImmigrant);

	/** 这个人能不能饿死：是这座城的市民、不是王（玩家介入 B-d） */
	XWCORE_API bool CanStarve(const FXWWorld& World, FCityHandle City, FPersonHandle Person);

	/** AI 的城饿肚子时挑谁死：序列最低的先，同序列按市民数组序；没人可挑返回空 */
	XWCORE_API FPersonHandle PickStarveVictim(const FXWWorld& World, FCityHandle City);
}
