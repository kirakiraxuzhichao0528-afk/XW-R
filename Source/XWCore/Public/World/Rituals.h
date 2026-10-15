// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/ResourceTypes.h"   // FGroundLoot（解耦 J8 搬去资源）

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
enum class ERitualVictim : uint8 { DownedEnemy = 0, DownedRogue, DownedMonster, DownedUnaffiliated, OwnPerson, Appeasement, Equipment, Num };

/** 仪式完成时给什么 */
enum class ERitualReward : uint8 { Treasury = 0, Prayer, Num };

XWCORE_API const TCHAR* GetRitualVictimName(ERitualVictim Kind);
XWCORE_API const TCHAR* GetRitualVictimId(ERitualVictim Kind);   // 英文 Id（日语版 T-1a）
XWCORE_API const TCHAR* GetRitualRewardName(ERitualReward Kind);
XWCORE_API const TCHAR* GetRitualRewardId(ERitualReward Kind);   // 英文 Id（日语版 T-1a）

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
	/** 回报系数（D-3a）：血饲乘进国库那份、祈愿乘持续回合、供奉乘国库神性（= 凝固理性 × 这个）；每附带一份奇珍再加 `Ritual.LuxuryBonus` */
	float RewardCoefficient = 1.0f;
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
	/** 供奉的物品（D-3a；有它就没有 Victim） */
	FItemHandle Item;
	/** 在城里主持（D-3a：供奉、或献同一座城里的本国的人）；空 = 在地图上 */
	FCityHandle InCity;
	/** 附带的奇珍（开始时已从库存扣掉，D-3a） */
	TArray<FName> Luxuries;

	friend FArchive& operator<<(FArchive& Ar, FRitualRun& R)
	{
		Ar << R.Ritual << R.Host << R.Victim << R.Civ << R.HostTile << R.VictimTile << R.HostEngagedAtStart
			<< R.StartTurn << R.TurnsDone << R.TurnsTotal << R.PerTurn << R.VictimDivinity << R.TargetCity << R.Choice
			<< R.Item << R.InCity << R.Luxuries;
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
	/** 附带奇珍（D-3a）：每份回报系数 + 这个；一次最多几份（不能同种） */
	float LuxuryBonus = 0.5f;
	int32 LuxuryMaxPieces = 3;
};

/** 祈愿的三种城市加成 */
enum class EPrayerKind : uint8 { Yield = 0, Growth, Serenity, Num };
XWCORE_API const TCHAR* GetPrayerKindName(EPrayerKind Kind);

/** 一场献祭完成时的情形（祭品死去之前记下；献祭完成时发给听的系统，神谕拿来对照；解耦 J8 从神谕搬来） */
struct FRitualOffering
{
	FCivilizationHandle Civ;
	FName Ritual;
	ERitualVictim Kind = ERitualVictim::Num;
	bool bNestMother = false;
	/** 祭品信的神（人才有） */
	FGodHandle VictimGod;
};

namespace XWRituals
{
	XWCORE_API const TArray<FRitualDef>& GetAll();
	XWCORE_API const FRitualDef* Find(FName Id);

	/** 这个人能当哪一类祭品（对主持者的文明而言）；不能当返回 Num */
	XWCORE_API ERitualVictim ClassifyVictim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Victim);

	/** 祭品的神性：怪物按物种的血量上限，人按神性上限 */
	XWCORE_API float GetVictimDivinity(const FXWWorld& World, FPersonHandle Victim);

	/** 指令「献祭」的检查与执行（`Target` = 祭品，`Id` = 仪式；祈愿另要 `TargetCity` 本国的城、`Slot` 加成种类） */
	XWCORE_API FCommandResult CheckStart(const FXWWorld& World, FPersonHandle Host, const FXWCommand& C);
	XWCORE_API FCommandResult Start(FXWWorld& World, FPersonHandle Host, const FXWCommand& C);

	/** 物品能当哪种供品（安抚物 / 装备；别的返回 Num，D-3a） */
	XWCORE_API ERitualVictim ClassifyItem(const FXWWorld& World, FItemHandle Item);
	/** 这件东西正被供奉 */
	XWCORE_API bool IsItemOffered(const FXWWorld& World, FItemHandle Item);

	/** 这座城现在的祈愿加成（没有返回 Num） */
	XWCORE_API EPrayerKind GetPrayer(const FXWWorld& World, FCityHandle City);

	/** 这个人正被献祭（倒下满回合不死） */
	XWCORE_API bool IsVictim(const FXWWorld& World, FPersonHandle Person);
	/** 正被这个文明献祭（规则不去处决自己人的祭品，D-2c） */
	XWCORE_API bool IsVictimOfCiv(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ);
	/** 正在主持一场仪式（规则不动他，D-2c） */
	XWCORE_API bool IsHost(const FXWWorld& World, FPersonHandle Person);

	/** 献祭归哪座城管（D-2c / D-3a）：主持者在本国的城里就是那座城；在地图上看出发城，还是本国的城就是它，否则空（归王） */
	XWCORE_API FCityHandle GetDeciderCity(const FXWWorld& World, FPersonHandle Host);
	/** 献祭由谁下令（D-2c）：出发城在城里的城主；城主空缺、出城或没有本国出发城时是王 */
	XWCORE_API FPersonHandle GetOrderer(const FXWWorld& World, FPersonHandle Host);
	/** 这条献祭令要几回合、每回合多少国库神性（祭品按神性上限，供品按凝固理性） */
	XWCORE_API bool EstimateCost(const FXWWorld& World, const FXWCommand& C, int32& OutTurns, float& OutPerTurn);
	/**
	 * 一个下令范围里的献祭候选（未检查，D-2c / D-3a）：本文明站在地图上、出发城 = Decider（空 = 王管的那些人）的人，
	 * 同一格或挨着倒下的人或怪物，每种已解锁的仪式一条；祈愿给离主持者最近的本国城，三种加成各一条。
	 * Decider 是城时再列城里的：一个主持者（市民里第一个有信仰、站着、没在主持的），库里的安抚物 / 装备（同种同品级只列一件）供奉，
	 * 和神性上限最低的 `InCityOwnVictims` 个本国市民。不带奇珍
	 */
	XWCORE_API void GatherCandidates(const FXWWorld& World, FCivilizationHandle Civ, FCityHandle Decider, FPersonHandle Issuer, TArray<FXWCommand>& Out);

	/** 回合结算：每场仪式查作废、扣国库、满回合完成 */
	XWCORE_API void Tick(FXWWorld& World);

	/** 地上的资源堆：有文明的人站上去就收进本文明库存（和物品拾取同一个时机）。堆资源本身是 `XWResources::AddGroundLoot`（解耦 J8） */
	XWCORE_API void TickGroundLoot(FXWWorld& World);

	/**
	 * 献祭完成（解耦 J8）：祭品死去（或供品销毁）之后当场同步叫，按登记顺序。神谕在 `Oracles.cpp` 用
	 * `FXWRitualListenerRegistrar` 登记来听，献祭不回头调神谕
	 */
	using FRitualListener = void (*)(FXWWorld& World, const FRitualOffering& Offering);
	XWCORE_API void AddListener(FRitualListener Listener);
}

/** 在 .cpp 里用：`static FXWRitualListenerRegistrar GListen(&OnRitual);` */
struct XWCORE_API FXWRitualListenerRegistrar
{
	explicit FXWRitualListenerRegistrar(XWRituals::FRitualListener Listener) { XWRituals::AddListener(Listener); }
};
