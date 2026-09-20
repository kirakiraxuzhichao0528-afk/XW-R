// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "World/YieldTypes.h"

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
 * 【⭐⭐ 神性仓库是**建筑**，不是区域自带的】
 *   > 用户原话：「区域上有建筑，建筑可以造仓库，神性回廊本身有一部分仓储功能，
 *   > 有容量且越满越泄露」
 *
 *       神性回廊（区域）        自带一部分仓储容量
 *         └ 神性仓库（建筑）    额外扩容
 *
 *   ⭐ **越满越泄**：存量越接近容量，神性稳定度掉得越快（系统 A，M3.5）。
 *   于是「存神性」本身成为一个有取舍的决策 ——
 *   **存着才能用来造人，但存着就在漏**。
 *
 * 【⚠️ 建筑用 FName 而不是枚举】
 *   建筑数量会长到几十上百，且大量是内容而非机制。
 *   枚举意味着每加一栋楼都要改 XWCore 的头文件，
 *   而且存档里存的是数值，中间插一个就全错位。
 * ============================================================================
 */



/** 一种建筑的定义。⚠️ 纯数据 —— 换内容不改代码 */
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

	/** ⭐ 这栋楼走哪条轨道。⚠️ 必须与所在区域的轨道一致 */
	EBuildTrack Track = EBuildTrack::Normal;

	// --- 效果 -----------------------------------------------------------

	/** 直接产出 */
	FYields Yields;

	/** 提供的住房 */
	float Housing = 0.0f;

	/** 提供的专家槽位数 */
	int32 SpecialistSlots = 0;

	/**
	 * ⭐⭐ 提供的**安抚物格子**数（目前只有宫殿非零）。
	 *
	 * 2026-08-31 用户定：「宫殿里应该有格子放安抚物，可以直接提供神性载量」。
	 *
	 * ⭐ 这让安抚物有了**位置**：它不再是一堆漂浮的数值，而是要占格子的东西。
	 *    于是神性载量有了天然的上限（格子数），
	 *    而不是"安抚物越多越好"。
	 */
	int32 AppeasementSlots = 0;

	/**
	 * ⭐ 提供的**神性仓储容量**。
	 * 只有神性仓库这类建筑非零。见文件头「越满越泄」。
	 */
	float DivinityStorage = 0.0f;

	/**
	 * ⭐⭐ 这栋楼**占用**多少神性载量（只有神迹设施非零）。
	 *
	 * 2026-08-31 用户定：「每栋设施各自写在表里」——
	 * 强的设施占得多，于是"造哪一栋"是真取舍，不是数数游戏。
	 *
	 * ⚠️ 全城占用之和超过安抚物提供的容量时，
	 *    **溢出的那一部分**会每回合外泄，且超出的设施失效。
	 */
	float DivinityLoad = 0.0f;

	/**
	 * 这栋楼**提供**多少神性载量容量。
	 *
	 * ⚠️ 载量的主来源是**安抚物**（用户定）。这一项是我把文明6 的
	 *    「宜居度建筑」映射过来的引申 —— 可以砍掉，主来源不受影响。
	 */
	float DivinityCapacity = 0.0f;

	// --- 成本 -----------------------------------------------------------

	float ProductionCost = 0.0f;

	/**
	 * ⭐ 神迹轨额外要的**信仰**。
	 *
	 * ⚠️ 2026-08-31 修订：神迹轨的额外成本**只有信仰**，不含神性 ——
	 *    神性是拿来造人的（L2-6），不该拿去盖楼。
	 */
	float FaithCost = 0.0f;

	/**
	 * ⭐ 每回合的金币维护费（L3-2）。
	 * 金币耗尽时强制拆建筑 —— 经济压力是真实约束，
	 * 也是玩家介入的杠杆（**搞垮敌国的经济**）。
	 */
	float GoldMaintenance = 0.0f;

	/**
	 * ⭐ 把失效的建筑重新**激活**要花多少信仰。
	 * 0 = 按 FaithCost 的一半算（占位规则）。
	 */
	float ReactivationFaithCost = 0.0f;

	// --- ⭐⭐ 城防（M7.4）------------------------------------------------
	//
	//   ⚠️⚠️ 本作的城防与文明6 **刻意不同**（已查证文明6 真规则）：
	//
	//   | | 文明6 | ⭐ 本作 |
	//   | 城池血量 | 固定 200，与守军无关 | ⭐⭐ **就是守军的血** |
	//   | 城墙 | **独立外层血条** 300 | ⭐ 防御加值 + **空城时**的血 |
	//   | 远程 | 有城墙就有 | ⭐ 要**专门的攻击性设施** |
	//
	//   ⭐⭐ 偏离指向「统一实体」：**城池不是一个有血条的建筑，
	//      城池就是一支守军** —— ⚠️ 攻城 = 杀穿它的守护者。

	/**
	 * ⭐⭐ 城墙给的**空城基础血量**（M7.4，用户定：防止被秒占领）。
	 *
	 * ⚠️ 只在**守军名单为空**时用得上 —— ⭐ 有守军时城池血量是守军的血。
	 * ⚠️ 一座城取**最好的那一级城墙**，⭐ 不累加（升级不是叠加）。
	 */
	float CityWallHealth = 0.0f;

	/**
	 * ⭐ 城墙给守军的**防御加值**（1.0 = 不加）。
	 * ⚠️ 同样取最好的那一级，不累加。
	 */
	float CityDefenseMultiplier = 0.0f;

	/** ⭐ 这栋楼是城墙吗（⚠️ 空城血量与防御加值的来源） */
	bool IsWall() const { return CityWallHealth > 0.0f; }
};


/** 为什么建不了这栋楼 */
enum class EBuildingPlacementResult : uint8
{
	Ok = 0,
	UnknownBuilding,
	InvalidDistrict,
	WrongDistrictType,
	TrackMismatch,
	AlreadyBuilt,
	MissingPrerequisite,

	Num
};

XWCORE_API const TCHAR* GetBuildingResultName(EBuildingPlacementResult Result);


namespace XWBuilding
{
	/** 查一种建筑的定义。找不到返回 nullptr */
	XWCORE_API const FBuildingDef* Find(FName Id);

	/** 所有建筑定义（⚠️ 占位内容表） */
	XWCORE_API const TArray<FBuildingDef>& GetAll();

	/** 能建在这种区域的所有建筑 */
	XWCORE_API void GetBuildingsFor(EDistrictType District, EBuildTrack Track,
		TArray<FName>& OutIds);
}
