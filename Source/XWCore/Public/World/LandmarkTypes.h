// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"
#include "World/YieldTypes.h"

class FWorldMap;
class FHexGrid;

/**
 * 神迹（天然奇观）的定义与实例。内容表 `NaturalWonders.csv`。
 *
 * 效果只重新组合文明6 原有的机制，不造新机制。
 *
 * FTile::Landmark 存的是神迹种类下标：一张图里每种神迹最多一个，所以种类下标同时也唯一标识
 * 这张图上的那个实例；实例本身（占哪几格、奖励）在 FWorldGenResult::Landmarks。
 */

enum class ELandmarkClass : uint8
{
	Bounty = 0,   // 丰饶：可工作，自身产出高
	Afterglow,    // 余辉：不可通行，相邻格加产出
	Revelation,   // 启示：不可通行，奖励多一份
	Sanctuary,    // 庇护：回复 / 防守
	Calamity,     // 灾厄：活火山 / 卷走

	Num
};

XWCORE_API const TCHAR* GetLandmarkClassName(ELandmarkClass Class);
XWCORE_API const TCHAR* GetLandmarkClassId(ELandmarkClass Class);   // 英文 Id

/** 放在哪。多格神迹的每一格都要满足，且连成一片 */
enum class ELandmarkSite : uint8
{
	Coast,            // 海岸（不结冰）
	Ocean,            // 大洋（不结冰）
	Lake,             // 湖泊
	FlatGrassland,    // 平地草原
	FlatDesert,       // 平地沙漠
	Desert,           // 沙漠平地或丘陵
	Hills,            // 任意陆地地形的丘陵
	Flat,             // 任意陆地地形的平地
	AnyLand,          // 陆地、非山脉、非湖泊
	CoastalLand,      // 陆地非山脉，整块至少一格挨海岸 / 大洋
	WaterfrontLand,   // 同上，湖泊也算
	NearForest,       // 陆地非山脉，整块至少一格挨森林
	NearMountain,     // 陆地非山脉，整块至少一格挨山脉
	Mountains,        // 山脉格
	FlatDesertOrPlains,
	PlainsOrGrassland,
	Rainforest,       // 长着雨林
	Volcano,          // 第一格是火山，其余是相连的山脉
	Fallen,           // 坠落：建图不放，神战打死外神时落在它那一格

	Num
};

XWCORE_API const TCHAR* GetLandmarkSiteId(ELandmarkSite Site);   // 英文 Id

/** 奖励形状：双 S，或一个 S + 两个 A */
enum class ELandmarkReward : uint8
{
	OneS = 0,   // 一条 S 级构筑术式（启示、灾厄、庇护）
	TwoA,       // 两条 A 级构筑术式（丰饶、余辉）

	Num
};

XWCORE_API const TCHAR* GetLandmarkRewardId(ELandmarkReward Reward);   // 英文 Id

/**
 * 组合进来的文明6 原有效果。这里只记「这个神迹有这条效果」，各条由用到它的系统读
 * （城的淡水、移动、战斗、产出、生产队列、深渊）。
 */
enum class ELandmarkEffect : uint8
{
	FreshWater,                  // 淡水（火山口湖 / 伊卡-吉尔 / 棉花堡 / 青春之泉）
	NoFreshWater,                // 不提供淡水（玫瑰湖 / 死海）
	MovePlusOne,                 // 移动 +1（巧克力山 / 潘塔纳尔 / 戈布斯坦 / 乌布苏）
	DefensePlus3,                // 防御 +3（巧克力山 / 戈布斯坦）
	DefenseMinus2,               // 防御 −2（潘塔纳尔）
	DefensePlus15,               // 在此防御 +15（下龙湾）
	FullHealAdjacent,            // 相邻单位休整一回合满血（死海）
	HealAnywhereOnVisit,         // 到过的人在任意领土 +10 回复（青春之泉）
	AdjacentDistrictProduction,  // 相邻格建楼 +50% 生产力（伊卡-吉尔）
	DoubleAdjacentTerrain,       // 相邻格地形产出翻倍（百内）
	NoImprovements,              // 不能放改良（多佛白崖）；本作所有神迹格都不能放
	SweepAway,                   // 进入的人被卷到远处海域（百慕大）

