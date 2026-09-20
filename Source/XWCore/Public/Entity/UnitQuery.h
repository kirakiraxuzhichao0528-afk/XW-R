// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/PersonTypes.h"

class FEntityRegistry;

/**
 * ============================================================================
 * 单位查询层
 * ============================================================================
 *
 * 【为什么要这一层】
 *   「人」是统一实体，⭐ 而**有些人是神格的**（`Rank == God`）。
 *   于是几乎每个想遍历「普通单位」的地方都要自己记得排除它们。
 *
 *   ⭐⭐ 神格的人只有一种：「拦截」时造的**临时场外替身**（Phantom）——
 *      ⚠️ 它只活一场抽象战，但那一瞬间它确实在注册表里，所以过滤器要留着。
 *
 *   ⚠️ 2026-09-10 梳理时数出**散落的「排除神」判断 7 处**，
 *      而遍历人的写法在非测试代码里出现了 40 多次。
 *      漏一处不会报错，只会表现为「神跑去建城」「神被算进人口」
 *      这类看起来很怪但查不出来的事。
 *
 *   ⭐ 所以把筛选条件收敛成一个结构体，遍历只留一个入口。
 *
 * 【为什么依赖 FEntityRegistry 而不是 FXWWorld】
 *   ⚠️ `XWWorld.h` 反过来包含了整个 Entity 层，依赖它会成环。
 *   ⭐ 而这一层要的东西注册表全都有 —— 顺带还能被测试单独构造使用。
 *
 * 【遍历顺序】
 *   一律走 `FEntityRegistry::ForEachPerson`，即**注册表槽位顺序**，
 *   与创建销毁历史无关。⭐ 这是模拟可复现的前提，不要换成哈希序。
 * ============================================================================
 */
namespace XWUnits
{
	/**
	 * 单位筛选条件。
	 *
	 * ⚠️ 默认值是「全都要」—— 包括神的化身。
	 *    需要排除什么就显式打开对应开关，⭐ 这样漏掉的是「多算了」而不是「少算了」，
	 *    前者看得见，后者不报错。
	 */
	struct FUnitFilter
	{
		/** 只要这个文明的。未设置（`IsSet() == false`）表示所有文明 */
		FCivilizationHandle Civilization;

		/** 只要在地图上的（排除在城里工作的市民） */
		bool bOnMapOnly = false;

		/**
		 * ⭐ 排除神格的人（`Rank == God`）。
		 *
		 * ⚠️ 这是最常要的一条：建城、聚人、登临评估、神性分摊、人口统计
		 *    都不该把神算进去。原先这 7 处各写各的 `Rank == God`。
		 */
		bool bExcludeAvatars = false;

		/** 只要神格的人（与 bExcludeAvatars 互斥，同时设置时返回空） */
		bool bAvatarsOnly = false;

		/** 排除重伤倒地的（M7.3：还在格子上、还能被处决，但走不动） */
		bool bExcludeIncapacitated = false;

		/** 只要失控中的 */
		bool bRogueOnly = false;
	};

	/** 这个人是否满足筛选条件 */
	XWCORE_API bool Matches(const FPerson& Person, const FUnitFilter& Filter);

	/**
	 * 按筛选条件遍历。⭐ 顺序确定。
	 *
	 * @param Fn 回调 (句柄, 人)。⚠️ 遍历中不要增删实体
	 */
	XWCORE_API void ForEach(const FEntityRegistry& Entities, const FUnitFilter& Filter,
		TFunctionRef<void(FPersonHandle, const FPerson&)> Fn);

	/** 按筛选条件收集句柄。⭐ 顺序确定 */
	XWCORE_API void Collect(const FEntityRegistry& Entities, const FUnitFilter& Filter,
		TArray<FPersonHandle>& OutHandles);

	/** 按筛选条件计数 */
	XWCORE_API int32 Count(const FEntityRegistry& Entities, const FUnitFilter& Filter);

	// --- 几个高频组合，省得每处自己拼 ---------------------------------

	/** 某文明**排除神**的全部人。建城、聚人、人口统计用这个 */
	XWCORE_API void CollectMortals(const FEntityRegistry& Entities,
		FCivilizationHandle Civilization, TArray<FPersonHandle>& OutHandles);

	/** 某文明**排除神**、且**在地图上**的人。派人出去干活用这个 */
	XWCORE_API void CollectMortalsOnMap(const FEntityRegistry& Entities,
		FCivilizationHandle Civilization, TArray<FPersonHandle>& OutHandles);
}
