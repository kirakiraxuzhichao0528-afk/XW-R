// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"
#include "World/TileTypes.h"
#include "World/YieldTypes.h"

struct FCivilizationProgress;

/**
 * ============================================================================
 * 资源的定义
 * ============================================================================
 *
 * 三类的**功能角色**沿用文明6，语义按世界观替换（设计文档 L0-4）：
 *
 *   奖励 Bonus      纯产出
 *   安抚物 Appeasement  压制疯狂 —— 垄断某种安抚物 = 卡住别国的疯狂上限 = 介入杠杆
 *   ⭐ 奇珍 Luxury     安宁度的来源（2026-09-21 新增）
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
	 *    ⚠️ 而本作的语义**从一开始就不是奇珍**。⭐⭐ 现在真正的奇珍加回来了
	 *    （安宁度的来源），这个名字必须让出去，否则两者会混。
	 * ⭐ 枚举值不变（仍是 1），存档不受影响。
	 */
	Appeasement,
	Strategic,        // 神性载体材料：装备与高阶献祭

	/**
	 * ⭐⭐ 奇珍 —— **安宁度的来源**（2026-09-21 用户定：「把奇珍加回来」）。
	 *
	 * ⚠️⚠️ 别和上面的**安抚物**混：⭐ 安抚物压制疯狂、提供理性容量，
	 *    ⭐⭐ 奇珍让城里的人**过得下去**。两者在文明6 里是同一样东西，
	 *    ⚠️ 在本作是**两条独立的线**。
	 *
	 * ⭐ 覆盖规则与文明6 也不同：用户定**一种奇珍直接覆盖全文明所有城**
	 *    （⚠️ 文明6 是只覆盖 4 座城，那是为了鼓励资源交易）。
	 *
	 * ⏳ 它提供多少安宁度，等安宁度字段落地后填（🔗 旧 H-98）。
	 * ⚠️ 加在**末尾** —— 前面三项的枚举值因此没变，存档不受影响。
	 */
	Luxury,

	Num
};

/** 资源类别的中文名（数据表里填这个）：奖励 · 安抚物 · 战略 · 奇珍 */
XWCORE_API const TCHAR* GetResourceClassName(EResourceClass Class);
XWCORE_API const TCHAR* GetResourceClassId(EResourceClass Class);   // 英文 Id（日语版 T-1a）

/**
 * ⭐ 一条放置条目（2026-09-24，照 civilopedia 资源页「放置」栏）。
 *
 * 文明6 的规则：一格**有地貌就只看地貌**，**没有地貌才看地形 + 起伏**。
 *   - 地形条目：Feature = None，Terrain / Elevation 指定（例：平原 · 平地、草原 · 丘陵）
 *   - 地貌条目：Feature 指定，Terrain / Elevation 为 Num = 不限（例：森林、雨林）
 *   - 泛滥平原分沙漠 / 草原 / 平原三种，所以泛滥平原条目**带底地形**
 *
 * ⚠️ 旧的三个 Allowed* 列表是「地形 × 地貌 × 起伏」的笛卡尔积，表达不了
 *    「平原平地 或 沙漠丘陵」这种组合（铝就是）。所以文明6 有放置规则的资源一律走这里。
 */
struct FResourcePlacement
{
	ETerrainType Terrain = ETerrainType::Num;       // Num = 不限
	EElevationType Elevation = EElevationType::Num; // Num = 不限
	EFeatureType Feature = EFeatureType::None;

	bool Matches(ETerrainType InTerrain, EFeatureType InFeature, EElevationType InElevation) const
	{
		return InFeature == Feature
			&& (Terrain == ETerrainType::Num || Terrain == InTerrain)
			&& (Elevation == EElevationType::Num || Elevation == InElevation);
	}
};

