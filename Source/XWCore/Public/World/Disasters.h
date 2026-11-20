// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;

/**
 * ============================================================================
 * 灾害：洪水、旱灾、火山、地震、火灾（第一版落地 L7c，2026-10-25 用户定；火山、地震、火灾与小大两档 2.0 落地 B8b；系统卡 LAND.Disasters）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 判定 | 回合 ③ 各文明结算（挂在那一段的回调里），每座城按自己的条件每种掷一次（世界随机流「灾害」）；条件、几率、持续、凶兆写在 `Disasters.csv`，受损的数在 `Params.csv` 的 Disaster 段 |
 * | 洪水 | 领土里有临河或泛滥平原的陆地格：这些格上的改良各 50% 被毁（要修）、存粮减半；之后 2 年这些格有人耕就食物 +1（沃土） |
 * | 旱灾 | 领土陆地格一半以上是沙漠、平原，且市中心不挨河、湖、绿洲：4 ~ 8 回合里有人耕、食物 ≥ 1 的陆地格食物 −1 |
 * | 凶兆 | 本国一座城受灾：王名分 −（同一年同一种只算一次）；编年史「天灾」；奏章（禀报、请示、祭司的异象）由奏章听编年史递 |
 * | 规则兜底的王 | 国库够（留 50）就给受灾的分城拨款、减免上交 |
 */

enum class EDisasterKind : uint8
{
	Flood = 0,
	Drought,   // 瘟疫 2026-11-08 删（2.0 落地 D4-1）
	Volcano,   // 火山喷发（2.0 落地 B8b；按火山掷：先活跃，再喷）
	Quake,     // 地震（B8b；城心离板块边界近的城）
	Fire,      // 火灾（B8b；领土里有树林、雨林、草原的城）

	Num
};

XWCORE_API const TCHAR* GetDisasterKindId(EDisasterKind Kind);

/** 灾害表的一行（`Disasters.csv`） */
struct FDisasterDef
{
	EDisasterKind Kind = EDisasterKind::Num;
	/** 每回合几率（0 ~ 1） */
	float Chance = 0.0f;
	/** 人口至少多少才会遇到 */
	int32 MinPopulation = 0;
	/** 持续几回合（掷 Min ~ Max；0 = 当回合） */
	int32 MinTurns = 0;
	int32 MaxTurns = 0;
	/** 凶兆：王名分降多少（大的降 MajorOmen） */
	float Omen = 0.0f;
	float MajorOmen = 0.0f;
};

/** 一座城的灾害状态 */
struct FCityDisaster
{
	/** 旱灾到哪回合为止（不含） */
	int32 DroughtUntil = INDEX_NONE;
	/** 沃土：洪水泡过的格，到哪回合为止（不含） */
	TArray<int32> FertileTiles;
	int32 FertileUntil = INDEX_NONE;
	/** 上一次洪水的回合（场景、面板用） */
	int32 LastFlood = INDEX_NONE;
	/** 沃土每格加多少粮（大洪水更肥，B8b；0 = 照参数 FertileFood） */
	float FertileFood = 0.0f;
	/** 焦土：火烧过的格，到哪回合为止有人耕多粮（B8b） */
	TArray<int32> BurntTiles;
	int32 BurntUntil = INDEX_NONE;
	/** 地震后矿藏露出：到哪回合为止矿场多一份生产（B8b） */
	int32 OreUntil = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FCityDisaster& D)
	{
		Ar << D.DroughtUntil << D.FertileTiles << D.FertileUntil << D.LastFlood;
		Ar << D.FertileFood << D.BurntTiles << D.BurntUntil << D.OreUntil;   // 186（B8b）
		return Ar;
	}
};

/** 一国今年各种灾害算过凶兆没有：记的是年份（回合 ÷ 一年几回合），没算过 = INDEX_NONE */
struct FCivDisasterOmens
{
	int32 Year[(int32)EDisasterKind::Num];

	FCivDisasterOmens() { for (int32& Y : Year) { Y = INDEX_NONE; } }

	friend FArchive& operator<<(FArchive& Ar, FCivDisasterOmens& O)
	{
		for (int32& Y : O.Year) { Ar << Y; }
		return Ar;
	}
};

/** 全世界的灾害状态（存档一段） */
struct FWorldDisasters
{
	TMap<FCityHandle, FCityDisaster> Cities;
	TMap<FCivilizationHandle, FCivDisasterOmens> Omens;
	/** 活跃的火山：格 → 从哪回合起活跃（B8b；喷了就移掉） */
	TMap<int32, int32> ActiveVolcanoes;

	friend FArchive& operator<<(FArchive& Ar, FWorldDisasters& D)
	{
		XWArchive::SerializeSorted(Ar, D.Cities);
		XWArchive::SerializeSorted(Ar, D.Omens);
		XWArchive::SerializeSorted(Ar, D.ActiveVolcanoes);   // 186（B8b）
		return Ar;
	}
};

/** 参数（`Params.csv` 的 Disaster 段） */
struct FDisasterParams
{
	/** 洪水：改良各几成被毁、存粮剩几成、沃土几年、沃土每格食物 + */
	float FloodPillageChance = 0.5f;
	float FloodFoodKeep = 0.5f;
	float FertileYears = 2.0f;
	float FertileFood = 1.0f;
	/** 旱灾：每格食物 − */
	float DroughtFood = 1.0f;
	/** 赈济估多少：毁的改良每件按修理费 × 它折金，掉的存粮每点折金，旱灾每格每回合折金 */
	float ReliefRepairGold = 1.0f;
	float ReliefFoodGold = 1.0f;
	float ReliefDroughtGold = 2.0f;