	Num
};

XWCORE_API const TCHAR* GetLandmarkEffectId(ELandmarkEffect Effect);   // 英文 Id

struct FLandmarkDef
{
	FName Id;
	FString DisplayName;

	ELandmarkClass Class = ELandmarkClass::Bounty;
	int32 TileCount = 1;
	ELandmarkSite Site = ELandmarkSite::AnyLand;

	/** 可工作 = 可通行、格子产出 = TileYields；否则不可通行 */
	bool bWorkable = false;

	/** 神迹格自身的产出（取代地形 / 地貌 / 资源的产出） */
	FYields TileYields;

	/** 每个相邻格加的产出（同一个神迹对同一格只算一次） */
	FYields AdjacentYields;

	/** 探完给几条什么级的构筑术式（建图时就留好，`FLandmarkInstance::RewardSkills`；按类填） */
	ELandmarkReward Reward = ELandmarkReward::OneS;

	TArray<ELandmarkEffect> Effects;

	bool HasEffect(ELandmarkEffect Effect) const { return Effects.Contains(Effect); }
};

/** 一张图上的一个神迹 */
struct FLandmarkInstance
{
	/** 种类 id（= 神迹表的 id） */
	FName DefId;

	/** 占哪几格。第一格是锚点 */
	TArray<int32> Tiles;

	/** 建图时分到的术式（中立构筑池里的构筑术式，级别看 `FLandmarkDef::Reward`；探完这座神迹的文明解开） */
	TArray<FName> RewardSkills;

	friend FArchive& operator<<(FArchive& Ar, FLandmarkInstance& Instance)
	{
		Ar << Instance.DefId;
		Ar << Instance.Tiles;
		Ar << Instance.RewardSkills;
		return Ar;
	}
};

/** 神迹其余效果的数值（`Params.csv` 的 `Landmark` 段） */
struct FLandmarkParams
{
	/** 在此防御：每 1 点少受多少 % 伤害（+3 → 9%，+15 → 45%，−2 → 多受 6%） */
	float DefensePercentPerPoint = 3.0f;
	/** 到过回春泉的人，在任何文明的城的领土里每回合回多少神性 */
	float VisitRecoveryPerTurn = 10.0f;
	/** 神迹相邻格上建楼，投入的生产力多几 % */
	float AdjacentDistrictProductionPercent = 50.0f;
};

namespace XWLandmarks
{
	/** 全部（表序）。⚠️ 下标就是 FTile::Landmark 里存的值，只能往后加 */
	XWCORE_API const TArray<FLandmarkDef>& GetAll();

	XWCORE_API const FLandmarkDef* Find(FLandmarkId Id);
	XWCORE_API const FLandmarkDef* Find(FName Id);
	XWCORE_API FLandmarkId FindId(FName Id);

	/** 建图会放的有几种（「坠落」那几行不算） */
	XWCORE_API int32 CountPlaceable();

	/** 这一格上的神迹；没有 → nullptr */
	XWCORE_API const FLandmarkDef* FindAt(const FWorldMap& Map, int32 Tile);

	/** 这一格的相邻格（bIncludeSelf：连这一格本身）上有没有带这条效果的神迹 */
	XWCORE_API bool IsNextTo(const FWorldMap& Map, const FHexGrid& Grid, int32 Tile, ELandmarkEffect Effect, bool bIncludeSelf);

	/** 「在此防御」的点数合计（+3 / −2 / +15） */
	XWCORE_API float GetDefensePoints(const FLandmarkDef& Def);
}
