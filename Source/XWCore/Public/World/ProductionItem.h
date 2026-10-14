// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityHandles.h"

/**
 * ============================================================================
 * 生产队列里的一项
 * ============================================================================
 *
 * ⚠️ 单独一个头文件，是为了让 FCity 能持有队列而不必 include 整个
 *    ProductionQueue.h（那会转出 CityTypes → ProductionQueue → DistrictTypes
 *    → CityTypes 的循环）。
 *
 *    与 Entity/EntityHandles.h 同一个思路：**被广泛引用的小东西要能单独取用**。
 * ============================================================================
 */


/** 队列里能造什么 */
enum class EProductionItemType : uint8
{
	/** 区域 —— 需要指定放在哪一格 */
	District = 0,

	/** 建筑 —— 需要指定盖在哪个区域上 */
	Building,

	/** ⏳ 单位：招募 = 把市民派出去，等 M7 */
	Unit,

	/** ⏳ 工程：等内容表 */
	Project,

	/**
	 * 构筑神迹（2026-09-26，ER-6-9）—— `BuildingId` 放神迹 Id、`TargetTile` 放格。
	 * ⚠️ 入队走 `XWWonder::Enqueue`、投满由世界层 `XWWonder::OnProductionFinished` 落地（要看全世界唯一）
	 */
	Wonder,

	/**
	 * 修复已破坏的改良（2026-09-30，ER-6-11d d4-c2）—— `BuildingId` 放改良 Id、`TargetTile` 放格。
	 * ⚠️ 入队走 `XWImprove::EnqueueRepair`、投满由世界层 `XWImprove::OnRepairFinished` 落地（要改地图）
	 */
	Repair,

	Num
};

XWCORE_API const TCHAR* GetProductionItemTypeName(EProductionItemType Type);


/** 队列里的一项 */
struct XWCORE_API FProductionItem
{
	EProductionItemType Type = EProductionItemType::Building;

	/** 建筑 id（Type == Building 时有效） */
	FName BuildingId;

	/** 区域类型与目标格（Type == District 时有效） */
	EDistrictType DistrictType = EDistrictType::CityCenter;
	int32 TargetTile = INDEX_NONE;

	/** 目标区域（Type == Building 时有效） */
	FDistrictHandle TargetDistrict;


	/** 总共要多少生产力 */
	float ProductionCost = 0.0f;

	/** 已经投进去多少 */
	float AccumulatedProduction = 0.0f;

	/**
	 * ⭐⭐ 下单的那一回合（M8.3-8）—— ⚠️ 「这一项等了多久」唯一的来源。
	 *
	 * ⚠️⚠️ 这一个字段**要进存档** —— ⭐ 它不是统计，是**队列状态本身**：
	 *    读档之后队首还在等，⚠️ 而"从什么时候开始等的"读不回来的话，
	 *    ⭐ 平均等待就会在每次读档时被悄悄清零。
	 *    ⚠️ 与产能总账相反：⭐ 那个是证据，不进存档。
	 *
	 * ⏳ `INDEX_NONE` = 没盖过戳（测试直接塞进队列的项）—— ⭐ 记账时当 0 算。
	 */
	int32 EnqueuedTurn = INDEX_NONE;

	/**
	 * ⭐ 这一项在产能总账里叫什么名字（M8.3-8）。
	 *
	 * ⚠️⚠️ 必须与 `FBuildPriorityEntry::Id` **同一个口径** ——
	 *    ⭐ 两边算法一飘，总账里就会出现「下过单、但从没投过锤子」的幽灵行，
	 *    ⚠️ 而那种行看起来**像一条真发现**。
	 */
	FName GetLedgerId() const
	{
		// ⚠️⚠️ **必须与 `MakeDistrictEntry` 用同一个函数**（M8.7 修）——
		//    ⭐ M8.6-7 把打分侧改成了 `GetDistrictTypeId`（英文），
		//    ⚠️ 这里却还是 `GetDistrictTypeName`（中文），⭐⭐ 于是总账里
		//       同一样东西裂成两行：「Encampment 想过 4588 完成 0」+
		//       「军营 想过 0 完成 2」—— ⚠️ 而那种行**看起来像一条真发现**。
		return (Type == EProductionItemType::District)
			? FName(GetDistrictTypeId(DistrictType))
			: BuildingId;
	}

	float GetRemaining() const
	{
		return FMath::Max(0.0f, ProductionCost - AccumulatedProduction);
	}

	bool IsComplete() const { return AccumulatedProduction >= ProductionCost; }

	FString Describe() const;

	friend FArchive& operator<<(FArchive& Ar, FProductionItem& Item)
	{
		uint8 TypeRaw = (uint8)Item.Type;
		Ar << TypeRaw;
		if (Ar.IsLoading()) { Item.Type = (EProductionItemType)TypeRaw; }

		Ar << Item.BuildingId;

		uint8 DistrictRaw = (uint8)Item.DistrictType;
		Ar << DistrictRaw;
		if (Ar.IsLoading()) { Item.DistrictType = (EDistrictType)DistrictRaw; }

		Ar << Item.TargetTile;
		Ar << Item.TargetDistrict;

		// ⚠️ 2026-09-22：`Track` / `FaithCost` 随神迹轨删除。

		Ar << Item.ProductionCost;
		Ar << Item.AccumulatedProduction;
		Ar << Item.EnqueuedTurn;   // ⭐ M8.3-8 —— ⚠️ 见字段上的注释
		return Ar;
	}
};

namespace XWProduction
{
	/**
	 * 生产项的显示名（解耦 J6）：神迹、修复这类要查别的系统的表才知道名字的，由那个系统在自己的 cpp 里用
	 * `FXWProductionNameRegistrar` 登记，生产不回头调它。找到就写进 OutName 返回 true；没登记、没找到时显示 Id
	 */
	using FItemNameLookup = bool (*)(FName Id, FString& OutName);
	XWCORE_API void AddItemNameLookup(EProductionItemType Type, FItemNameLookup Lookup);
}

/** 在 .cpp 里用：`static FXWProductionNameRegistrar GName(EProductionItemType::Wonder, &FindWonderName);` */
struct XWCORE_API FXWProductionNameRegistrar
{
	FXWProductionNameRegistrar(EProductionItemType Type, XWProduction::FItemNameLookup Lookup) { XWProduction::AddItemNameLookup(Type, Lookup); }
};
