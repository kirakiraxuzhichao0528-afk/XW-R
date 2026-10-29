// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/TileTypes.h"

struct FCivilizationProgress;

/**
 * ============================================================================
 * 七元产出
 * ============================================================================
 *
 * 在文明6 的六元组基础上新增一轴（神性），信仰的语义被改造。
 *
 * ⚠️ **理性不在其中。** 它不是产出，是每个人与生俱来的池子 ——
 *    容量与恢复速度都是天赋，出生时定死。见 Entity/ReasonTypes.h。
 *
 *    早期方案曾把理性列为第八轴，已推翻：城市不"生产"理性，
 *    理性来自犹格，随人的存在被持续占用，人死则回归。
 * ============================================================================
 */
enum class EYieldType : uint8
{
	/** 食物：人口增长 */
	Food = 0,

	/** 生产力：建造 */
	Production,

	/** 金币：购买与维护 */
	Gold,

	/** 科技：推进科技树 */
	Science,

	/** 文化：推进市政树、扩张边界 */
	Culture,

	/**
	 * 信仰：**货币**。人 → 神方向 ——
	 * 文明的虔诚、崇拜、献祭的投入。用来买宗教建筑（圣地上的楼）。⚠️ 构筑神迹不能用信仰或金币买，只能用生产力造（2026-09-26）。
	 */
	Faith,

	/**
	 * 神性：**资源**。神 → 人方向 ——
	 * 从神那里换回的实际力量。用来提升单位的序列。
	 *
	 * ⚠️ 被人吸收时**消耗等额理性**，接不住就失控。
	 */
	Divinity,

	Num
};

class FWorldMap;

XWCORE_API const TCHAR* GetYieldName(EYieldType Yield);
XWCORE_API const TCHAR* GetYieldId(EYieldType Yield);   // 英文 Id（日语版 T-1a）


/**
 * 一组产出值。
 *
 * 用定长数组而不是七个具名字段：产出会被大量地加、乘、比较，
 * 具名字段会让每个操作都写七遍。
 */
struct XWCORE_API FYields
{
	float Values[(int32)EYieldType::Num] = {};

	float Get(EYieldType Yield) const { return Values[(int32)Yield]; }
	void Set(EYieldType Yield, float Value) { Values[(int32)Yield] = Value; }
	void Add(EYieldType Yield, float Delta) { Values[(int32)Yield] += Delta; }

	bool IsZero() const
	{
		for (float Value : Values)
		{
			if (!FMath::IsNearlyZero(Value)) { return false; }
		}
		return true;
	}

	FYields& operator+=(const FYields& Other)
	{
		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			Values[Index] += Other.Values[Index];
		}
		return *this;
	}

	friend FYields operator+(FYields A, const FYields& B) { return A += B; }

	FYields& operator*=(float Scale)
	{
		for (float& Value : Values) { Value *= Scale; }
		return *this;
	}

	friend FYields operator*(FYields A, float Scale) { return A *= Scale; }

	FString ToString() const;

	friend FArchive& operator<<(FArchive& Ar, FYields& Y)
	{
		for (float& Value : Y.Values) { Ar << Value; }
		return Ar;
	}
};


/**
 * ============================================================================
 * 地块产出表
 * ============================================================================
 *
 * 一格的产出 = 基础地形 + 地貌 + 起伏 + 资源，逐项相加。
 *
 * ⚠️⚠️ **当前的数值全是占位的**，按文明6 的量级摆的。
 *    真实平衡待设计。结构是规则，数值是内容 —— 换数值时这里的代码一行不用改。
 * ============================================================================
 */
struct XWCORE_API FYieldTable
{
	/** 泛滥平原按底下的地形另加（`TerrainYields.csv` 的 Floodplain 行；没写的不加） */
	FYields FloodplainYields[(int32)ETerrainType::Num];

	/** 基础地形的产出 */
	FYields TerrainYields[(int32)ETerrainType::Num];

	/**
	 * 地貌的产出。
	 * ⚠️ 是**叠加**在基础地形之上，不是替换 —— 与移动消耗的处理一致。
	 */
	FYields FeatureYields[(int32)EFeatureType::Num];

	/** 起伏的产出修正 */
	FYields ElevationYields[(int32)EElevationType::Num];

	/**
	 * 一格的总产出（只看这一格自己）。
	 * ⚠️ 神迹格：可工作的给神迹表的产出（取代地形 / 地貌 / 资源），不可工作的为 0。
	 */
	FYields ComputeTileYields(const FTile& Tile,
		const FCivilizationProgress* Viewer = nullptr) const;

	/**
	 * ⭐ 一格的总产出，含**相邻神迹**的影响（2026-09-25，ER-4-5a）：
	 *    余辉 / 启示 / 灾厄给相邻格加产出；骨田（百内型）让相邻格的地形产出翻倍。
	 *    有地图可用的调用方一律用这个。
	 */
	FYields ComputeTileYields(const FWorldMap& Map, int32 TileIndex,
		const FCivilizationProgress* Viewer = nullptr) const;

	/**
	 * 同类改良相邻（第一版落地 L2a-5b）：这一格建着 Improvement 时，每 2 个相邻的同类改良（神的特色算它替换的那种、
	 * 被破坏的不算）加一次 `SameNeighborYields`，最多 `District.SameNeighborMaxTimes` 次。上面那个带地图的已经算进去了；
	 * 规则兜底估「建了以后」时单独加
	 */
	static FYields ComputeSameNeighborYields(const FWorldMap& Map, int32 TileIndex, FImprovementId Improvement);

	// ⚠️ `Viewer`（2026-09-26，资源显示）：按这个文明的眼睛算——它看不见的资源当作不存在
	//    （不给资源产出、改良也不算配得上）。`nullptr` = 按地图真实数据（地块产出层、调试）。

	/** ⚠️ 占位数值表。真实平衡待设计。 */
	static const FYieldTable& GetPlaceholder();
};