	// --- 2.0 落地 B8b：小大两档、火山、地震、火灾（数全是占位） ---
	/** 掷中以后几成是大的 */
	float MajorChance = 0.2f;
	/** 大洪水：毁改良几率、死几个凡人（按没护着的受淹格占几成折）、沃土每格粮、几年 */
	float FloodPillageChanceMajor = 0.75f;
	float FloodDeathsMajor = 2.0f;
	float FertileFoodMajor = 8.0f;
	float FertileYearsMajor = 3.0f;
	/** 火山：活跃的每年喷的几率；波及格改良被毁的几率、大的楼降级的几率；挨着的城死几个凡人；喷过的格变火山土的几率 */
	float VolcanoEruptChance = 0.5f;
	float VolcanoPillageChance = 0.8f;
	float VolcanoBuildingChance = 0.5f;
	float VolcanoDeaths = 2.0f;
	float VolcanoDeathsMajor = 5.0f;
	float VolcanicSoilChance = 0.3f;
	/** 地震：城心离板块边界至少多近（0 ~ 255）；改良被毁、楼降级的几率；死几个凡人；矿藏露出几年、每座有人干活的矿场多多少生产 */
	int32 QuakeMinProximity = 150;
	float QuakePillageChance = 0.2f;
	float QuakeBuildingChance = 0.1f;
	float QuakeBuildingChanceMajor = 0.3f;
	float QuakeDeaths = 2.0f;
	float QuakeDeathsMajor = 6.0f;
	float QuakeOreYears = 3.0f;
	float QuakeOreProduction = 4.0f;
	/** 火灾：死几个凡人；焦土几年、每格有人耕多多少粮；林场的起火几率减在几格内算 */
	float FireDeaths = 1.0f;
	float FireDeathsMajor = 3.0f;
	float BurntYears = 3.0f;
	float BurntFood = 4.0f;
	int32 FireGuardRadius = 2;
	/** 露出地热裂隙的几率（地震、火山喷完各掷一次） */
	float GeothermalFissureChance = 0.1f;
	/** 每死一个，同城的人恐惧 + 多少 */
	float TerrorPerDeath = 3.0f;
	/** 估赈济：每降一级的楼、每死一个人折金 */
	float ReliefBuildingGold = 60.0f;
	float ReliefDeathGold = 10.0f;
};

/** 一座城一种灾害的缘由与可能性（C3 第 13 步城市面板灾害卡，13-3 甲；只读现有的判定，不加规则） */
struct FDisasterOutlook
{
	bool bEligible = false;
	/** 缘由（文字表 `UI.City.Why.<Reason>`）：会遇到的写为什么会，不会的写缺了什么 */
	FName Reason;
	/** 可能性高：这一种的几率（`Disasters.csv` 的 Chance）高于五种的平均，或两格内有活跃的火山 */
	bool bHigh = false;
	/** 火山：最近那座的格；别的种类 INDEX_NONE */
	int32 Tile = INDEX_NONE;
};

namespace XWDisasters
{
	XWCORE_API const FDisasterDef* FindDef(EDisasterKind Kind);
	XWCORE_API const FCityDisaster* Find(const FXWWorld& World, FCityHandle City);

	/** 这座城现在旱着没有 */
	XWCORE_API bool IsDrought(const FXWWorld& World, FCityHandle City);

	// 保留：C2 年报（活跃的火山、火山瞭望塔的「先知道」）与界面读
	/** 这座火山现在活跃没有（B8b：活跃一年起才会喷） */
	XWCORE_API bool IsVolcanoActive(const FXWWorld& World, int32 Tile);
	/** 这座城会不会遇到（地形、人口条件） */
	XWCORE_API bool IsEligible(const FXWWorld& World, FCityHandle City, EDisasterKind Kind);
	/** 会不会遇到、为什么、可能性高不高（城市面板灾害卡读；判定同 IsEligible） */
	XWCORE_API FDisasterOutlook Describe(const FXWWorld& World, FCityHandle City, EDisasterKind Kind);

	/**
	 * 这一格有没有被减灾的改良护着（2.0 落地 B5-10）：几格内有没被毁的改良、`Mitigation` 列写了 Effect，
	 * 它写的数就是护几格（堤坝 `FloodGuard 1`：自己和挨着的河边格；水渠 `DroughtGuard 2`：两格内）
	 */
	XWCORE_API bool IsGuarded(const FXWWorld& World, int32 Tile, FName Effect);
	/** 编年史「天灾」的 Count 拆回种类（奏章听编年史用）：0 洪水 · 1 旱灾 · 2 火山 · 3 地震 · 4 火灾；大的 `Id` 写 Major */
	XWCORE_API EDisasterKind KindOfChronicle(int32 Count);

	/** 回合 ② 全体结算：到期的结束、判新的 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 这座城遭一次（掷中了，或场景、开发命令指定）。返回成没成（已经在闹、不符合条件不成） */
	XWCORE_API bool Strike(FXWWorld& World, FCityHandle City, EDisasterKind Kind);
}
