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

	/** 自动派人种地时先留够的余粮：净食物不到这么多只看食物，够了才按综合评分（含方针的倾向）挑（第一版落地 L8c4，用户定：先保证不缺粮） */
	float AssignFoodSurplus = 2.0f;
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
	 * 一座城这一回合（一年）的增长结算。
	 *
	 * 会一并处理：食物收支、食物累积、人口增长（诞生新的人）、
	 * 新人的理性天赋与从全局池取理性。
	 *
	 * 2.0 落地 B5-8 一年多生：存粮够几个、有几位能生的母亲就生几个（每位母亲一年最多一个，由 BearChild 那头记）；
	 * 每生一个照长人用粮扣一次，下一个按长了以后的人口重算要多少粮。每生一个调一次 OnBorn。
	 * @return 生了几个
	 */
	/**
	 * 生孩子（重做落地第 2 步 2c，取代原来的「从出生池取」）：城里有能生的夫妻就照父母生成一个孩子（还没进世界）。
	 * 回调由调用方给（要读关系网络）；本函数照旧负责进世界、编进城、从理性池划容量。
	 * @return 生了没有；false 时先看排队的信徒，再随机生成一个成年外来者（用户定乙）
	 */
	using FBearChild = TFunctionRef<bool(FPerson&)>;

	/** 亚当生一个人给这座城（2.0 落地 B1-12：没有能生的夫妻时；亚当停了返回 false）。填好要加的人 */
	using FAdamBear = TFunctionRef<bool(FPerson& Out)>;

	/** 生下一个、已进世界编进城以后（B5-8）：bAdam = 亚当生的；调用方在这里记父母、出生的城等，下一个再挑父母 */
	using FOnBorn = TFunctionRef<void(FPersonHandle Newborn, bool bAdam)>;

	XWCORE_API int32 TickCityGrowth(FCityHandle City, const FYields& CityYields,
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
		float GrowthFoodKeepPercent,   // 长一口人后存粮留下所需食物的百分之几（效果 GrowthFoodKeepPct：蛇巢粮仓，3d-7；0 = 清掉）
		FBearChild BearChild, FAdamBear AdamBear, FOnBorn OnBorn);

	/** 这个人能不能饿死：是这座城的市民、不是王（玩家介入 B-d） */
	XWCORE_API bool CanStarve(const FXWWorld& World, FCityHandle City, FPersonHandle Person);

	/**
	 * AI 的城饿肚子时挑谁死（N7，重做落地 2e）：挑人的是城主，没有城主是王。
	 * 他最不在乎的先（`XWBonds::GetCare`）；一样就他更恨的先（`GetGrudge`）；再一样序列低的先，最后按市民数组序。
	 * 城主自己排在最后；都没有挑人的就只按序列。孩子不特殊对待。没人可挑返回空
	 */
	XWCORE_API FPersonHandle PickStarveVictim(const FXWWorld& World, FCityHandle City);
}
