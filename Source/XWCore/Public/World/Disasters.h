// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;

/**
 * ============================================================================
 * 灾害：洪水、旱灾、瘟疫（第一版落地 L7c，2026-10-25 用户定；系统卡 LAND.Disasters）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 判定 | 回合 ② 全体结算，每座城按自己的条件每种掷一次（世界随机流「灾害」）；条件、几率、持续、凶兆写在 `Disasters.csv`，受损的数在 `Params.csv` 的 Disaster 段 |
 * | 洪水 | 领土里有临河或泛滥平原的陆地格：这些格上的改良各 50% 被毁（要修）、存粮减半；之后 2 年这些格有人耕就食物 +1（沃土） |
 * | 旱灾 | 领土陆地格一半以上是沙漠、平原，且市中心不挨河、湖、绿洲：4 ~ 8 回合里有人耕、食物 ≥ 1 的陆地格食物 −1 |
 * | 瘟疫 | 人口 ≥ 6：0.5% + 每条进出这座城的商路 0.3%；轻 / 重两档，6 回合；城里的人神性上限 −10% / −25%；重的凡人里老人、孩子各 10% 死；城里的人恐惧 + |
 * | 怎么传 | 商路另一头每回合 10%（重 20%）；从疫城出发在地图上的人每回合 5% 染病（自己上限 −10%），进了别的城那座城 20% 染上；战斗区域里有染病的人，同区域的人每人 5% |
 * | 闭城 | 敕令「闭城」「开城」：闭着的城不出人、商路停，不往外传也不被传；闭城时城里的人愤怒 + |
 * | 医馆 | 效果「防疫」`PlagueWard`：上限掉得少一半、不死人 |
 * | 凶兆 | 本国一座城受灾：王名分 −（同一年同一种只算一次）；编年史「天灾」；奏章（禀报、请示、祭司的异象）由奏章听编年史递 |
 * | 规则兜底的王 | 国库够（留 50）就给受灾的分城拨款、减免上交 |
 */

enum class EDisasterKind : uint8
{
	Flood = 0,
	Drought,
	Plague,

	Num
};

XWCORE_API const TCHAR* GetDisasterKindId(EDisasterKind Kind);

/** 灾害表的一行（`Disasters.csv`） */
struct FDisasterDef
{
	EDisasterKind Kind = EDisasterKind::Num;
	/** 每回合几率（0 ~ 1） */
	float Chance = 0.0f;
	/** 每条进出这座城的商路再加多少（瘟疫） */
	float RouteChance = 0.0f;
	/** 人口至少多少才会遇到 */
	int32 MinPopulation = 0;
	/** 持续几回合（掷 Min ~ Max；0 = 当回合） */
	int32 MinTurns = 0;
	int32 MaxTurns = 0;
	/** 重的那一档的几率（只有瘟疫分轻重） */
	float HeavyShare = 0.0f;
	/** 凶兆：王名分降多少（轻 · 重） */
	float Omen = 0.0f;
	float HeavyOmen = 0.0f;
};

/** 一座城的灾害状态 */
struct FCityDisaster
{
	/** 瘟疫：1 轻 · 2 重（0 = 没有），到哪回合为止（不含） */
	uint8 PlagueLevel = 0;
	int32 PlagueUntil = INDEX_NONE;
	/** 瘟疫过后免疫到哪回合（不含） */
	int32 ImmuneUntil = INDEX_NONE;
	/** 旱灾到哪回合为止（不含） */
	int32 DroughtUntil = INDEX_NONE;
	/** 沃土：洪水泡过的格，到哪回合为止（不含） */
	TArray<int32> FertileTiles;
	int32 FertileUntil = INDEX_NONE;
	/** 上一次洪水的回合（场景、面板用） */
	int32 LastFlood = INDEX_NONE;
	/** 闭城 */
	bool bQuarantined = false;

	friend FArchive& operator<<(FArchive& Ar, FCityDisaster& D)
	{
		Ar << D.PlagueLevel << D.PlagueUntil << D.ImmuneUntil << D.DroughtUntil << D.FertileTiles << D.FertileUntil << D.LastFlood << D.bQuarantined;
		return Ar;
	}
};

