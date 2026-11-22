// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/CityTypes.h"
#include "World/ReasonPool.h"
#include "World/YieldTypes.h"
#include "World/CityGrowthParams.h"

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

	/** 城的总住房：基础 + 建筑 + 区域 + 改良 + 构筑神迹 + 信条（近水而居 / 门扉，ER-6-11f b2）。每回合重算时用它 */
	XWCORE_API float ComputeCityHousing(const FXWWorld& World, FCityHandle City);
}
