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

/** 区域项目的可调参数（数值在 `Params.csv` 的 Project 段） */
struct FProjectParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Project 段（ER-6-10D D-6），这里只有字段与说明

	/** 皈依要当满几回合专家（核定表 B2：6 回合；有巨石阵见 FWonderParams） */
	int32 ConversionTurnsNeeded;
};

/** 一种项目 */
struct FProjectDef
{
	FName Id;
	FString DisplayName;

	/** 挂在哪种区域上 */
	EDistrictType District = EDistrictType::CityCenter;

	/** 这个区域上要先有哪栋楼（祭祀：旧日方尖碑） */
	FName RequiredBuilding;

	EProjectKind Kind = EProjectKind::Continuous;

	/** 花什么、花多少。持续型：每回合；有结果型：结算那一刻 */
	EYieldType CostYield = EYieldType::Num;
	float CostAmount = 0.0f;

	/** 持续型每回合换回什么、多少。⚠️ 神性从本文明的神身上扣，与神性收入同一条规则 */
	EYieldType GainYield = EYieldType::Num;
	float GainAmount = 0.0f;

	/** 有结果型：挂满几回合结算 */
	int32 Turns = 0;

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

	friend FArchive& operator<<(FArchive& Ar, FActiveProject& P)
	{
		Ar << P.ProjectId;
		Ar << P.District;
		Ar << P.TurnsDone;
		Ar << P.Target;   // ⭐ 2026-09-27（ER-6-11c c）—— SaveStateVersion 32 → 33
		Ar << P.Items;
		Ar << P.Luxury;
		Ar << P.Strategics;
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
	NoDistrict,        // 城里没有那种区域
	MissingBuilding,   // 区域上缺前置建筑
	DistrictBusy,      // 这个区域已经挂着别的项目
	PoolExhausted,     // 术式研究：这个学院能抽的都抽过了（ER-6-11a）
	BadCraftOrder,     // 打造：单子不对（原因见 `XWCrafting::Check`；ER-6-11c）

	Num
};