/** 一国今年各种灾害算过凶兆没有：记的是年份（回合 ÷ 一年几回合），没算过 = INDEX_NONE */
struct FCivDisasterOmens
{
	int32 Year[(int32)EDisasterKind::Num] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };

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
	/** 染了瘟疫、在路上的人：到哪回合为止（不含） */
	TMap<FPersonHandle, int32> Infected;
	TMap<FCivilizationHandle, FCivDisasterOmens> Omens;

	friend FArchive& operator<<(FArchive& Ar, FWorldDisasters& D)
	{
		XWArchive::SerializeSorted(Ar, D.Cities);
		XWArchive::SerializeSorted(Ar, D.Infected);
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
	/** 瘟疫：城里的人神性上限 −%（轻 · 重）、在路上染病的人 −%；重疫凡人里老人、孩子各几成死，多少岁算老；城里的人恐惧 + */
	float PlagueCapLight = 10.0f;
	float PlagueCapHeavy = 25.0f;
	float InfectedCap = 10.0f;
	float PlagueDeathChance = 0.1f;
	int32 ElderAge = 60;
	float PlagueTerror = 15.0f;
	/** 过后免疫几回合 */
	int32 ImmuneTurns = 8;
	/** 传：商路另一头每回合（轻 · 重）、从疫城出发在地图上的人每回合、染病的人进城、战斗区域里同区域的人 */
	float RouteSpread = 0.1f;
	float RouteSpreadHeavy = 0.2f;
	float TravelerInfect = 0.05f;
	float TravelerSpread = 0.2f;
	float BattleSpread = 0.05f;
	/** 医馆（防疫）：上限掉的乘它 */
	float WardCapShare = 0.5f;
	/** 闭城：城里的人愤怒 + */
	float QuarantineAnger = 10.0f;
	/** 赈济估多少：毁的改良每件按修理费 × 它折金，掉的存粮每点折金，旱灾每格每回合折金 */
	float ReliefRepairGold = 1.0f;
	float ReliefFoodGold = 1.0f;
	float ReliefDroughtGold = 2.0f;
	/** 规则兜底的王拨款、减免：国库至少留这么多 */
	float ReliefReserve = 50.0f;
};

namespace XWDisasters
{
	XWCORE_API const FDisasterDef* FindDef(EDisasterKind Kind);
	XWCORE_API const FCityDisaster* Find(const FXWWorld& World, FCityHandle City);

	/** 这座城现在：瘟疫几档（0 / 1 / 2）、旱着没有、闭着没有 */
	XWCORE_API int32 GetPlagueLevel(const FXWWorld& World, FCityHandle City);
	XWCORE_API bool IsDrought(const FXWWorld& World, FCityHandle City);
	XWCORE_API bool IsQuarantined(const FXWWorld& World, FCityHandle City);
	XWCORE_API bool IsInfected(const FXWWorld& World, FPersonHandle Person);
	/** 这座城会不会遇到（地形、人口条件） */
	XWCORE_API bool IsEligible(const FXWWorld& World, FCityHandle City, EDisasterKind Kind);
	/** 他的神性上限现在乘多少（效果「神性上限」`DivinityCapPct`，1 = 没受影响） */
	XWCORE_API float GetDivinityCapFactor(const FXWWorld& World, FPersonHandle Person);
	/** 编年史「天灾」的 Count 拆回种类与档（奏章听编年史用）：0 洪水 · 1 旱灾 · 2 轻疫 · 3 重疫 */
	XWCORE_API EDisasterKind KindOfChronicle(int32 Count, int32& OutLevel);

	/** 回合 ② 全体结算：到期的结束、瘟疫传、判新的（降上限走效果「神性上限」，战斗的血量上限读它：`XWCombat::GetStatsIn`） */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 这座城遭一次（掷中了，或场景、开发命令指定）；Level 只给瘟疫（1 轻 · 2 重，0 = 按表掷）。返回成没成（已经在闹、免疫、不符合条件不成） */
	XWCORE_API bool Strike(FXWWorld& World, FCityHandle City, EDisasterKind Kind, int32 Level = 0);
	/** 他染上瘟疫（在路上的人） */
	XWCORE_API void Infect(FXWWorld& World, FPersonHandle Person);

	/** 闭城 / 开城（敕令） */
	XWCORE_API void SetQuarantine(FXWWorld& World, FCityHandle City, bool bClosed);
}
