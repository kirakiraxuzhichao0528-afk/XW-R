// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 城防（ER-6-11d d3，规格 07「城市攻防」）。城市自己不是战斗体：攻和守都由城里的一个人代行。
 *
 * 候选：城里的市民，站得起来、没失控；城所属文明进入古典以后只算非凡者（远古凡人也算）。
 * 承受守军：候选里有效耐力 + 智力最高；出手守军：有效力量 + 智力最高（相同取先登记的）。
 * 打市中心格就是打承受守军；城里的人挨打一律吃城墙减伤（减去攻方的攻城忽视）。
 */
namespace XWCityDefense
{
	/** 这一格是哪座城的市中心；不是返回空句柄 */
	XWCORE_API FCityHandle GetCityAtCenter(const FXWWorld& World, int32 Tile);

	/** 候选（注册表 / 市民名单序） */
	XWCORE_API void GetCandidates(const FXWWorld& World, FCityHandle City, TArray<FPersonHandle>& Out);

	/** 承受守军（耐 + 智最高）；城防打空了返回空句柄 */
	XWCORE_API FPersonHandle GetDefender(const FXWWorld& World, FCityHandle City);

	/** 出手守军（力 + 智最高）；没有候选返回空句柄（d3-b 用） */
	XWCORE_API FPersonHandle GetShooter(const FXWWorld& World, FCityHandle City);

	/** 这座城的城墙减伤（0~1）：城里城墙建筑取最高一级 */
	XWCORE_API float GetWallReduction(const FXWWorld& World, FCityHandle City);

	/** 攻方能忽视多少城墙减伤（0~1）：文明解开「攻城」+ 装着的术式的攻城忽视（破垣） */
	XWCORE_API float GetSiegeIgnore(const FXWWorld& World, FPersonHandle Attacker);

	/** 攻方和这座城敌对吗：失控者和谁都敌对；否则不同文明就敌对 */
	XWCORE_API bool IsHostileTo(const FXWWorld& World, FPersonHandle Attacker, FCityHandle City);

	/** 城这回合还能出手吗：有城墙、有出手守军、本回合没出过手（d3-b） */
	XWCORE_API bool CanShoot(const FXWWorld& World, FCityHandle City);

	/** 城在交战期间吗：城里有人在交战期内（守军挨过打，或城出过手）（d3-b / d3-c） */
	XWCORE_API bool IsEngaged(const FXWWorld& World, FCityHandle City);

	/**
	 * 被包围了吗（d3-c）：市中心周围一格里**能站人的格**全被和这座城敌对的单位站着；
	 * 周围一格一个能站人的都没有 → 不算包围（用户定：站不了人的格不算在内）
	 */
	XWCORE_API bool IsSurrounded(const FXWWorld& World, FCityHandle City);
}
