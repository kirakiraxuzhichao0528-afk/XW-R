// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/SignatureSkills.h"

class FXWWorld;

/**
 * 中立怪物（数据在 `Content/XW/Data/Monsters.csv`）。
 *
 * 怪物就是 `FPerson`（`MonsterSpecies` 非空）：不属于任何文明、理性容量 0（不进守恒账）、
 * 血 = 神性，上限按物种表（`FPerson::MonsterMaxBlood`）。同一套攻击、出手队列、术式与伤害公式；
 * 怪物之间不敌对，和其他所有人敌对。信神、流浪、开国、呓语、晋升、建改良、穿装备都不算它。
 *
 * 死亡：和人一样，血打空先倒下；被处决（`XWCombat::Execute`）或倒下满 `Combat.DownedDeathTurns` 回合
 * 才死（`Slay`）、神性消散。掉落按档（`MonsterDrops.csv`）：击杀者有文明进他文明的库存，
 * 没有文明或没有击杀者（倒下到期）就留在那一格，谁先站上去归谁。怪物不能被俘获。
 */

/** 出没地形（刷巢穴时用） */
enum class EMonsterHabitat : uint8 { Woods = 0, Plains, Hills, Anywhere, Guardian, Star, Num };   // 林沼 · 原野 · 丘陵 · 各处 · 守卫（只在探索点旁刷）· 星空（神战里神现身的单位，只在星空层生）

XWCORE_API const TCHAR* GetMonsterHabitatName(EMonsterHabitat Habitat);
XWCORE_API const TCHAR* GetMonsterHabitatId(EMonsterHabitat Habitat);   // 英文 Id

/** 一种怪物（CSV 一行） */
struct FMonsterDef
{
	FName Id;
	FString Name;

	/** 档 1~4（4 档是主教级的对手，只当探索点的守卫） */
	int32 Tier = 1;

	/** 攻击距离（格） */
	int32 Range = 1;

	/** 力 / 耐 / 智 / 敏，按 `EAttribute` 顺序 */
	float Attributes[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

	/** 血 = 神性上限 */
	float Blood = 0.0f;

	/** 战法：中立构筑池的术式 Id，装进凡人槽 1 */
	FName Skill;

	/** 掉哪一套的奇珍：改良 Id */
	FName LuxurySet;

	EMonsterHabitat Habitat = EMonsterHabitat::Anywhere;
};

/**
 * 巢穴参数（`Params.csv` 的 Monster 段，全是占位）。照文明6 蛮族哨站：
 * civilopedia 写明的是「只刷在所有文明都看不见的格、先放斥候、斥候发现文明回去报信后放袭击部队、清掉给金币」，
 * 间隔、上限、金币数额词条没写。
 */
struct FMonsterParams
{
	/** 开局放几个巢穴 */
	int32 InitialNests;
	/** 之后每几年补一个（一回合一年） */
	int32 NestInterval;
	/** 全图最多几个 */
	int32 MaxNests;
	/** 离任何城至少几格 */
	int32 NestMinCityDistance;
	/** 离地图上任何人（不算怪物）至少几格（避开游荡的开国者） */
	int32 NestMinPersonDistance;
	/** 第几年放开局那批（推迟到文明出现之后再放） */
	int32 FirstNestTurn;
	/** 两个巢穴之间至少几格 */
	int32 NestMinSpacing;
	/** 每个巢穴在场的怪最多几只（斥候算、巢母不算） */
	int32 NestMaxMembers;
	/** 转入袭击后每几回合放一只；斥候死了也按这个间隔补 */
	int32 RaidSpawnInterval;
	/** 清巢给击杀者文明多少金币 */
	float ClearGold;
	/** 清巢时巢母的掉落乘几 */
	int32 ClearDropMultiplier;
	/** 斥候几格内看见城就回巢 */
	int32 ScoutSight;
	/** 斥候在巢穴几格内游荡 */
	int32 ScoutWanderRadius;
	/** 「附近有马」= 几格内有马资源（原野巢） */
	int32 HorseRadius;
	// 巢穴刷怪掷档的权重按这局过了多少年（`NestTiers.csv`）
	/** 巢母的物种 Id */
	FName MotherSpecies;
};

/** 一个巢穴（进存档） */
struct FMonsterNest
{
	int32 Tile = INDEX_NONE;
	EMonsterHabitat Habitat = EMonsterHabitat::Anywhere;

	/** 斥候报过信了：转入袭击 */
	bool bRaiding = false;

	/** 袭击的目标城（斥候看见的那座） */
	FCityHandle Target;

	/** 斥候看见了城、正在回巢 */
	bool bScoutReturning = false;
	FCityHandle SeenCity;

	FPersonHandle Mother;
	FPersonHandle Scout;
	TArray<FPersonHandle> Raiders;

	/** 上一次放怪（斥候或袭击者）的回合 */
	int32 LastSpawnTurn = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FMonsterNest& N)
	{
		Ar << N.Tile;
		uint8 HabitatRaw = static_cast<uint8>(N.Habitat);
		Ar << HabitatRaw;
		if (Ar.IsLoading()) { N.Habitat = static_cast<EMonsterHabitat>(HabitatRaw); }
		Ar << N.bRaiding << N.Target << N.bScoutReturning << N.SeenCity << N.Mother << N.Scout << N.Raiders << N.LastSpawnTurn;
		return Ar;
	}
};

