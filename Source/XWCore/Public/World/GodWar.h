// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 神战（2.0 落地 B9-5；系统卡 YOG.OuterGods，世界构造第十三节第 4 条）：在地上的外神（含降临的旧日）由一支编队飞上星空那一层打。
 * 星空层就是地图南边的隐藏带子（B8c / B2-7 神迹战那一套）：挑一片空战场，神在正中现身成一只星空单位（`Monsters.csv` Habitat Star），
 * 编队搬进去自动打，按一年几轮（`Combat.BattleRoundsPerYear`）；单位倒了 = 打死，神陨落；打满 `StarBattle.FightYearsMax` 年或编队全倒 = 没打下。
 * 编队只能是会飞的（天使起）；主角禁制解开后也能上。别国照规则兜底自己组队（汇总第 36 条）。
 */

/** 一场神战（存档一段 `GodWars`） */
struct FGodWar
{
	FGodHandle God;
	FCivilizationHandle Civ;
	/** 带子里那一片战场的中心 */
	int32 Arena = INDEX_NONE;
	/** 神在星空层的那只单位 */
	FPersonHandle Unit;
	TArray<FPersonHandle> Team;
	int32 Since = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FGodWar& W)
	{
		Ar << W.God;
		Ar << W.Civ;
		Ar << W.Arena;
		Ar << W.Unit;
		Ar << W.Team;
		Ar << W.Since;
		return Ar;
	}
};

struct FGodWars
{
	TArray<FGodWar> Active;
	friend FArchive& operator<<(FArchive& Ar, FGodWars& S) { Ar << S.Active; return Ar; }
};

/** 参数（`Params.csv` 的 StarBattle 段） */
struct FStarBattleParams
{
	/** 一支编队最多几人 */
	int32 MaxTeam = 6;
	/** 打满几年没打下就撤回地上 */
	int32 FightYearsMax = 2;
	/** 规则兜底：神落在离本国城几格以内的国才派 */
	int32 AIJoinRadius = 12;
	/** 规则兜底：编队的血（神性）合计到神那只单位的血 × 这个数才上去 */
	float AIPowerRatio = 1.2f;
	/** 打完放回神落地那一格几格以内 */
	int32 ReturnRadius = 3;
};

enum class EGodWarResult : uint8
{
	Ok = 0,
	NoGod,        // 没有这位神，或它不在地上
	Busy,         // 已经有一支编队在打它
	NoTeam,       // 编队是空的
	TooMany,      // 超过 `StarBattle.MaxTeam`
	BadMember,    // 有人不是这一国的、不在了或倒着
	CannotFly,    // 有人不会飞（天使以下）
	Sealed,       // 主角的禁制还没解开
	NoArena,      // 带子里没有空的战场

	Num
};

XWCORE_API const TCHAR* GetGodWarResultId(EGodWarResult Result);

namespace XWGodWar
{
	/** 神在星空层是哪一行怪物：外层外的外神读 `OuterGodsBeyond.csv` 的 Unit，降临的旧日一律 `Monster.OldOne` */
	XWCORE_API FName GetUnitOf(const FXWWorld& World, FGodHandle God);

	/** 落在这一格的、在地上的神（指令用格子指神）；没有返回空 */
	XWCORE_API FGodHandle FindGodAt(const FXWWorld& World, int32 Tile);

	XWCORE_API EGodWarResult Check(const FXWWorld& World, FCivilizationHandle Civ, FGodHandle God, const TArray<FPersonHandle>& Team);

	/** 开打：挑一片空战场、神现身、编队飞上去（城里的先出城） */
	XWCORE_API EGodWarResult Start(FXWWorld& World, FCivilizationHandle Civ, FGodHandle God, const TArray<FPersonHandle>& Team);

	/** 每回合：结算每一场（打死 → 神陨落、编年史；没打下 → 撤回）；别国照规则兜底组队 */
	XWCORE_API void TickYear(FXWWorld& World);
}
