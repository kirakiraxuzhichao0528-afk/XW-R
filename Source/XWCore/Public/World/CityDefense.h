// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 城防（ER-6-11d d3，规格 07「城市攻防」）。城市自己不是战斗体：攻和守都由城里的一个人代行。
 *
 * 候选：城里的市民，站得起来；城所属文明进入古典以后只算非凡者（远古凡人也算）。
 * 承受守军：候选里有效耐力 + 智力最高；出手守军：有效力量 + 智力最高（相同取先登记的）。
 * 打市中心格就是打承受守军；城里的人挨打一律吃城防减伤（星给；减去攻方的攻城忽视）。
 */
namespace XWCityDefense
{
	/** 这一格是哪座城的市中心；不是返回空句柄 */
	XWCORE_API FCityHandle GetCityAtCenter(const FXWWorld& World, int32 Tile);

	/**
	 * 候选（市民名单序）：城里站着的成年非凡者；一个都没有时，只有「民兵首领」一人 ——
	 * 成年凡人里耐 + 智最高的（在岗守卫优先）。他倒下城就算打空（第一版落地 L2a-3，原「古典起只算非凡者」按时代表）
	 */
	XWCORE_API void GetCandidates(const FXWWorld& World, FCityHandle City, TArray<FPersonHandle>& Out);

	/** 这个人现在是不是这座城的民兵（凡人、城里没有站着的非凡者） */
	XWCORE_API bool IsMilitia(const FXWWorld& World, FCityHandle City, FPersonHandle Person);

	/** 民兵首领受到的伤害减多少（0~1）：城里每多一个站着的成年凡人减 `Combat.MilitiaReductionPerMortal`，最多 `MilitiaReductionMax` */
	XWCORE_API float GetMilitiaReduction(const FXWWorld& World, FCityHandle City);

	/** 承受守军（耐 + 智最高）；城防打空了返回空句柄 */
	XWCORE_API FPersonHandle GetDefender(const FXWWorld& World, FCityHandle City);

	/** 出手守军（力 + 智最高）；没有候选返回空句柄（d3-b 用） */
	XWCORE_API FPersonHandle GetShooter(const FXWWorld& World, FCityHandle City);

	/** 这座城的城防减伤（0~1）：星给的 `WallReduction` 取最高一级；有了它，再加岗位与国策给的 `WallReductionBonus` */
	XWCORE_API float GetWallReduction(const FXWWorld& World, FCityHandle City);

	/** 攻方能忽视多少城防减伤（0~1）：文明解开「攻城」+ 装着的术式的攻城忽视（破垣） */
	XWCORE_API float GetSiegeIgnore(const FXWWorld& World, FPersonHandle Attacker);

	/** 攻方和这座城敌对吗：不同文明、而且在交战；怪物、没文明的人照旧算敌对 */
	XWCORE_API bool IsHostileTo(const FXWWorld& World, FPersonHandle Attacker, FCityHandle City);

	/** 城这回合还能出手吗：城防减伤大于 0、有出手守军、本回合没出过手（d3-b） */
	XWCORE_API bool CanShoot(const FXWWorld& World, FCityHandle City);

	/** 城在交战期间吗：城里有人在交战期内（守军挨过打，或城出过手）（d3-b / d3-c） */
	XWCORE_API bool IsEngaged(const FXWWorld& World, FCityHandle City);

	/**
	 * 被包围了吗（d3-c）：市中心周围一格里**能站人的格**全被和这座城敌对的单位站着；
	 * 周围一格一个能站人的都没有 → 不算包围（用户定：站不了人的格不算在内）
	 */
	XWCORE_API bool IsSurrounded(const FXWWorld& World, FCityHandle City);

	/**
	 * 城换主（占城与倒戈共用，重做落地 1e-2b）：城和城里现在的人一起换文明；吃掉的是原文明首都 → 原文明取剩下最早建的城当首都；
	 * 新文明本来没首都才让它当
	 */
	XWCORE_API bool ChangeOwner(FXWWorld& World, FCityHandle City, FCivilizationHandle NewOwner);

