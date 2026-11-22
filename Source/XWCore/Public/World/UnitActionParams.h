// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 单位动作的可调参数。⏳ 数值是占位的，形状照文明6 */
struct FUnitActionParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 UnitAction 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * ⭐⭐ 一次性产出的**基数**与**每个时代的增量**。
	 *
	 * ⚠️⚠️ 文明6 里砍伐的收益**随进度递增**，这一条必须有 ——
	 *    ⭐ 没有它的话「留着以后再砍」永远是亏的，
	 *       而"什么时候砍"本来是这套动作里唯一的决策。
	 *
	 * ⏳ 具体数值是占位的：文明6 标准速度下雨林基数 50，
	 *    ⚠️ 但那是它自己的生产力量级，直接搬过来不对，等平衡时再校。
	 */
	float ClearBaseYield;

	/**
	 * ⭐ 雨林同时给食物与生产力（文明6 真行为），森林只给生产力。
	 * ⚠️ 这里是雨林那份**食物**占基数的比例。
	 */
	float RainforestFoodShare;

	/** ⭐ 排干沼泽只给食物 */
	float MarshFoodScale;
};
