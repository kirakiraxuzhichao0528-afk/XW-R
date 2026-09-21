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
 *   安抚物 Appeasement  压制疯狂 —— 垄断某种安抚物 = 卡住别国的疯狂上限 = 介入杠杆
 *   ⭐ 奢侈品 Luxury     安宁度的来源（2026-09-21 新增）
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
	/**
	 * ⭐ 安抚物：压制疯狂、提供理性容量。
	 *
	 * ⚠️⚠️ 2026-09-21 **改名**：它原先就叫 `Luxury` —— ⭐ 那是照文明6 的英文名，
	 *    ⚠️ 而本作的语义**从一开始就不是奢侈品**。⭐⭐ 现在真正的奢侈品加回来了
	 *    （安宁度的来源），这个名字必须让出去，否则两者会混。
	 * ⭐ 枚举值不变（仍是 1），存档不受影响。
	 */
	Appeasement,
	Strategic,        // 神性载体材料：装备与高阶献祭

	/**
	 * ⭐⭐ 奢侈品 —— **安宁度的来源**（2026-09-21 用户定：「把奢侈品加回来」）。
	 *
	 * ⚠️⚠️ 别和上面的**安抚物**混：⭐ 安抚物压制疯狂、提供理性容量，
	 *    ⭐⭐ 奢侈品让城里的人**过得下去**。两者在文明6 里是同一样东西，
	 *    ⚠️ 在本作是**两条独立的线**。
	 *
	 * ⭐ 覆盖规则与文明6 也不同：用户定**一种奢侈品直接覆盖全文明所有城**
	 *    （⚠️ 文明6 是只覆盖 4 座城，那是为了鼓励资源交易）。
	 *
	 * ⏳ 它提供多少安宁度，等安宁度字段落地后填（🔗 H-98）。
	 * ⚠️ 加在**末尾** —— 前面三项的枚举值因此没变，存档不受影响。
	 */
	Luxury,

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
	 * ⭐⭐ 这种资源给**全文明**提供多少**安宁度**（2026-09-21）。
	 *
	 * ⚠️ 只有奢侈品非零。⭐ 文明6 原值：每种独特奢侈资源 **+1**。
	 *
	 * ⚠️⚠️ **覆盖规则与文明6 不同**：文明6 是「一种资源只覆盖 4 座城」
	 *    （⭐ 那是为了鼓励资源交易），⭐⭐ 而用户 2026-09-21 定
	 *    **直接覆盖全文明所有城**。
	 *
	 * ⚠️ 同一种资源**有多份也只算一次** —— ⭐ 这一条与文明6 相同。
	 * ⏳ 消费它的是安宁度结算（🔗 H-98 步骤 2），本步骤只把数填上。
	 */
	float Serenity = 0.0f;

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
