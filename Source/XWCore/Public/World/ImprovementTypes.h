// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"
#include "World/TileTypes.h"
#include "World/YieldTypes.h"
#include "World/Modifiers.h"
#include "World/Placement.h"

/**
 * ============================================================================
 * 改良设施
 * ============================================================================
 *
 * 【它和区域/建筑是完全不同的东西】
 *
 *                     区域 / 建筑            改良设施
 *     谁来建          城市的生产队列         **一个人走过去，花几回合**
 *     占区域名额吗    占                     **不占**
 *     城外能建吗      不能                   能（领土内即可）
 *     打断了会怎样    进度留在队列里         **人走了就停**
 *
 *   改良设施是**真正用到「人要走过去」的系统**：
 *      移动、采集、建造改良、商队是同一条链上的几节。
 *
 * 【没有建造者单位】
 *   派一个市民出去建农场 = 这座城**少一个人干活**好几回合，
 *   而且他在城外**会被杀**。这是真实的取舍，
 *   不是文明6 那种"造个建造者消耗掉"。
 *
 * 【谁能建：文明级解锁】
 *   通用技能挂在树上，解锁之后**所有人**都会 ——
 *   所以这里不查"这个人会不会"，只查"这个文明研出来没有"。
 *
 * 【数值是文明6 真数据（查证过）】
 *   **农场在文明6 里不需要任何科技**，灌溉解锁的是**种植园**。
 * ============================================================================
 */


/** 一种改良设施 */
struct FImprovementDef
{
	FName Id;
	FString DisplayName;

	/**
	 * 它给这块地加多少产出。
	 * ⚠️ 这是**改良本身**的产出，与"资源因改良而给全额"是两回事。
	 */
	FYields Yields;

	/** 提供的住房。文明6 里多数改良给 +0.5 */
	float Housing = 0.0f;

	/** 给自己这一格的加成（`Effects` 列，效果骨架写法；只能 `TileYield.*`、只能用只看这一格的条件，在格产出里读） */
	TArray<FModifierEntry> Effects;

	/** 标签：功能标签与级别标签（Tier.I ~ Tier.IV，时代表开放，开了才能建） */
	TArray<FName> Tags;

	/** 允许的基础地形。空 = 不限 */
	TArray<ETerrainType> AllowedTerrains;

	/** 允许的地貌。空 = 不限 */
	TArray<EFeatureType> AllowedFeatures;

	/** 允许的起伏。空 = 不限 */
	TArray<EElevationType> AllowedElevations;

	/**
	 * 无视 `AllowedTerrains` 的地貌 —— 有这个地貌就不再看底下是什么地形。
	 *
	 * 为泛滥平原而设：文明6 的农场能建在**任何**泛滥平原上，
	 *    而我们的泛滥平原会铺到沙漠上（`HydrologyPass`），
	 *    光靠 `AllowedTerrains = {草原, 平原}` 会把沙漠泛滥平原挡在外面。
	 */
	TArray<EFeatureType> TerrainOverrideFeatures;

	/**
	 * ⚠️ 只能建在**配得上的资源**上。
	 *
	 * 文明6 里采石场 / 牧场 / 营地 / 种植园 / 渔船 / 油井都是这一类。
	 * 它们的三个 Allowed 列表全是空的 = 不限地形，少了这一条，
	 *    按地形挑改良时会给一块空沙漠配上**采石场**。
	 */
	bool bRequiresResource = false;

	/**
	 * 这种改良"配"哪些资源 —— 配上了，资源才给全额产出与战略存量。
	 *
	 * 空 = 不配任何资源（比如建在空地上的农场）。
	 */
	TArray<FName> ImprovedResources;

	// 随科技追涨的产出走星的效果（`TileYield.* | Improvement:<改良>`）

	/** 站在上面的人受到的伤害改多少百分比（哨堡 −15；战斗算伤害时读） */
	float DamageTakenPct = 0.0f;

	/** 敌人走进这一格或相邻的格，当回合移动结束（哨堡；接在控制区上，寻路与移动都照这一条） */
	bool bHaltsEnemies = false;

	/** 减灾（`Mitigation` 列，效果骨架写法，只用 Tile 范围的词；灾害那边按词读） */
	TArray<FModifierEntry> Mitigation;

	/** 不要人工作、不出产，但占住这一格（堤坝、水渠） */
	bool bNoWorker = false;

	/** 位置条件（`XWPlacement` 写法） */
	FPlacementGroups Placement;

	bool MatchesTerrain(ETerrainType Terrain, EFeatureType Feature,
		EElevationType Elevation) const
	{
		// 泛滥平原一类的地貌自带通行证，底下是沙漠也照建
		const bool bOverridden = TerrainOverrideFeatures.Contains(Feature);

		if (!bOverridden
			&& AllowedTerrains.Num() > 0 && !AllowedTerrains.Contains(Terrain))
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

	bool Improves(FName ResourceName) const
	{
		return ImprovedResources.Contains(ResourceName);
	}
};


namespace XWImprovements
{
	/** 改良设施内容表。数值是文明6 真数据（查证过） */
	XWCORE_API const TArray<FImprovementDef>& GetAll();

	XWCORE_API const FImprovementDef* Find(FImprovementId Id);
	XWCORE_API const FImprovementDef* Find(FName Name);
	XWCORE_API FImprovementId FindId(FName Name);

	/** 这种改良是不是这一种：Id 相同（相邻加成、信条、神迹按这个认） */
	XWCORE_API bool IsKind(const FImprovementDef* Def, FName Kind);
	XWCORE_API bool IsKind(FImprovementId Id, FName Kind);
}
