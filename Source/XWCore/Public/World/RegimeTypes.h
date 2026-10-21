// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/AttributeTypes.h"
#include "World/Era.h"
#include "World/Modifiers.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 体制（重做落地第 5 步 5b，2026-10-21；系统卡 LAND.Government 政体、YOG.Religion 宗教体制）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 是什么 | 政体与宗教体制共用一套框架：一张体制表（`Regimes.csv`）、职位表（`RegimeOffices.csv`）、方略 / 教义表（`RegimeMethods.csv`） |
 * | 一个文明 | 同时有一个政体、一个宗教体制（各自可以空着）；取代原来的政体与政令、神令 |
 * | 规则在哪 | `World/Regime.h`（能不能换、换、AI 怎么挑）；君主与城主的加成仍由 `XWGovernor::SumCityEffect` 出 |
 */

/** 体制的两种 */
enum class ERegimeKind : uint8
{
	Polity = 0,   // 政体
	Faith,        // 宗教体制

	Num
};

XWCORE_API const TCHAR* GetRegimeKindId(ERegimeKind Kind);     // 英文 Id（表里写这个）
XWCORE_API const TCHAR* GetRegimeKindName(ERegimeKind Kind);   // 显示名（文字表 `Enum.ERegimeKind.<Id>`）

/**
 * 君主 / 城主加成的种类（5b 暂留原「部族」的两种；5d 按新设计改成效果骨架的 `Effects`）。
 * 每加一种都要有一个真的去读它的地方。
 */
enum class ELordEffectType : uint8
{
	None = 0,

	/** 本城某一轴产出 +N。用 `Yield` 指定哪一轴 */
	CityYield,

	/** 本城的人对本国的认同每年 +N */
	CityIdentity,

	Num
};

XWCORE_API const TCHAR* GetLordEffectTypeId(ELordEffectType Type);

/** 一条加成：种类 + 数值 + 产出轴 + 按城主哪一维缩放 */
struct FLordEffect
{
	ELordEffectType Type = ELordEffectType::None;
	float Value = 0.0f;

	/** 只有 `CityYield` 用 */
	EYieldType Yield = EYieldType::Num;

	/** 按城主的哪一维缩放（`XWCombatStats::GetAttributeScale`）；`None` = 不缩放 */
	EScalingAttribute ScaleBy = EScalingAttribute::None;
};

/** 城主空缺时谁来接（政体才有） */
enum class ESuccessionRule : uint8
{
	/** 城里智力 + 力量（实际值）最高的人，同分取先入城的 */
	HighestIntellectPlusStrength = 0,

	Num
};

XWCORE_API const TCHAR* GetSuccessionRuleId(ESuccessionRule Rule);

/** 体制表的一行（`Regimes.csv`） */
struct FRegimeDef
{
	FName Id;
	ERegimeKind Kind = ERegimeKind::Polity;
	EEra Era = EEra::Ancient;

	/** 脉：同一脉直接换，换到另一脉先换成那一脉的入口 */
	FName Line;

	/** 这一脉在这个时代的入口 */
	bool bEntry = false;

	/** 采用时建的组织种类（元老院 Senate、王庭 Court……）；NAME_None = 不另立 */
	FName Organization;

	ESuccessionRule Succession = ESuccessionRule::HighestIntellectPlusStrength;

	/** 君主（首都城主）在首都 / 其他城城主在本城的加成 */
	TArray<FLordEffect> MonarchEffects;
	TArray<FLordEffect> GovernorEffects;

	/** 显示名（文字表 `Regimes.<Id>.Name`）与一句话说明（`Regimes.<Id>.Summary`） */
	FString DisplayName;
	FString Summary;
};

/** 职位的座位 */
enum class ERegimeSeat : uint8
{
	Monarch = 0,   // 君主（坐镇首都）
	Governor,      // 城主
	Head,          // 宗教的首

	Num
};

XWCORE_API const TCHAR* GetRegimeSeatId(ERegimeSeat Seat);

/** 职位表的一行（`RegimeOffices.csv`） */
struct FRegimeOfficeDef
{
	FName Regime;
	ERegimeSeat Seat = ERegimeSeat::Monarch;
	int32 Tier = 1;
	FName Office;

	/** 文字表 `Offices.<Office>.Name` */
	FString DisplayName;
};

/** 方略 / 教义表的一行（`RegimeMethods.csv`） */
struct FRegimeMethodDef
{
	FName Id;
	ERegimeKind Kind = ERegimeKind::Polity;
	EEra Era = EEra::Ancient;
	FName Group;

	/** 只有这个体制能选；NAME_None = 公共池 */
	FName Regime;

	/** 只有主神是这条途径的文明能选（本神教义，5c）；NAME_None = 不限 */
	FName Pathway;

	float AIWeight = 0.0f;

	/** 选了以后给本文明的加成（效果骨架条目，`C0-14`） */
	TArray<FModifierEntry> Effects;

	/** 文字表 `RegimeMethods.<Id>.Name` / `Description` */
	FString DisplayName;
	FString Description;
};

/** 选方略 / 教义失败的原因 */
enum class ERegimeMethodResult : uint8
{
	Ok = 0,
	Unknown,       // 没有这一条
	NoRegime,      // 这一种体制还没有（教义要先有宗教体制，方略要先有政体）
	WrongRegime,   // 只给别的体制
	WrongGod,      // 只给主神是别的途径的文明
	EraNotReached, // 世界还没到它的时代
	Chosen,        // 已经选了它，或这一组这个时代选过了（到下一个时代才能改）

	Num
};

XWCORE_API const TCHAR* GetRegimeMethodResultId(ERegimeMethodResult Result);
XWCORE_API const TCHAR* GetRegimeMethodResultName(ERegimeMethodResult Result);

/** 一个文明现在的体制 */
struct FCivilizationRegimes
{
	/** 现在的政体、宗教体制；NAME_None = 还没有 */
	FName Current[(int32)ERegimeKind::Num];

	/** 上一次换体制的回合（初次采用不算）；INDEX_NONE = 没换过。冷却与「加成停掉」都从这里算 */
	int32 SwitchedTurn[(int32)ERegimeKind::Num] = { INDEX_NONE, INDEX_NONE };

	/** 选了的方略与教义（表序无关，按选的先后） */
	TArray<FName> Methods;

	FName Get(ERegimeKind Kind) const { return Current[(int32)Kind]; }

	friend FArchive& operator<<(FArchive& Ar, FCivilizationRegimes& R)
	{
		for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K) { Ar << R.Current[K] << R.SwitchedTurn[K]; }
		Ar << R.Methods;
		return Ar;
	}
};

/** 换体制失败的原因 */
enum class ERegimeChangeResult : uint8
{
	Ok = 0,
	Unknown,     // 没有这个体制
	Locked,      // 还没解锁（节点没研完，或世界还没到那个时代）
	Same,        // 已经是它了
	Cooldown,    // 上次换体制还没满冷却
	NeedEntry,   // 换到另一脉要先换成那一脉的入口

	Num
};

XWCORE_API const TCHAR* GetRegimeChangeResultId(ERegimeChangeResult Result);
XWCORE_API const TCHAR* GetRegimeChangeResultName(ERegimeChangeResult Result);

/** 体制的数值（`Params.csv` 的 Regime 段） */
struct FRegimeParams
{
	/** 换体制后的冷却回合：这期间不能再换、这一种体制的加成停掉（初次采用不算） */
	int32 SwitchCooldownTurns;
};
