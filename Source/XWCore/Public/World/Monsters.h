// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/SignatureSkills.h"

class FXWWorld;

/**
 * 中立怪物（ER-6-11d d4，规格 07「中立怪物」，数据在 `Content/XW/Data/Monsters.csv`）。
 *
 * 怪物就是 `FPerson`（`MonsterSpecies` 非空）：不属于任何文明、理性容量 0（不进守恒账）、
 * 血 = 神性，上限按物种表（`FPerson::MonsterMaxBlood`）。同一套攻击、出手队列、术式与伤害公式；
 * 怪物之间不敌对，和其他所有人敌对。信神、流浪、开国、呓语、晋升、建改良、穿装备都不算它。
 *
 * 死亡（d4-b）：没有倒下，血打空当场死、神性消散。挨打时先记下（`FXWWorld::PendingMonsterDeaths`），
 * 这一下出手收尾时（`XWCombat::FlushHits`）统一处理，免得出手途中人没了；掉落按档（`MonsterDrops.csv`）
 * 进击杀者文明的库存，击杀者没文明不掉。
 */

/** 出没地形（d4-d 刷巢穴时用） */
enum class EMonsterHabitat : uint8 { Woods = 0, Plains, Hills, Anywhere, Num };   // 林沼 · 原野 · 丘陵 · 各处

XWCORE_API const TCHAR* GetMonsterHabitatName(EMonsterHabitat Habitat);

/** 一种怪物（CSV 一行） */
struct FMonsterDef
{
	FName Id;
	FString Name;

	/** 档 1~3 */
	int32 Tier = 1;

	/** 兵种（天生武器） */
	ESkillWeapon Weapon = ESkillWeapon::Melee;

	/** 攻击距离（格） */
	int32 Range = 1;

	/** 力 / 耐 / 智 / 敏，按 `EAttribute` 顺序 */
	float Attributes[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

	/** 血 = 神性上限 */
	float Blood = 0.0f;

	/** 战法：中立构筑池的术式 Id，装进凡人槽 1 */
	FName Skill;

	/** 掉哪一套的奇珍：改良 Id（d4-b） */
	FName LuxurySet;

	EMonsterHabitat Habitat = EMonsterHabitat::Anywhere;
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

	/** 按 Id 或中文名找；查不到返回 nullptr */
	XWCORE_API const FMonsterDef* Find(FName IdOrName);

	/** 这个人是怪物的话，他的物种；否则 nullptr */
	XWCORE_API const FMonsterDef* FindFor(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 在某一格生一只怪物：无文明、理性 0、血满、战法装进槽 1，名字「物种名·编号」（不带空格，命令行能直接写）。
	 * 格站不上去（不能站人、被占、市中心）返回空句柄。
	 */
	XWCORE_API FPersonHandle Spawn(FXWWorld& World, FName Species, int32 Tile);

	/**
	 * 每回合：怪物原地休整（用户 2026-09-30 定）——脱战（`Combat.DisengageTurns` 回合没交手）后
	 * 每回合回血上限的 `Combat.MonsterRecoverPercent`%。倒下的不回。
	 * @return 回了血的怪物数
	 */
	XWCORE_API int32 TickRecovery(FXWWorld& World);

	/** 这一档的掉落；表里没有返回 nullptr */
	XWCORE_API const FMonsterDropDef* FindDrop(int32 Tier);

	/**
	 * 怪物死了（d4-b）：按档掷掉落进击杀者文明的库存（击杀者没文明不掉），然后移除，神性消散。
	 * @return 一句说明（「腐鬃狼·12 死了｜「某文明」拿到 麝香 1」），也记进 `FXWWorld::MonsterDeathNotes`
	 */
	XWCORE_API FString Slay(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer);

	/**
	 * 怪物自动行动（d4-c，同失控者）：射程内有敌人或敌方城（城防没空）就打最近的；没有就朝
	 * `Combat.RogueChaseRadius` 格内最近的目标走过去再打；这回合没打到人，站在完好的改良上就破坏它，
	 * 否则朝半径内最近的完好改良走过去、到了就破坏。人和城按距离一起排，不分先后。
	 * @return 做了什么（打了、走了或破坏了）
	 */
	XWCORE_API bool Act(FXWWorld& World, FPersonHandle Monster);

	/** 把一格的改良标成「已破坏」（产出归零，修一次恢复）。没有改良或已破坏返回 false */
	XWCORE_API bool Pillage(FXWWorld& World, int32 Tile, FPersonHandle By = FPersonHandle());

	/** 处理挨打时记下的死亡（已经不空血的跳过）；再扫一遍没记下却已经打空的怪物（没有击杀者，不掉）。@return 死了几只 */
	XWCORE_API int32 ResolveDeaths(FXWWorld& World);
}
