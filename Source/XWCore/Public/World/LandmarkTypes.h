// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"
#include "World/YieldTypes.h"

class FWorldMap;
class FHexGrid;

/**
 * ============================================================================
 * 神迹（天然奇观）的定义与实例（2026-09-25，ER-4）
 * ============================================================================
 *
 * 内容表：`docs/基地/1-规格/附表/神迹表.md`（32 个）。规则：规格 01「神迹」一节。
 *
 * 【效果只重组文明6 原有的机制】用户 2026-09-25 定「不是换新机制，而是要重新组合原来的机制」。
 *
 * 【FTile::Landmark 存的是**神迹种类下标**】一张图里每种神迹最多一个，
 *    所以种类下标同时也唯一标识这张图上的那个实例；实例本身（占哪几格、奖励）
 *    在 FWorldGenResult::Landmarks。
 * ============================================================================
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
XWCORE_API const TCHAR* GetLandmarkClassId(ELandmarkClass Class);   // 英文 Id（日语版 T-1a）

/** 放在哪（神迹表第三节）。多格神迹的每一格都要满足，且连成一片 */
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
	Fallen,           // 坠落：建图不放，神战打死外神时落在它那一格（2.0 落地 B9-5b）

	Num
};

XWCORE_API const TCHAR* GetLandmarkSiteName(ELandmarkSite Site);
XWCORE_API const TCHAR* GetLandmarkSiteId(ELandmarkSite Site);   // 英文 Id（日语版 T-1a）

/** 奖励形状：双 S，或一个 S + 两个 A */
enum class ELandmarkReward : uint8
{
	OneS = 0,   // 一条 S 级构筑术式（启示、灾厄、庇护，2.0 落地 B6-19）
	TwoA,       // 两条 A 级构筑术式（丰饶、余辉）

	Num
};

XWCORE_API const TCHAR* GetLandmarkRewardName(ELandmarkReward Reward);
XWCORE_API const TCHAR* GetLandmarkRewardId(ELandmarkReward Reward);   // 英文 Id（日语版 T-1a）

/**
 * 组合进来的文明6 原有效果。
 *
 * ⚠️ 这一版（ER-4-5a）只落了会改地块的几条：产出、通行、移动 +1、相邻魅力、相邻地形翻倍。
 *    其余各归其系统（ER-4-5c），这里先把「这个神迹有这条效果」记下来。
 */
enum class ELandmarkEffect : uint8
{
	FreshWater,                  // 淡水（火山口湖 / 伊卡-吉尔 / 棉花堡 / 青春之泉）
	NoFreshWater,                // 不提供淡水（玫瑰湖 / 死海）
	MovePlusOne,                 // 移动 +1（巧克力山 / 潘塔纳尔 / 戈布斯坦 / 乌布苏）   ✅ 已落
	DefensePlus3,                // 防御 +3（巧克力山 / 戈布斯坦）
	DefenseMinus2,               // 防御 −2（潘塔纳尔）
	DefensePlus15,               // 在此防御 +15（下龙湾）
	FullHealAdjacent,            // 相邻单位休整一回合满血（死海）
	HealAnywhereOnVisit,         // 到过的人在任意领土 +10 回复（青春之泉）
	AdjacentDistrictProduction,  // 相邻格建区域 / 奇观 +50% 生产力（伊卡-吉尔）
	CampusAdjacency,             // 学院大量相邻加成（大堡礁）
	TheaterAdjacency,            // 剧院广场大量相邻加成（棉花堡）
	CommercialAdjacency,         // 商业中心大量相邻加成（棉花堡）
	DoubleAdjacentTerrain,       // 相邻格地形产出翻倍（百内）   ✅ 已落
	AtomicEraBonus,              // 原子能时代起 锤 +1 · 科 +2（撒哈拉之眼）
	NoImprovements,              // 不能放改良（多佛白崖）；本作所有神迹格都不能放   ✅ 已落
	Eruption,                    // 活火山喷发（维苏威 / 乞力马扎罗 / 艾雅法拉）
	SweepAway,                   // 进入的人被卷到远处海域（百慕大）

	Num
};

XWCORE_API const TCHAR* GetLandmarkEffectName(ELandmarkEffect Effect);
XWCORE_API const TCHAR* GetLandmarkEffectId(ELandmarkEffect Effect);   // 英文 Id（日语版 T-1a）

struct FLandmarkDef
{
	FName Id;
	FString DisplayName;
	/** 文明6 原型（注释 / 面板用） */
	FString Prototype;

	ELandmarkClass Class = ELandmarkClass::Bounty;
	int32 TileCount = 1;
	ELandmarkSite Site = ELandmarkSite::AnyLand;

	/** 可工作 = 可通行、格子产出 = TileYields；否则不可通行 */
	bool bWorkable = false;

	/** 神迹格自身的产出（⚠️ 取代地形 / 地貌 / 资源的产出） */
	FYields TileYields;

	/** 每个相邻格加的产出（同一个神迹对同一格只算一次） */
	FYields AdjacentYields;

	/** 探完给几条什么级的构筑术式（建图时就留好，`FLandmarkInstance::RewardSkills`；B6-19 起按类填，原「启示类多一份」ExtraReward 删） */
	ELandmarkReward Reward = ELandmarkReward::OneS;

	TArray<ELandmarkEffect> Effects;

	/** 效果的文字（神迹表「组合的效果」列） */
	FString EffectText;

	bool HasEffect(ELandmarkEffect Effect) const { return Effects.Contains(Effect); }
};

/** 一张图上的一个神迹 */
struct FLandmarkInstance
{
	/** 种类 id（= 神迹表的 id） */
	FName DefId;

	/** 占哪几格。第一格是锚点 */
	TArray<int32> Tiles;

	/** ⭐ 建图时分到的术式（ER-4-3b 填；第一版落地 L5d 起是中立构筑池的 A 级构筑术式，探完这座神迹的文明解开） */
	TArray<FName> RewardSkills;

	friend FArchive& operator<<(FArchive& Ar, FLandmarkInstance& Instance)
	{
		Ar << Instance.DefId;
		Ar << Instance.Tiles;
		Ar << Instance.RewardSkills;
		return Ar;
	}
};

/** 神迹其余效果的数值（`Params.csv` 的 `Landmark` 段；ER-4-5c / 远古收尾盘点 R3） */
struct FLandmarkParams
{
	/** 在此防御：每 1 点少受多少 % 伤害（+3 → 9%，+15 → 45%，−2 → 多受 6%） */
	float DefensePercentPerPoint = 3.0f;
	/** 到过回春泉的人，在任何文明的城的领土里每回合回多少神性 */
	float VisitRecoveryPerTurn = 10.0f;
	/** 神迹相邻格上建区域，投入的生产力多几 % */
	float AdjacentDistrictProductionPercent = 50.0f;
	// 白阶泉安宁、泪湖与金骸城商路金币 第一版落地 L5d 搬进神迹表的 Modifiers 列（效果骨架）
};

namespace XWLandmarks
{
	/** 全部 32 个。⚠️ 下标就是 FTile::Landmark 里存的值，只能往后加 */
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
