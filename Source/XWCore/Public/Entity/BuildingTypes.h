// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "World/YieldTypes.h"
#include "World/SignatureSkills.h"

/**
 * ============================================================================
 * 建筑 —— 挂在区域上（设计文档 L2-5）
 * ============================================================================
 *
 * 【沿用文明6】
 *   建筑挂在特定区域上，有**前置链**（图书馆 → 大学），
 *   提供产出 / 住房 / 专家槽位，收维护费，纯数据驱动。
 *
 * 【⭐ 建筑也分普通 / 神迹两轨】（2026-08-31 用户确认「都分」）
 *   同一个圣地上，可以盖普通神庙，也可以盖神迹神庙。
 *
 * 【⚠️⚠️ 神性**没有仓储上限**（2026-09-21 用户定）】
 *   > 「现在不需要神性仓库这个概念了，**神性就和金币信仰一样可以攒着**」
 *
 *   ⭐ 于是原先那一整套（仓储容量 / 神性载量 / 越满越泄 / 超编拆楼）**全部删除**，
 *      ⭐⭐ 神性改为**走消耗**：建神迹设施时花掉一笔（`DivinityCost`），花完就没了。
 *   ⚠️ 角色那一侧的上限仍在，看的是**持有者的理性**（`GetDivinityCeiling`）。
 *
 * 【⚠️ 建筑用 FName 而不是枚举】
 *   建筑数量会长到几十上百，且大量是内容而非机制。
 *   枚举意味着每加一栋楼都要改 XWCore 的头文件，
 *   而且存档里存的是数值，中间插一个就全错位。
 * ============================================================================
 */



/**
 * 一种楼（楼表 `Buildings.csv` 的一行，2.0 落地 B5：一行一级）。⚠️ 纯数据 —— 换内容不改代码。
 *
 * 楼给城的加成一律写在 `Effects` 列（效果骨架的写法），由 `World/BuildingModifiers` 解析后交给效果骨架（`C0-14`）。
 * 一条线（`Line`）在一座城里只占一格，原地升级；升级时整行换成下一级，所以每行写的是到这一级的全部效果。
 */
struct FBuildingDef
{
	/** 内容表 id */
	FName Id;

	/** 显示名 */
	FString DisplayName;

	/** 功能线（Worship、Learning……）；同一条线一座城一格 */
	FName Line;

	/** 这条线的第几级（1 起） */
	int32 Level = 1;

	/** 城里至少几个人才能建或升到这一级 */
	int32 MinPop = 0;

	/** 给所在城的加成（`Effects` 列原文；解析与校验在 `World/BuildingModifiers`，Entity 层不调效果骨架） */
	FString Effects;

	/** 标签：功能标签与解锁标签（Unlock.*） */
	TArray<FName> Tags;

	/** 这一格最多几个人在楼里工作 */
	int32 WorkerSlots = 0;

	/** 在这栋楼里工作的人每人加的产出 */
	FYields WorkerYields;

	/** 在这里工作练的技艺（兴趣清单的技艺 Id，如 Craft.Guard；空 = 不练；校验与规则在建筑岗位，3d-4） */
	FName Craft;

	float ProductionCost = 0.0f;

	/** 每回合的金币维护费 */
	float GoldMaintenance = 0.0f;

	/** 不能用金币买（城墙，文明6 原规则） */
	bool bNoGoldPurchase = false;

	/** 位置条件原文（`XWPlacement` 写法；空 = 不限）；解析在世界层 */
	FString Placement;

	/** 只能建在哪种城：Capital 首都 · FiefSeat 封地主城 · 空 = 都能建 */
	FName Only;
};


namespace XWBuilding
{
	/** 查一种楼的定义。找不到返回 nullptr */
	XWCORE_API const FBuildingDef* Find(FName Id);

	/** 所有楼的定义 */
	XWCORE_API const TArray<FBuildingDef>& GetAll();

	/** 这栋楼是不是这一种（只认自己；神的特色替换 D3-1 删了） */
	XWCORE_API bool IsKind(FName Id, FName Kind);

	/** 这条线第几级是哪一栋（没有返回 nullptr） */
	XWCORE_API const FBuildingDef* FindLevel(FName Line, int32 Level);

	/** 这一栋的下一级（到顶了返回 nullptr） */
	XWCORE_API const FBuildingDef* FindNext(FName Id);

	/** 一格楼叫什么：现在这一级的楼名（2.0 落地 B5） */
	XWCORE_API FString GetDistrictName(const FDistrict& District);
}
