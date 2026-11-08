// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"
#include "Entity/DistrictTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 区域项目（2026-09-26，ER-6-6；规格 10「区域项目」）
 * ============================================================================
 *
 * 【不花生产力，单独一栏】用户定：本作项目很多，都花生产力文明会发展不起来。
 *    所以项目**不进生产队列**，每座城另有一个项目栏，和生产队列并行；
 *    **每个区域同时挂一个项目**（市中心挂祭祀、圣地挂秘藏神启、学院挂术式研究，可以同时跑）。
 *
 * 【两种】
 *     持续型   挂着就每回合把 A 换成 B，直到撤下（祭祀：4 信仰 → 2 神性）；国库不够这一回合就不换
 *     有结果型 挂满 N 回合后结算：这时才扣货币、出结果；国库不够就等着（秘藏神启、术式研究）
 *
 * 【货币什么时候扣】做完才结算（用户定）——不会出现「钱扣了、项目却被撤掉」。
 * ============================================================================
 */

enum class EProjectKind : uint8
{
	Continuous = 0,   // 持续型
	Timed,            // 有结果型

	Num
};

XWCORE_API const TCHAR* GetProjectKindName(EProjectKind Kind);
XWCORE_API const TCHAR* GetProjectKindId(EProjectKind Kind);   // 英文 Id（日语版 T-1a）

/** 一种项目 */
struct FProjectDef
{
	FName Id;
	FString DisplayName;

	/** 挂在哪栋楼上：那条线到了这一级或更高（2.0 落地 B5：原「区域 + 前置楼」两列并成这一列） */
	FName RequiredBuilding;

	EProjectKind Kind = EProjectKind::Continuous;

	/** 花什么、花多少。持续型：每回合；有结果型：结算那一刻 */
	EYieldType CostYield = EYieldType::Num;
	float CostAmount = 0.0f;

	/** 持续型每回合换回什么、多少。⚠️ 神性从本文明的神身上扣，与神性收入同一条规则 */
	EYieldType GainYield = EYieldType::Num;
	float GainAmount = 0.0f;

	/** 有结果型：挂满几回合结算（熟手缩短后的实际回合用 `XWProject::GetTurns`） */
	int32 Turns = 0;

	/** 有结果型：看哪门岗位的技艺（兴趣清单的技艺 Id）；这座城里这门技艺的熟手在岗，项目少挂几回合（L2a-5c） */
	FName PostCraft;

	/** 有结果型：结算出什么（交给对应系统，例：秘藏神启 → 藏宝图） */
	FName ResultId;
};

/** 城里正挂着的一个项目 */
struct FActiveProject
{
	FName ProjectId;
	FDistrictHandle District;

	/** 有结果型：已经挂了几回合 */
	int32 TurnsDone = 0;

	// --- 打造的单子（ER-6-11c；别的项目留空，见 `World/Crafting.h`）---
	FName Target;
	TArray<FItemHandle> Items;
	FName Luxury;
	TArray<FName> Strategics;
	/** 打造的出钱方「个人」（第一版落地 L8c6-6）：空 = 城的库 */
	FPersonHandle Patron;

	friend FArchive& operator<<(FArchive& Ar, FActiveProject& P)
	{
		Ar << P.ProjectId;
		Ar << P.District;
		Ar << P.TurnsDone;
		Ar << P.Target;   // ⭐ 2026-09-27（ER-6-11c c）—— SaveStateVersion 32 → 33
		Ar << P.Items;
		Ar << P.Luxury;
		Ar << P.Strategics;
		Ar << P.Patron;   // 第一版落地 L8c6-6 —— SaveStateVersion 162 → 163
		return Ar;
	}
};

/** 挂项目失败的原因 */
enum class EProjectResult : uint8
{
	Ok = 0,
	InvalidCity,
	UnknownProject,
	NotUnlocked,       // 星位图还没解锁
	NoDistrict,        // 城里没有这条线的楼
	MissingBuilding,   // 这条线还没到那一级
	DistrictBusy,      // 这格楼已经挂着别的项目
	PoolExhausted,     // 术式研究：这个学院能抽的都抽过了（ER-6-11a）
	BadCraftOrder,     // 打造：单子不对（原因见 `XWCrafting::Check`；ER-6-11c）
	BadCopyOrder,      // 抄录图纸：没说抄哪张，或这张不能抄（没解开、A 级起全局唯一；L9c T1）
	NoHost,            // 招叶：这格楼里没有主教在工作主持（2.0 落地 B6-12）

	Num
};
