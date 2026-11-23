// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/RollDistribution.h"

struct FPerson;


/**
 * ============================================================================
 * 人物模板：游戏里的一切角色（批量生成的人、手工设计的重要人物）都从这套模板出来
 * ============================================================================
 *
 * 【模板存的是「分布」，不是「定值」】
 *
 *   这一条是「一套模板出所有角色」能成立的原因：
 *      具名人物就是**把分布收成单点**，不需要第二套结构。
 *
 * 【模板 ≠ `FPerson`】
 *
 *   `FPerson` 上混着三类东西：出生定死的天赋、运行时状态、履历。
 *   模板**只管第一类**。
 *   直接拿 `FPerson` 当模板存的话，模板里会躺着运行时状态
 *      这种毫无意义的字段，而且 `FPerson` 每加一个运行时字段，模板就跟着脏一次。
 *
 * 【出生时是白板：没有身份】
 *
 *   ```
 *   序列     = 凡人        没有第二种可能，所以**不进模板**
 *   当前神性 = MortalDivinityMin ~ MortalDivinityMax 均匀随机
 *   履历     = 空          （途径、技能、试炼全空）
 *   ```
 *
 *   模板里不放模板名、唯一标记、出身、预置履历这类恒定或没用的字段 ——
 *      留着就是**永远不变的参数**，比没有更误导人。
 *
 * 【外观不在模板里】
 *   外观由 `XWAppearance::Roll` 另滚（只存部件名 + 颜色），世界里是一张旁表。
 * ============================================================================
 */

struct XWCORE_API FPersonTemplate
{
	/** 模板编号 —— 表里的键 */
	FName Id;

	/**
	 * 理性容量的分布。
	 *
	 * 理性容量**不是燃料上限，是盒子大小** ——
	 *    出生时从犹格一次性划走的那份理性，用来**容纳神性**。
	 *    见 `FPerson::ReasonCapacity` 的注释。
	 */
	FRollDistribution ReasonCapacity;

	/**
	 * 四维成长的分布 —— **四维各独立滚一次**，共用这一个分布。
	 *
	 * 若要做「武人模板力量成长偏高」，把它拆成四个分布即可，
	 *    调用方一行都不用改。
	 */
	FRollDistribution AttributeGrowth;

	/**
	 * 四维的基准值（**10**）。
	 *
	 * ```
	 * 初始值 = 基准 × 成长
	 * ```
	 * 成长区间 0.1 ~ 3.5，所以初始值落在 1 ~ 35。
	 */
	float AttributeBase = 10.0f;

	/**
	 * 凡人的地图移动力 —— **2**。
	 *
	 * 这个数 `FPerson` 上本来就有个同值的**结构体默认值**，
	 *    但默认值是"碰巧是 2"，写进模板才是"**设计成 2**" ——
	 *    造人唯一入口该把每一项都显式铺上，别让任何一项靠默认值蒙混过去。
	 *
	 * 会飞的阶另算（`XWMovement::GetMovementParamsFor`）。
	 */
	float MortalMovement = 2.0f;

	// --- 身体 ---------------------------------

	/** 女性占比 —— **0.5**（性别比例 1:1） */
	float FemaleRatio = 0.5f;

	/**
	 * 出生年龄 —— **16**。
	 *
	 * 不是抽样，是固定值：模板造出来的人（亚当投放的、开局的）都是这个岁数。
	 */
	int32 BirthAge = 16;

	/**
	 * 身高与体型指数（BMI）的分布 —— **按性别各一套**（性别影响体重分布和身高分布）。
	 * 体重 = BMI × 身高（米）²，从身高推。
	 *
	 * 下标用 `EGender` 的值。
	 */
	FRollDistribution Height[static_cast<int32>(EGender::Num)];
	FRollDistribution Bmi[static_cast<int32>(EGender::Num)];

	/** 凡人出生带的神性：Min~Max 整数均匀随机。出生池里的人也走这里 */
	int32 MortalDivinityMin = 1;
	int32 MortalDivinityMax = 99;

	/** 自检 —— 内容表加载时调，配错了要当场说是哪一项 */
	bool Validate(FString& OutWhy) const;
};


namespace XWPersonTemplates
{
	/**
	 * 默认模板（普通人）。
	 *
	 * 数值在 `Content/XW/Data/PersonTemplates.json`。
	 */
	XWCORE_API const FPersonTemplate& GetDefault();

	/**
	 * 造一个人 —— **造人唯一的入口**。
	 *
	 * 姓名、人格、理性容量都在这里定；人格走 `XWPersonFactory::RollPersonality`。
	 *
	 * ⚠️ 它**不碰犹格的理性池**：容量只是写在人身上的一个数，
	 *    从池子里划走那一步由调用方做（人还没进世界，划不了账）。
	 */
	XWCORE_API FPerson Roll(const FPersonTemplate& Template, FRandomStream& Stream);

	/** 按 Id 找模板（`PersonTemplates.json` 里的全部模板，除了 Default 还有 AdamChild 等；没有 nullptr） */
	XWCORE_API const FPersonTemplate* Find(FName Id);

	/** 用默认模板造一个人 */
	XWCORE_API FPerson RollDefault(FRandomStream& Stream);

	/** 凡人出生带的神性：默认模板的 MortalDivinityMin~Max 均匀随机。出生池里的人也走这里 */
	XWCORE_API float RollMortalDivinity(FRandomStream& Stream);
}
