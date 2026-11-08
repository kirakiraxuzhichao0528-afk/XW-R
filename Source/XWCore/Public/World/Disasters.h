// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;

/**
 * ============================================================================
 * 灾害：洪水、旱灾（第一版落地 L7c，2026-10-25 用户定；系统卡 LAND.Disasters）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 判定 | 回合 ② 全体结算，每座城按自己的条件每种掷一次（世界随机流「灾害」）；条件、几率、持续、凶兆写在 `Disasters.csv`，受损的数在 `Params.csv` 的 Disaster 段 |
 * | 洪水 | 领土里有临河或泛滥平原的陆地格：这些格上的改良各 50% 被毁（要修）、存粮减半；之后 2 年这些格有人耕就食物 +1（沃土） |
 * | 旱灾 | 领土陆地格一半以上是沙漠、平原，且市中心不挨河、湖、绿洲：4 ~ 8 回合里有人耕、食物 ≥ 1 的陆地格食物 −1 |
 * | 凶兆 | 本国一座城受灾：王名分 −（同一年同一种只算一次）；编年史「天灾」；奏章（禀报、请示、祭司的异象）由奏章听编年史递 |
 * | 规则兜底的王 | 国库够（留 50）就给受灾的分城拨款、减免上交 |
 */

enum class EDisasterKind : uint8
{
	Flood = 0,
	Drought,   // 瘟疫 2026-11-08 删（2.0 落地 D4-1）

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
	/** 凶兆：王名分降多少 */
	float Omen = 0.0f;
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

	friend FArchive& operator<<(FArchive& Ar, FCityDisaster& D)
	{
		Ar << D.DroughtUntil << D.FertileTiles << D.FertileUntil << D.LastFlood;
		return Ar;
	}
};

/** 一国今年各种灾害算过凶兆没有：记的是年份（回合 ÷ 一年几回合），没算过 = INDEX_NONE */
struct FCivDisasterOmens
{
	int32 Year[(int32)EDisasterKind::Num] = { INDEX_NONE, INDEX_NONE };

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

	friend FArchive& operator<<(FArchive& Ar, FWorldDisasters& D)
	{
		XWArchive::SerializeSorted(Ar, D.Cities);
		XWArchive::SerializeSorted(Ar, D.Omens);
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
};

namespace XWDisasters
{
	XWCORE_API const FDisasterDef* FindDef(EDisasterKind Kind);
	XWCORE_API const FCityDisaster* Find(const FXWWorld& World, FCityHandle City);

	/** 这座城现在旱着没有 */
	XWCORE_API bool IsDrought(const FXWWorld& World, FCityHandle City);
	/** 这座城会不会遇到（地形、人口条件） */
	XWCORE_API bool IsEligible(const FXWWorld& World, FCityHandle City, EDisasterKind Kind);

	/**
	 * 这一格有没有被减灾的改良护着（2.0 落地 B5-10）：几格内有没被毁的改良、`Mitigation` 列写了 Effect，
	 * 它写的数就是护几格（堤坝 `FloodGuard 1`：自己和挨着的河边格；水渠 `DroughtGuard 2`：两格内）
	 */
	XWCORE_API bool IsGuarded(const FXWWorld& World, int32 Tile, FName Effect);
	/** 编年史「天灾」的 Count 拆回种类（奏章听编年史用）：0 洪水 · 1 旱灾 */
	XWCORE_API EDisasterKind KindOfChronicle(int32 Count);

	/** 回合 ② 全体结算：到期的结束、判新的 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 这座城遭一次（掷中了，或场景、开发命令指定）。返回成没成（已经在闹、不符合条件不成） */
	XWCORE_API bool Strike(FXWWorld& World, FCityHandle City, EDisasterKind Kind);
}
