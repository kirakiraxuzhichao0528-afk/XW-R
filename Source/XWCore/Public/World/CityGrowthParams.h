// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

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
