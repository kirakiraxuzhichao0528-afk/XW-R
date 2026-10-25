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
 * 改良设施（M5.2）
 * ============================================================================
 *
 * 【⚠️ 它和区域/建筑是完全不同的东西】
 *
 *                     区域 / 建筑            改良设施
 *     谁来建          城市的生产队列         ⭐ **一个人走过去，花几回合**
 *     占区域名额吗    占                     **不占**
 *     城外能建吗      不能                   能（领土内即可）
 *     打断了会怎样    进度留在队列里         ⚠️ **人走了就停**
 *
 *   ⭐ 于是改良设施是**第二个真正用到「人要走过去」的系统**
 *      （第一个是 M5.1 的采集）。
 *      M1 的移动、M5.1 的采集、M5.2 的建造、M5.3 的商队，
 *      是同一条链上的四节。
 *
 * 【⚠️ 没有建造者单位】（L2-6）
 *   派一个市民出去建农场 = 这座城**少一个人干活**好几回合，
 *   而且他在城外**会被杀**。这是真实的取舍，
 *   不是文明6 那种"造个建造者消耗掉"。
 *
 * 【⭐ 谁能建：文明级解锁】（2026-09-01 用户修订）
 *   通用技能挂在树上，解锁之后**所有人**都会 ——
 *   ⚠️ 所以这里不查"这个人会不会"，只查"这个文明研出来没有"。
 *
 * 【⚠️⚠️ 数值是文明6 真数据，2026-09-01 查证过】
 *   ⭐ 查证时抓到进步树里一个错：**农场在文明6 里不需要任何科技**，
 *      灌溉解锁的是**种植园**。原先写成了灌溉解锁农场。
 * ============================================================================
 */


/** 一种改良设施 */
struct FImprovementDef
{
	FName Id;
	FString DisplayName;

	/**
	 * ⭐ 它给这块地加多少产出。
	 * ⚠️ 这是**改良本身**的产出，与"资源因改良而给全额"是两回事。
	 */
	FYields Yields;

	/** 提供的住房。⚠️ 文明6 里多数改良给 +0.5 */
	float Housing = 0.0f;

	/** 给自己这一格的加成（`Effects` 列，效果骨架写法；只能 `TileYield.*`、只能用只看这一格的条件，在格产出里读；3d-3b） */
	TArray<FModifierEntry> Effects;

	/**
	 * 神的特色（`Specials` 列，效果骨架写法，L9b）：作用在这一格、规则在 `World/GodSpecials` 里读的那些词
	 * （干活的人每年恐惧、附近交战加信仰、附近击杀怪物加注视、格的视野、敌人走近报信、给相邻改良的产出、给所属城的安宁、建在国境外、刀耕火种）
	 */
	TArray<FModifierEntry> Specials;

	/** `Specials` 里某个词的点数合计（不看条件；没有 = 0） */
	float GetSpecial(FName Effect) const
	{
		float Sum = 0.0f;
		for (const FModifierEntry& E : Specials) { if (E.Effect == Effect) { Sum += E.Value; } }
		return Sum;
	}

	/** 标签：功能标签与级别标签（Tier.I ~ Tier.IV，时代表开放，开了才能建；3d-5） */
	TArray<FName> Tags;

	/** 神的特色（3d-7）：只给主神是这条途径的文明（途径 Id；空 = 通用），替换通用改良 Replaces（那个文明就不能再建被替换的那种） */
	FName UniqueTo;
	FName Replaces;

	/** 建它要几回合。⏳ 占位数值 */

	/** 允许的基础地形。空 = 不限 */
	TArray<ETerrainType> AllowedTerrains;

	/** 允许的地貌。空 = 不限 */
	TArray<EFeatureType> AllowedFeatures;

	/** 允许的起伏。空 = 不限 */
	TArray<EElevationType> AllowedElevations;

	/**
	 * ⭐ 无视 `AllowedTerrains` 的地貌 —— 有这个地貌就不再看底下是什么地形。
	 *
	 * ⚠️ 为泛滥平原而设（2026-09-11 查证）：文明6 的农场能建在**任何**泛滥平原上，
	 *    而我们的泛滥平原会铺到沙漠上（`HydrologyPass`），
	 *    光靠 `AllowedTerrains = {草原, 平原}` 会把沙漠泛滥平原挡在外面。
	 */
	TArray<EFeatureType> TerrainOverrideFeatures;