	/** 玩家的犹格文明的城要易主、散伙时：主角与犹格的非凡者先出城（流亡，仍是犹格的人），凡人随城（第一版落地 L2d，用户定甲）。返回出了几个人 */
	XWCORE_API int32 EvacuateLoyalists(FXWWorld& World, FCityHandle City);

	/** 这个文明没有首都了：取剩下最早建的城当首都（同回合建的取先登记的）；城换主、散伙共用 */
	XWCORE_API void PickCapital(FXWWorld& World, FCivilizationHandle Civ);

	/**
	 * 占城（d3-d）：城归新文明（= 吞并，走 `ChangeOwner`：城和城里的人一起换文明），
	 * 记占下的回合（`bConquest = false` 时不记 → 不能摧毁；信仰动荡易主走这条，ER-6-11e d）；吞的是原文明首都 → 原文明取剩下最早建的城当首都；新文明本来没首都才让它当。编年史记「城易主」。
	 */
	XWCORE_API bool Capture(FXWWorld& World, FCityHandle City, FCivilizationHandle NewOwner, bool bConquest = true, bool bLiberation = false, FPersonHandle Conqueror = FPersonHandle());

	/** 打倒一个人之后：他是某座城的最后一个候选、打他的人属于某个和城敌对的文明 → 当场占城（怪物、没文明的人不占） */
	XWCORE_API bool CaptureIfEmptied(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Victim);

	enum class ERazeResult : uint8 { Ok = 0, NoCity, Capital, NotJustCaptured, Num };
	XWCORE_API const TCHAR* GetRazeResultName(ERazeResult Result);

	/**
	 * 摧毁（d3-d）：只有占下的那一回合、首都不能。城里的人全部变成无文明的人，站到附近空格
	 * （从城周围往外最多 5 圈，找不到就算死亡）；城库的东西掉在市中心；区域拆掉，城删除。
	 */
	XWCORE_API ERazeResult Raze(FXWWorld& World, FCityHandle City, bool bForce = false);   // bForce：大招毁城，不看「刚攻下」「首都」（2.0 落地 B9-7）

	/** 摧毁的检查（不改世界；`Raze` 先调它，AI 第 b3 步抽出来） */
	XWCORE_API ERazeResult CanRaze(const FXWWorld& World, FCityHandle City);

	enum class ELiberateResult : uint8 { Ok = 0, NoCity, NotJustCaptured, NoOriginalOwner, Num };
	XWCORE_API const TCHAR* GetLiberateResultName(ELiberateResult Result);

	/**
	 * 解放（玩家介入 A-1，2026-10-08 用户定）：这回合打下的城，还给建城的文明（谁打下的都能解放；规则兜底不解放）。
	 * 条件：建城的文明还在、不是这次被打的那一方、也不是攻下它的文明自己。原主对犹格文明记一笔「解放了我的城」
	 */
	XWCORE_API ELiberateResult CanLiberate(const FXWWorld& World, FCityHandle City);
	XWCORE_API ELiberateResult Liberate(FXWWorld& World, FCityHandle City);

	/**
	 * 回合结算：守住了城（补完 C3c）。城在被攻（城里的人被敌对的人打过，记下开始的回合）、城里的人已经脱战（`IsEngaged` 为假）、
	 * 城还是原来那国的 → 记编年史「守住了城」（人际听它：守城的人之间加好感、信任，城里其余的人对守城的人感恩），清掉记号
	 */
	XWCORE_API void TickSieges(FXWWorld& World);

	/** 这一格是不是某座城的市中心（ER-6-11d d3-0：市中心不能停、不能路过） */
	XWCORE_API bool IsCityCenter(const FXWWorld& World, int32 TileIndex);
}
