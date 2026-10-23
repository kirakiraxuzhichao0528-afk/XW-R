// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/PersonTypes.h"
#include "Entity/RollDistribution.h"


/**
 * ============================================================================
 * 人物模板（2026-09-19 用户定）
 * ============================================================================
 *
 * > 用户原话：「主角甚至神明都是这套模板出来的，这批角色包括批量生成的 npc，
 * >   也包括手工设计的重要人物，包括游戏里的一切一切角色」
 *
 * 【⭐⭐ 模板存的是「分布」，不是「定值」】
 *
 *   ⭐ 这一条是「一套模板出所有角色」能成立的原因：
 *      ⚠️ 具名人物就是**把分布收成单点**，不需要第二套结构。
 *
 * 【⚠️⚠️ 模板 ≠ `FPerson`】
 *
 *   `FPerson` 上混着三类东西：出生定死的天赋、运行时状态、履历。
 *   ⭐ 模板**只管第一类**。
 *   ⚠️ 直接拿 `FPerson` 当模板存的话，模板里会躺着「当前血量 = 0」
 *      这种毫无意义的字段，而且 `FPerson` 每加一个运行时字段，模板就跟着脏一次。
 *
 * 【⭐ 出生时什么都不带（用户 2026-09-19 定）】
 *
 *   > 「初始角色都是没身份的」「出场角色都是白板」「出生必须是凡人」
 *
 *   ```
 *   序列     = 凡人        ⚠️ 没有第二种可能，所以**不进模板**
 *   当前神性 = 0
 *   履历     = 空          （途径、技能、试炼全空）
 *   ```
 *
 *   ⚠️ 随之删掉的模板字段：模板名、唯一标记、出身、预置履历、理性恢复速度比例。
 *      ⭐ 它们要么恒定、要么已被设计取消 —— 留着就是**永远不变的参数**，
 *         比没有更误导人。
 *
 * 【⏳ 还没做的：外观】
 *   ⭐ 用户定「外观要」，⚠️ 但部件目录在 `XW` 模块（依赖 Paper2D），
 *      `XWCore` 看不见它 —— ⭐⭐ 所以**外观不能在这里滚**。
 *   ⏳ 分层方案：`XWCore` 只存纯数据（部件名 + 颜色），由 `XW` 侧在人造好之后填。
 *      ⚠️ 那一层还没建，本轮**没有半做** —— 宁可没有，也不要一个填不进东西的字段。
 * ============================================================================
 */

struct XWCORE_API FPersonTemplate
{
	/** 模板编号 —— 表里的键 */
	FName Id;

	/**
	 * ⭐⭐ 理性容量的分布。
	 *
	 * ⚠️⚠️ 2026-09-19 起理性容量的含义变了：它**不是燃料上限，是盒子大小** ——
	 *    出生时从犹格一次性划走的那份理性，用来**容纳神性**。
	 *    ⭐ 见 `FPerson::ReasonCapacity` 的注释。
	 */
	FRollDistribution ReasonCapacity;

	/**
	 * ⭐⭐ 四维成长的分布 —— **四维各独立滚一次**，共用这一个分布。
	 *
	 * ⏳ 将来若要做「武人模板力量成长偏高」，把它拆成四个分布即可，
	 *    ⭐ 调用方一行都不用改。⚠️ 现在所有角色都是白板，拆了也没人用。
	 */
	FRollDistribution AttributeGrowth;

	/**
	 * ⭐ 四维的基准值（用户 2026-09-19 定：**10**）。
	 *
	 * ```
	 * 初始值 = 基准 × 成长
	 * ```
	 * ⚠️ 成长区间 0.1 ~ 3.5，所以初始值落在 1 ~ 35。
	 */
	float AttributeBase = 10.0f;

	/**
	 * ⭐ 凡人的地图移动力 —— **2**（用户 2026-09-19 定）。
	 *
	 * ⚠️ 这个数 `FPerson` 上本来就有个同值的**结构体默认值**，
	 *    ⭐ 但默认值是"碰巧是 2"，写进模板才是"**设计成 2**" ——
	 *    ⚠️ 造人唯一入口该把每一项都显式铺上，别让任何一项靠默认值蒙混过去。
	 *
	 * ⏳ 将来会由序列与技能改（天使会飞那条已经在 `GetMovementParamsFor` 里）。
	 */
	float MortalMovement = 2.0f;

	// --- ⭐ 身体（2026-09-19 用户定）---------------------------------

	/** ⭐ 女性占比 —— **0.5**（用户定：性别比例 1:1） */
	float FemaleRatio = 0.5f;

	/**
	 * ⭐ 出生年龄 —— **16**（用户定）。
	 *
	 * ⚠️ 不是抽样，是固定值：「开局的都是 16 岁（亚当直接生出来的）」。
	 * ⏳ 等年龄真的会增长时，“新生儿几岁”才会变成一个真问题。
	 */
	int32 BirthAge = 16;

	/**
	 * ⭐⭐ 身高与体型指数（BMI）的分布 —— **按性别各一套**（用户定：
	 * 「性别比例影响体重分布和身高分布」）。体重 = BMI × 身高（米）²，从身高推（2026-10-23）。
	 *
	 * ⚠️ 下标用 `EGender` 的值。
	 */
	FRollDistribution Height[(int32)EGender::Num];
	FRollDistribution Bmi[(int32)EGender::Num];

	/** 凡人出生带的神性：Min~Max 整数均匀随机（2026-09-26 用户定 1~99，取代固定 10）。出生池里的人也走这里 */
	int32 MortalDivinityMin = 1;
	int32 MortalDivinityMax = 99;

	/** ⭐ 自检 —— 内容表加载时调，配错了要当场说是哪一项 */
	bool Validate(FString& OutWhy) const;
};


namespace XWPersonTemplates
{
	/**
	 * ⭐ 默认模板 —— ⚠️ 当前**只有这一个**（所有角色都是白板）。
	 *
	 * ⭐ 数值在 `Content/XW/Data/PersonTemplates.json`（ER-6-10D D-7）。
	 */
	XWCORE_API const FPersonTemplate& GetDefault();

	/**
	 * ⭐⭐ 造一个人 —— **造人唯一的入口**。
	 *
	 * ⚠️⚠️ 在此之前造人的参数散在两个命名空间：
	 *    `XWPersonFactory::RollMortal` 管姓名与人格，
	 *    ⭐ 而**理性天赋在 `XWReason::RollReasonTraits`** ——
	 *    ⚠️ 于是「造一个人」没有单一真相，漏调一个就出一个天赋为 0 的人。
	 *
	 * ⚠️ 它**不碰犹格的理性池**：容量只是写在人身上的一个数，
	 *    ⭐ 从池子里划走那一步由调用方做（人还没进世界，划不了账）。
	 */
	XWCORE_API FPerson Roll(const FPersonTemplate& Template, FRandomStream& Stream);

	/** 按 Id 找模板（`PersonTemplates.json` 里的全部模板；没有 nullptr）。玩家介入 A-4a 起不只 Default，还有「亚当之子」 */
	XWCORE_API const FPersonTemplate* Find(FName Id);

	/** ⭐ 用默认模板造一个人 */
	XWCORE_API FPerson RollDefault(FRandomStream& Stream);

	/** 凡人出生带的神性：默认模板的 MortalDivinityMin~Max 均匀随机。出生池里的人也走这里 */
	XWCORE_API float RollMortalDivinity(FRandomStream& Stream);
}