	/**
	 * ⚠️⚠️ 只能建在**配得上的资源**上（2026-09-11 补）。
	 *
	 * ⭐ 文明6 里采石场 / 牧场 / 营地 / 种植园 / 渔船 / 油井都是这一类。
	 * ⚠️ 缺这一条之前它们的三个 Allowed 列表全是空的 = 不限地形，
	 *    于是 `SuggestImprovement` 的兜底循环会给一块空沙漠推荐**采石场**。
	 */
	bool bRequiresResource = false;

	/**
	 * ⭐ 这种改良"配"哪些资源 —— 配上了，资源才给全额产出与战略存量。
	 *
	 * ⚠️ 空 = 不配任何资源（比如建在空地上的农场）。
	 */
	TArray<FName> ImprovedResources;

	// --- BD-9-0 新增的字段 ------------------------------------------------
	//
	// 同建筑那边：只加字段、不填值、不接消费者，行为零变化。


	/** 自己发多少电（太阳能 2 / 风力 2 / 离岸风力 2 / 地热 4）。消费者：BD-9-1 */
	int32 PowerOutput = 0;

	// 随科技追涨的产出（原 TechBonuses，没人读）第一版落地 L2a-3 删：改成星的效果（`TileYield.* | Improvement:<改良>`）

	/** 要建在水域（渔船 / 渔场 / 海洋家园 / 海上钻机 / 离岸风力）。消费者：BD-9-3 + 航海点数那条链 */
	bool bRequiresWater = false;

	/** 站在上面的人受到的伤害改多少百分比（哨堡 −15，第一版落地 L2a-5b；战斗算伤害时读） */
	float DamageTakenPct = 0.0f;

	/** 敌人走进这一格或相邻的格，当回合移动结束（哨堡；接在控制区上，寻路与移动都照这一条） */
	bool bHaltsEnemies = false;

	/** 档（远古 1、古典 2、蒸汽 3）：派人修要花的金币（`District.ImprovementGoldTier<档>`）与工期（差事 `TileWork<档>`） */
	int32 Tier = 1;

	/** 同类改良相邻：每 2 个相邻的同类改良加一次这些产出，最多 `District.SameNeighborMaxTimes` 次（在格产出里算） */
	FYields SameNeighborYields;

	/** 山脉通道（穿山隧道）。消费者：移动系统（现成） */
	bool bMountainPass = false;

	/** 教义场所（第 5 步 5j）：只有国教现在是这种教义才能建；空 = 不是教义的改良 */
	FName Doctrine;
	/** 位置条件（`XWPlacement` 写法；教义改良另有 `Spaced` 不挨着同一种） */
	FPlacementGroups Placement;
	/** 每年给所在城里信国教主神的人加的关系网络数值（原文，`XWDoctrineSites` 解析） */
	FString Nudge;

	bool MatchesTerrain(ETerrainType Terrain, EFeatureType Feature,
		EElevationType Elevation) const
	{
		// ⭐ 泛滥平原一类的地貌自带通行证，底下是沙漠也照建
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

	/** 算「同类」时认哪一种：神的特色算它替换的那种 */
	FName GetBaseKind() const { return Replaces.IsNone() ? Id : Replaces; }

	bool Improves(FName ResourceName) const
	{
		return ImprovedResources.Contains(ResourceName);
	}
};


namespace XWImprovements
{
	/** ⭐ 改良设施内容表。数值是文明6 真数据（2026-09-01 查证） */
	XWCORE_API const TArray<FImprovementDef>& GetAll();

	XWCORE_API const FImprovementDef* Find(FImprovementId Id);
	XWCORE_API const FImprovementDef* Find(FName Name);
	XWCORE_API FImprovementId FindId(FName Name);

	/** 这种改良是不是这一种：Id 相同，或它是替换这一种的神的特色（3d-7；相邻加成、信条、神迹按这个认） */
	XWCORE_API bool IsKind(const FImprovementDef* Def, FName Kind);
	XWCORE_API bool IsKind(FImprovementId Id, FName Kind);

	/** 主神是这条途径的文明能不能用这种改良（3d-7）：特色只给对应途径；被本国特色替换的通用改良不能用（不管解锁、时代） */
	XWCORE_API bool IsAvailableTo(FName ImprovementId, FName Pathway);

	/**
	 * ⭐ 这块地上的资源，该由哪种改良来配。
	 * @return 找不到时返回无效 id（这资源没有对应的改良）
	 */
	XWCORE_API FName FindImprovementForResource(FName ResourceName);
}
