// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FCommandResult;
struct FXWCommand;

/**
 * 献祭仪式（玩家介入 D-2，2026-10-10 用户定，设计见 `docs/基地/3-计划/玩法流程.md` 第 14 章「献祭」）。
 *
 * 本文明有信仰的人主持，站在祭品格上或挨着；每回合从国库扣神性，满回合完成；主持者移动 / 出手 / 进入战斗 / 倒下、
 * 祭品被救走或被处决、国库付不起，仪式作废，已花的不退；仪式期间祭品不会因倒下满回合而死。
 * 「祭品的神性」按它的神性上限算（倒下的人身上神性是 0）：回合 = 1 + ⌈上限 ÷ TurnsPerDivinity⌉，
 * 每回合扣国库 上限 × CostPerDivinity × 系数。响动等 F-1 统一设计，现在不产生。
 * 仪式表 `Content/XW/Data/Rituals.csv`；数值在 `Params.csv` 的 Ritual 段。
 */

/** 祭品是哪一类 */
enum class ERitualVictim : uint8 { DownedEnemy = 0, DownedRogue, DownedMonster, DownedUnaffiliated, OwnPerson, Num };

/** 仪式完成时给什么 */
enum class ERitualReward : uint8 { Treasury = 0, Prayer, Num };

XWCORE_API const TCHAR* GetRitualVictimName(ERitualVictim Kind);
XWCORE_API const TCHAR* GetRitualRewardName(ERitualReward Kind);

/** 仪式表的一行 */
struct FRitualDef
{
	FName Id;
	FString Name;
	/** 研究完哪个节点才能用 */
	FName Unlock;
	/** 每回合花费的系数（1.0 ~ 1.5） */
	float Coefficient = 1.0f;
	TArray<ERitualVictim> Victims;
	/** 祭品神性给神的比例，其余进本国国库（血饲 0.3） */
	float GodDivinityShare = 1.0f;
	ERitualReward Reward = ERitualReward::Treasury;
};

/** 正在进行的一场仪式（进存档） */
struct FRitualRun
{
	FName Ritual;
	FPersonHandle Host;
	FPersonHandle Victim;
	FCivilizationHandle Civ;
	int32 HostTile = INDEX_NONE;
	int32 VictimTile = INDEX_NONE;
	/** 开始时主持者最后一次交手的回合：之后又交手了 = 进入战斗，作废 */
	int32 HostEngagedAtStart = INDEX_NONE;
	int32 StartTurn = 0;
	int32 TurnsDone = 0;
	int32 TurnsTotal = 1;
	float PerTurn = 0.0f;
	/** 祭品的神性（按上限算，开始时定下） */
	float VictimDivinity = 0.0f;
	/** 祈愿：给哪座城、哪种加成（0 产出 · 1 增长 · 2 安宁；D-2b） */
	FCityHandle TargetCity;
	int32 Choice = 0;

	friend FArchive& operator<<(FArchive& Ar, FRitualRun& R)
	{
		Ar << R.Ritual << R.Host << R.Victim << R.Civ << R.HostTile << R.VictimTile << R.HostEngagedAtStart
			<< R.StartTurn << R.TurnsDone << R.TurnsTotal << R.PerTurn << R.VictimDivinity << R.TargetCity << R.Choice;
		return Ar;
	}
};

/** 地上的一堆资源（没有文明的击杀者、或怪物倒下满回合自己死时掉的；谁先站上去归谁，D-2a） */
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

/** 献祭的可调参数（`Params.csv` 的 Ritual 段） */
struct FRitualParams
{
	/** 回合 = 1 + ⌈祭品神性 ÷ 这个⌉ */
	float TurnsPerDivinity = 100.0f;
	/** 每回合扣国库 = 祭品神性 × 这个 × 系数 */
	float CostPerDivinity = 0.1f;
	/** 祈愿（D-2b）：持续 PrayerBaseTurns + ⌈祭品神性 ÷ PrayerTurnsPerDivinity⌉ 回合；三种加成的大小 */
	float PrayerBaseTurns = 10.0f;
	float PrayerTurnsPerDivinity = 100.0f;
	float PrayerYieldPercent = 20.0f;
	float PrayerGrowthPercent = 30.0f;
	float PrayerSerenity = 3.0f;
};

