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
 * 一种建筑的定义。⚠️ 纯数据 —— 换内容不改代码。
 *
 * 3d-3（2026-10-20）：建筑给城的加成一律写在 `Effects` 列（效果骨架的写法），
 * 由 `World/BuildingModifiers` 解析后交给效果骨架，读的一侧问 `XWModifiers`（`C0-14`）。
 * 这里只留「建筑这件事本身」的列：放在哪种区域、前置、造价、维护、专家槽（按区域算）、建造限制。
 */
struct FBuildingDef
{
	/** 内容表 id */
	FName Id;

	/** 显示名 */
	FString DisplayName;

	/** 必须建在这种区域上 */
	EDistrictType RequiredDistrict = EDistrictType::CityCenter;

	/** 前置建筑（空 = 无前置）。⚠️ 前置必须在**同一个区域**上 */
	FName Prerequisite;

	/** 给所在城的加成（`Effects` 列原文；解析与校验在 `World/BuildingModifiers`，Entity 层不调效果骨架） */
	FString Effects;

	/** 标签：功能标签与级别标签（Tier.I ~ Tier.IV，时代表开放；星位图重做时按标签解锁；3d-5） */
	TArray<FName> Tags;

	/** 专属格（Religion 宗教格 / Polity 政体格 / Domain 领地格；空 = 通用建筑）与对应的体制（3d-6；体制落地前不能建） */
	FName Slot;
	FName SlotFor;

	/** 神的特色（3d-7）：只给主神是这条途径的文明（途径 Id，如 Path.Deep；空 = 通用），替换同区域的通用楼 Replaces（那个文明就不能再建被替换的那种） */
	FName UniqueTo;
	FName Replaces;

	/** 教义场所（第 5 步 5j）：每年给这座城里信国教主神的人加的关系网络数值（原文，`XWDoctrineSites` 解析） */
	FString Nudge;

	/** 提供的专家槽位数（岗位，按区域算，所以留作列） */
	int32 SpecialistSlots = 0;

	/** 岗位练的技艺（兴趣清单的技艺 Id，如 Craft.Guard；空 = 这栋楼不定技艺；校验与规则在建筑岗位，3d-4） */
	FName Craft;

	float ProductionCost = 0.0f;

	/** 每回合的金币维护费（L3-2）；金币耗尽时强制拆建筑 */
	float GoldMaintenance = 0.0f;

	/** 不能用金币买（城墙，文明6 原规则） */
	bool bNoGoldPurchase = false;

	/** 低语林的楼：相邻没有改良、有人在耕的格多给的产出（L2a-5a 起不看魅力） */
	FYields NeighborYields;
};


/** 为什么建不了这栋楼 */
enum class EBuildingPlacementResult : uint8
{
	Ok = 0,
	UnknownBuilding,
	InvalidDistrict,
	WrongDistrictType,
	AlreadyBuilt,
	MissingPrerequisite,
	/** 专属格的楼：要等宗教体制 / 政体落地才能建（3d-6） */
	NeedsSystem,

	Num
};

XWCORE_API const TCHAR* GetBuildingResultName(EBuildingPlacementResult Result);


namespace XWBuilding
{
	/** 查一种建筑的定义。找不到返回 nullptr */
	XWCORE_API const FBuildingDef* Find(FName Id);

	/** 所有建筑定义（⚠️ 占位内容表） */
	XWCORE_API const TArray<FBuildingDef>& GetAll();

	/** 这栋楼是不是这一种：Id 相同，或它是替换这一种的神的特色（3d-7；前置、区域项目、岗位按这个认） */
	XWCORE_API bool IsKind(FName Id, FName Kind);

	/** 这条途径的神有没有替换这一种的楼（神的特色 `UniqueTo` / `Replaces`）：有就返回它，没有原样返回（2026-10-26 拆环，从神的特色挪来） */
	XWCORE_API FName ResolveFor(FName Pathway, FName BuildingId);

}
