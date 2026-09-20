// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"
#include "World/TileTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 资源的定义
 * ============================================================================
 *
 * 三类的**功能角色**沿用文明6，语义按世界观替换（设计文档 L0-4）：
 *
 *   奖励 Bonus      纯产出
 *   安抚物 Luxury   压制疯狂 —— 垄断某种安抚物 = 卡住别国的疯狂上限 = 介入杠杆
 *   神性载体材料    铸造非凡单位装备、举行高阶献祭。用**存量积累制**
 *
 * ⚠️ 神性资源不设第四类，归入奖励类，但**可由神明播撒而动态生成或增量**。
 *
 * 【当前状态】具体资源内容尚未设计。本文件提供的是**投放框架**，
 *             `XWPlaceholderResources` 里那份表是**占位用的**，只为验证算法，
 *             不是设计内容。
 * ============================================================================
 */

enum class EResourceClass : uint8
{
	Bonus = 0,        // 奖励：纯产出
	Luxury,           // 安抚物：压制疯狂
	Strategic,        // 神性载体材料：装备与高阶献祭

	Num
};

/**
 * 一种资源的投放规则。
 *
 * 空的允许列表 = 不限制该维度。
 */
struct FResourceDefinition
{
	FName Name;

	/** 中文名 —— 面板与日志用 */
	FString DisplayName;

	EResourceClass Class = EResourceClass::Bonus;

	/**
	 * ⭐ 这块地因为有这种资源而**多出**的产出。
	 *
	 * ⚠️ 奖励与战略两类是**文明6 的真数据**。
	 * ⚠️ 安抚物那一类**恒为空** —— 它产出的是"走过去能采到一件实物"，
	 *    不是地块产出。
	 */
	FYields Yields;

	/**
	 * ⭐ 战略资源每回合往文明存量里加多少（L0-4 定的存量积累制）。
	 * ⚠️ 非战略资源恒为 0。
	 */
	float StockpilePerTurn = 0.0f;

	/**
	 * ⭐⭐ 只对安抚物采集点有意义：这里掷出高品级的**倍率**。
	 *
	 * 1.0 = 基准。⭐ 越危险、越偏远的点位给得越高 ——
	 * 这就是"挖宝"成立的地方：跑三十格去山里那块静默矿，
	 * 图的就是它掷传说的概率是家门口那块灰盐的好几倍。
	 *
	 * ⚠️ 它乘的是**普通以上**各档的权重，不动普通档 ——
	 *    所以富矿不是"必出好货"，只是"好货的概率高得多"。
	 */
	float AppeasementRarityBoost = 1.0f;

	/** 允许出现的基础地形。空 = 不限 */
	TArray<ETerrainType> AllowedTerrains;

	/** 允许出现的地貌。空 = 不限 */
	TArray<EFeatureType> AllowedFeatures;

	/** 允许出现的起伏。空 = 不限 */
	TArray<EElevationType> AllowedElevations;

	/** 同类资源之间的相对权重 */
	float Weight = 1.0f;

	bool Matches(ETerrainType Terrain, EFeatureType Feature, EElevationType Elevation) const
	{
		if (AllowedTerrains.Num() > 0 && !AllowedTerrains.Contains(Terrain))
		{
			return false;
		}
		if (AllowedFeatures.Num() > 0 && !AllowedFeatures.Contains(Feature))
		{
			return false;
		}
		if (AllowedElevations.Num() > 0 && !AllowedElevations.Contains(Elevation))
		{
			return false;
		}
		return true;
	}
};

/**
 * ⚠️⚠️ 占位资源表 ⚠️⚠️
 *
 * 这不是设计内容，只是为了验证投放算法能跑通而造的最小集合。
 * 真实的资源内容（名字、效果、稀有度）待设计，届时这份表会被
 * 数据驱动的资源表取代。
 *
 * 保留它的意义：随时能跑通整条管线，不会因为"内容还没设计"而卡住技术验证。
 */
namespace XWResources
{
	/** ⭐ 资源内容表。奖励与战略两类是文明6 真数据，安抚物那一类是本作的采集点 */
	XWCORE_API const TArray<FResourceDefinition>& GetAll();

	XWCORE_API const FResourceDefinition* Find(FResourceId Id);
	XWCORE_API const FResourceDefinition* Find(FName Name);
	XWCORE_API FResourceId FindId(FName Name);
}

/** ⚠️ 旧名。投放算法还在用，逐步换掉 */
namespace XWPlaceholderResources
{
	inline const TArray<FResourceDefinition>& Get() { return XWResources::GetAll(); }
}