/** 祈愿的三种城市加成 */
enum class EPrayerKind : uint8 { Yield = 0, Growth, Serenity, Num };
XWCORE_API const TCHAR* GetPrayerKindName(EPrayerKind Kind);

namespace XWRituals
{
	XWCORE_API const TArray<FRitualDef>& GetAll();
	XWCORE_API const FRitualDef* Find(FName Id);

	/** 这个人能当哪一类祭品（对主持者的文明而言）；不能当返回 Num */
	XWCORE_API ERitualVictim ClassifyVictim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Victim);

	/** 祭品的神性：怪物按物种的血量上限，人按神性上限 */
	XWCORE_API float GetVictimDivinity(const FXWWorld& World, FPersonHandle Victim);

	/** 指令「献祭」的检查与执行（`Target` = 祭品，`Id` = 仪式；祈愿另要 `TargetCity` 本国的城、`Slot` 加成种类） */
	XWCORE_API FCommandResult CheckStart(const FXWWorld& World, FPersonHandle Host, FPersonHandle Victim, FName Ritual, FCityHandle TargetCity = FCityHandle(), int32 Choice = 0);
	XWCORE_API FCommandResult Start(FXWWorld& World, FPersonHandle Host, FPersonHandle Victim, FName Ritual, FCityHandle TargetCity = FCityHandle(), int32 Choice = 0);

	/** 这座城现在的祈愿加成（没有返回 Num） */
	XWCORE_API EPrayerKind GetPrayer(const FXWWorld& World, FCityHandle City);

	/** 这个人正被献祭（倒下满回合不死） */
	XWCORE_API bool IsVictim(const FXWWorld& World, FPersonHandle Person);
	/** 正被这个文明献祭（规则不去处决自己人的祭品，D-2c） */
	XWCORE_API bool IsVictimOfCiv(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ);
	/** 正在主持一场仪式（规则不动他，D-2c） */
	XWCORE_API bool IsHost(const FXWWorld& World, FPersonHandle Person);

	/** 主持者的出发城还是本国的城就是它，否则空（D-2c） */
	XWCORE_API FCityHandle GetDeciderCity(const FXWWorld& World, FPersonHandle Host);
	/** 献祭由谁下令（D-2c）：出发城在城里的城主；城主空缺、出城或没有本国出发城时是王 */
	XWCORE_API FPersonHandle GetOrderer(const FXWWorld& World, FPersonHandle Host);
	/** 献这个祭品要几回合、每回合多少国库神性 */
	XWCORE_API bool EstimateCost(const FXWWorld& World, FPersonHandle Victim, FName Ritual, int32& OutTurns, float& OutPerTurn);
	/**
	 * 一个下令范围里的献祭候选（未检查，D-2c）：本文明站在地图上、出发城 = Decider（空 = 王管的那些人）的人，
	 * 同一格或挨着倒下的人或怪物（不含本国的人：AI 不献自己人），每种已解锁的仪式一条；祈愿给离主持者最近的本国城，三种加成各一条
	 */
	XWCORE_API void GatherCandidates(const FXWWorld& World, FCivilizationHandle Civ, FCityHandle Decider, FPersonHandle Issuer, TArray<FXWCommand>& Out);

	/** 回合结算：每场仪式查作废、扣国库、满回合完成 */
	XWCORE_API void Tick(FXWWorld& World);

	/** 地上的资源堆：有文明的人站上去就收进本文明库存（和物品拾取同一个时机） */
	XWCORE_API void AddGroundLoot(FXWWorld& World, int32 Tile, FName Resource, int32 Count);
	XWCORE_API void TickGroundLoot(FXWWorld& World);
}
