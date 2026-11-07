// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

struct FPerson;
struct FAppearance;

class FXWWorld;

/**
 * ============================================================================
 * 亚当（2.0 落地 B1-7 ~ B1-9、B1-12，卡 `DevDocs/2-Systems/GODS/开局与建国.md`「亚当」）
 * ============================================================================
 *
 * 黑山羊途径（`Path.Shub`，表里不生成神）的准神，人类都是他生的。开局囚在理性之树投影正中那一格（树根，B2 做成浮空地块），
 * 两位看护者（黑山羊途径的天使，无文明、不走动）守在囚笼边。在囚时：
 *   - 把万子同感、血脉牵引借给主角用（`XWYogAbilities`，花主角个人账的神性）；
 *   - 每年往主角个人账透一点神性；
 *   - 主角神性掉到 0（要倒下）时把自己的神性灌给他，救一次（有冷却）。
 * 这些往来都藏进奈亚的「藏了什么」（`XWNyarlathotep`），犹格的神谕与不满不读。
 * 救出以后（B2 打赢看护者回调 `Free`）：移动力恢复、入籍那个文明，是自由行动的臣子，不再借权能、不再透神性。
 * ============================================================================
 */

/** 参数（`Params.csv` 的 Adam 段；2.0 落地 B1-8，占位） */
struct FAdamParams
{
	/** 在囚时每年透进主角个人账的神性 */
	float LeakDivinity = 20.0f;
	/** 主角神性掉到 0 时，亚当灌回主角神性上限的几成（从亚当自己的神性里出） */
	float RescueShare = 0.5f;
	/** 救过一次以后过几年才能再救 */
	int32 RescueCooldown = 10;
	/** 看护者几位 */
	int32 GuardianCount = 2;
	/** 亚当生的人（始祖、按粮食生进城的人）多大 */
	int32 BornMinAge = 18;
	int32 BornMaxAge = 24;
	/** 按粮食生进城的人对王信任、忠诚 +（B1-12，占位） */
	float BornTrust = 10.0f;
	float BornLoyalty = 10.0f;
};

/** 亚当的状态（存档一段 `AdamState`） */
struct FWorldAdam
{
	/** 救出来了（B1-9） */
	bool bFreed = false;
	int32 FreedTurn = INDEX_NONE;
	/** 还在按粮食生人（全世界第一个孩子出生那年关，B1-12） */
	bool bBearing = true;
	/** 看护者 */
	TArray<FPersonHandle> Guardians;
	/** 救主角：从哪一回合起能再救 */
	int32 RescueReadyTurn = 0;
	/** 按粮食生进城的人数（随机生的男女轮流读它） */
	int32 Births = 0;

	friend FArchive& operator<<(FArchive& Ar, FWorldAdam& S)
	{
		Ar << S.bFreed << S.FreedTurn << S.bBearing << S.Guardians << S.RescueReadyTurn << S.Births;
		return Ar;
	}
};

namespace XWAdam
{
	/** 理性之树投影正中那一格（地图生成的树根中心 `TreeCenterTile`；没有就取地图正中最近的陆地）。B2 的浮空地块读同一格 */
	XWCORE_API int32 FindTreeRootTile(const FXWWorld& World);

	/** 亚当造好以后：两位看护者守在囚笼边（真开局与场景都走这里） */
	XWCORE_API void SeedGuardians(FXWWorld& World);

	/** 亚当活着、还在囚 */
	XWCORE_API bool IsCaged(const FXWWorld& World);
	XWCORE_API bool IsFreed(const FXWWorld& World);
	XWCORE_API bool IsGuardian(const FXWWorld& World, FPersonHandle Person);
	/** 不重算移动力的人：在囚的亚当、看护者（每回合开头 `OnTurnBegin` 读） */
	XWCORE_API bool IsImmobile(const FXWWorld& World, FPersonHandle Person);

	/** 主角要倒下了：亚当在囚、冷却好了，就把自己的神性灌给他。@return 救下了 */
	XWCORE_API bool TryRescueHero(FXWWorld& World, FPersonHandle Victim);

	/** 救出亚当（B2 打赢看护者回调这里）：入籍这个文明、移动力恢复，记进奈亚藏的事。@return 这一次真的救出来了 */
	XWCORE_API bool Free(FXWWorld& World, FCivilizationHandle Civ);

	/** 城里粮食攒够、又没有能生的夫妻：亚当还在生就生一个人给这座城（B1-12）。出生池先用，用完随机、男女轮流；无信仰。@return 生了 */
	XWCORE_API bool BearForCity(FXWWorld& World, FPerson& OutPerson, bool& bOutFromPool, FAppearance& OutAppearance);
	/** 亚当生的人进了城以后：记亚当为父、对王信任与忠诚小 + */
	XWCORE_API void OnBornForCity(FXWWorld& World, FPersonHandle Person, FCityHandle City);
	/** 全世界第一个孩子出生（城里夫妻生的）：亚当停下 */
	XWCORE_API void OnFirstChild(FXWWorld& World, FPersonHandle Child);

	/** 每年：在囚就往主角个人账透神性 */
	XWCORE_API void TickYear(FXWWorld& World);
}