/**
 * 一种资源的投放规则。
 *
 * 有 Placements 就只看它；没有才走旧的三个 Allowed* 列表（空 = 不限制该维度）。
 * ⚠️ 走旧列表的只剩文明6 地图上不长的几种：安抚物六种（本作独有）与
 *    肉桂 · 丁香 · 麝香 · 亚麻 · 檀香 · 香水（文明6 靠城邦 / 大商人，本作放上地图）。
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
	 * 学会哪个星位图节点才看得见（2026-09-26，ER-6-3 资源显示）。
	 *
	 * `None` = 一开始就看得见（奖励、奇珍、安抚物）。
	 * ⚠️ 看不见的资源，对这个文明来说**当作这里没有资源**：不给产出、不进存量、
	 *    不算改良配得上。只有战略资源设了这一项。
	 */
	FName RevealedBy;

	/**
	 * ⭐⭐ 这种资源给**全文明**提供多少**安宁度**（2026-09-21）。
	 *
	 * ⚠️ 只有奇珍非零。⭐ 文明6 原值：每种独特奢侈资源 **+1**。
	 *
	 * ⚠️⚠️ **覆盖规则与文明6 不同**：文明6 是「一种资源只覆盖 4 座城」
	 *    （⭐ 那是为了鼓励资源交易），⭐⭐ 而用户 2026-09-21 定
	 *    **直接覆盖全文明所有城**。
	 *
	 * ⚠️ 同一种资源**有多份也只算一次** —— ⭐ 这一条与文明6 相同。
	 * ⏳ 消费它的是安宁度结算（🔗 旧 H-98 步骤 2），本步骤只把数填上。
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

	/** ⭐ 放置条目，照 civilopedia。非空时下面三个 Allowed* 不起作用 */
	TArray<FResourcePlacement> Placements;

	/** 允许出现的基础地形。空 = 不限 */
	TArray<ETerrainType> AllowedTerrains;

	/** 允许出现的地貌。空 = 不限 */
	TArray<EFeatureType> AllowedFeatures;

	/** 允许出现的起伏。空 = 不限 */
	TArray<EElevationType> AllowedElevations;

	/** 同类资源之间的相对权重 */
	float Weight = 1.0f;

	/** 能不能长在水域格上（投放时水陆分流用） */
	bool AllowsWater() const
	{
		if (Placements.Num() > 0)
		{
			for (const FResourcePlacement& P : Placements)
			{
				if (P.Terrain == ETerrainType::Coast || P.Terrain == ETerrainType::Ocean
					|| P.Terrain == ETerrainType::Lake || P.Feature == EFeatureType::Reef)
				{
					return true;
				}
			}
			return false;
		}
		return AllowedTerrains.Contains(ETerrainType::Coast)
			|| AllowedTerrains.Contains(ETerrainType::Lake)
			|| AllowedTerrains.Contains(ETerrainType::Ocean);
	}

	bool Matches(ETerrainType Terrain, EFeatureType Feature, EElevationType Elevation) const
	{
		if (Placements.Num() > 0)
		{
			for (const FResourcePlacement& P : Placements)
			{
				if (P.Matches(Terrain, Feature, Elevation)) { return true; }
			}
			return false;
		}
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
/** 地上的一堆资源（解耦 J8 从献祭搬来；没有文明的击杀者、或怪物倒下满回合自己死时掉的；谁先站上去归谁，D-2a） */
struct FGroundLoot
{
	int32 Tile = INDEX_NONE;
	TArray<FName> Resources;
	TArray<int32> Counts;

	friend FArchive& operator<<(FArchive& Ar, FGroundLoot& L)
	{
		Ar << L.Tile << L.Resources << L.Counts;
		return Ar;
	}
};

class FXWWorld;

namespace XWResources
{
	/** ⭐ 资源内容表。奖励与战略两类是文明6 真数据，安抚物那一类是本作的采集点 */
	XWCORE_API const TArray<FResourceDefinition>& GetAll();

	XWCORE_API const FResourceDefinition* Find(FResourceId Id);
	XWCORE_API const FResourceDefinition* Find(FName Name);
	XWCORE_API FResourceId FindId(FName Name);

	/**
	 * 这个文明看不看得见这种资源。
	 * `Viewer == nullptr` = 不分文明，按地图真实数据（调试与地块产出层用）。
	 */
	/** `RevealedBy` 写这个 = 后面时代的资源，还没有星，谁都看不见（第一版落地 L2c） */
	XWCORE_API FName GetLaterRevealId();

	XWCORE_API bool IsVisibleTo(const FResourceDefinition& Def,
		const FCivilizationProgress* Viewer);

	/** 往这一格的资源堆里加几份（没有就新起一堆） */
	XWCORE_API void AddGroundLoot(FXWWorld& World, int32 Tile, FName Resource, int32 Count);
	/** 地上的资源堆：有文明的人站上去就收进本文明库存，谁先站上去归谁（和物品拾取同一个时机；第一版落地 L5b 从献祭挪来，规则不变） */
	XWCORE_API void TickGroundLoot(FXWWorld& World);
}

/** ⚠️ 旧名。投放算法还在用，逐步换掉 */
namespace XWPlaceholderResources
{
	inline const TArray<FResourceDefinition>& Get() { return XWResources::GetAll(); }
}
