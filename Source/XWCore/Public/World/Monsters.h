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
}