/** 按档掉落（`MonsterDrops.csv` 一行） */
struct FMonsterDropDef
{
	int32 Tier = 1;
	int32 LuxuryCount = 0;
	float LuxuryChance = 0.0f;     // 0~1
	int32 StrategicCount = 0;
	float StrategicChance = 0.0f;  // 0~1
};

namespace XWMonsters
{
	XWCORE_API const TArray<FMonsterDef>& GetAll();

	/** 按 Id 找（不认中文名）；查不到返回 nullptr */
	XWCORE_API const FMonsterDef* Find(FName Id);

	/** 这个人是怪物的话，他的物种；否则 nullptr */
	XWCORE_API const FMonsterDef* FindFor(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 在某一格生一只怪物：无文明、理性 0、血满、战法装进槽 1，名字「物种名·编号」（不带空格，命令行能直接写）。
	 * 格站不上去（不能站人、被占、市中心）返回空句柄。
	 */
	XWCORE_API FPersonHandle Spawn(FXWWorld& World, FName Species, int32 Tile);

	/**
	 * 每回合：怪物原地休整：脱战（`Combat.DisengageTurns` 回合没交手）后
	 * 每回合回血上限的 `Combat.MonsterRecoverPercent`%。倒下的不回。
	 * @return 回了血的怪物数
	 */
	XWCORE_API int32 TickRecovery(FXWWorld& World);

	/** 这一档的掉落；表里没有返回 nullptr */
	XWCORE_API const FMonsterDropDef* FindDrop(int32 Tier);

	/**
	 * 怪物死了：按档掷掉落，击杀者有文明进他文明的库存，否则留在那一格；巢母死了清巢；然后移除，神性消散。
	 * @return 一句说明（「腐鬃狼·12 死了｜「某文明」拿到 麝香 1」），也记进 `FXWWorld::MonsterDeathNotes`
	 */
	XWCORE_API FString Slay(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer);

	/**
	 * 怪物自动行动：射程内有敌人或敌方城（城防没空）就打最近的；没有就朝
	 * `Combat.MonsterChaseRadius` 格内最近的目标走过去再打；这回合没打到人，站在完好的改良上就破坏它，
	 * 否则朝半径内最近的完好改良走过去、到了就破坏。人和城按距离一起排，不分先后。
	 * @return 做了什么（打了、走了或破坏了）
	 */
	XWCORE_API bool Act(FXWWorld& World, FPersonHandle Monster);


	// --- 巢穴---

	/** 这一格的出没地形：森林 / 雨林 / 沼泽 → 林沼；丘陵 → 丘陵；平原 / 草原且 `HorseRadius` 格内有马 → 原野；其余 → 各处 */
	XWCORE_API EMonsterHabitat GetHabitatAt(const FXWWorld& World, int32 Tile);

	/** 按出没地形掷一种怪（掷档 → 这档里能刷的随机一种；这档没有就降一档）；bScout = 只要一档；MaxTier = 最高掷到几档 */
	XWCORE_API FName PickSpecies(FXWWorld& World, EMonsterHabitat Habitat, bool bScout, int32 MaxTier = 3);

	/** 在一格直接建巢穴（不查看不看得见、离城多远）：巢母站上去、旁边放一只斥候。失败返回 INDEX_NONE，成功返回巢穴下标 */
	XWCORE_API int32 CreateNest(FXWWorld& World, int32 Tile);

	/** 按规则刷 Count 个巢穴：所有文明都看不见的陆地格、离城 ≥ `NestMinCityDistance`、离别的巢 ≥ `NestMinSpacing`。@return 刷了几个 */
	XWCORE_API int32 SpawnNests(FXWWorld& World, int32 Count);


	/** 这只怪属于哪个巢穴（下标）；不属于返回 INDEX_NONE */
	XWCORE_API int32 FindNestOf(const FXWWorld& World, FPersonHandle Monster);

	/** 每回合（结算里）：清掉死了的成员、开局 / 定期刷巢穴、补斥候、袭击中的巢穴按间隔放怪 */
	XWCORE_API void TickNests(FXWWorld& World);

	/** 别的系统登记「这只怪不走动、只打射程内」（探索点的守卫）：怪物不回头调它们 */
	using FStationaryCheck = bool (*)(const FXWWorld& World, FPersonHandle Monster);
	XWCORE_API void AddStationaryCheck(FStationaryCheck Check);

	/** 怪物打空先倒下、不在这里死：只清空 `FXWWorld::PendingMonsterDeaths`，总是返回 0 */
	XWCORE_API int32 ResolveDeaths(FXWWorld& World);
}

/** 在 .cpp 里用：`static FXWMonsterStationaryRegistrar GReg(&Check);` */
struct XWCORE_API FXWMonsterStationaryRegistrar
{
	explicit FXWMonsterStationaryRegistrar(XWMonsters::FStationaryCheck Check) { XWMonsters::AddStationaryCheck(Check); }
};
