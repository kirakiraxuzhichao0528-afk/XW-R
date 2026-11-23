// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SkillOps.h"

class FXWWorld;
class FBattleEffects;
struct FCombatParams;

/**
 * ============================================================================
 * 效果执行器
 * ============================================================================
 *
 * 把四张表里的 `FEffectOp` 真的跑起来。
 *
 * ```
 * ① 效果定义表  `Entity/SkillOps.h`
 * ② 状态定义表  `Entity/StatusTable.h`
 * ③ 效果冲突表  `World/EffectRules.h`
 * ④ 生命周期表  同上
 * ⑤ **执行器**   **本文件**
 * ```
 *
 * 【四步】
 *
 * ```
 * 目标解析  EOpTarget
 * 条件判定  EOpCondition
 * 数值解析  5 种来源 + 属性缩放
 * 动词执行  只接得动世界支持的那些
 * ```
 *
 *   接不动的动词**不会静悄悄跳过** —— 它们计进 `FRunReport::NotWired`，
 *      调用方看得见，免得「悄悄没生效」。
 * ============================================================================
 */


/**
 * 跑完一串指令的报告。
 *
 * **`NotWired` 是这个结构存在的理由** —— 没有它，
 *    「这个动词其实没接」和「这个动词跑了但没效果」在外面看起来一模一样。
 */
struct FRunReport
{
	/** 真的做了事的指令数 */
	int32 Executed = 0;

	/** 条件没过（正常，不是错） */
	int32 ConditionFailed = 0;

	/** 选不到目标 */
	int32 NoTarget = 0;

	/** **动词还没接线**（这个世界里接不动） */
	int32 NotWired = 0;

	/** 总共造成多少伤害（给观测用） */
	float TotalDamage = 0.0f;

	/** 总共恢复多少 */
	float TotalHealing = 0.0f;

	void Add(const FRunReport& Other)
	{
		Executed += Other.Executed;
		ConditionFailed += Other.ConditionFailed;
		NoTarget += Other.NoTarget;
		NotWired += Other.NotWired;
		TotalDamage += Other.TotalDamage;
		TotalHealing += Other.TotalHealing;
	}

	FString ToString() const;
};


/**
 * 执行一条指令要知道的**全部**上下文。
 *
 * 为什么不往 `Dispatch` 上继续加参数：参照 §3-三 列的实例字段里有
 *    `parent_event_id` / `source_effect_index` 这类东西 ——
 *    上下文只会越来越厚，**一开始就该是个结构体**。
 */
struct FEffectContext
{
	FXWWorld* World = nullptr;
	FBattleEffects* Effects = nullptr;
	const FCombatParams* Params = nullptr;

	/**
	 * 出手时选中的目标（没有队伍，按地图）。
	 * 「敌军单体 / 群体」「我军单体 / 群体」就是这里面按敌我筛出来的人（单体取第一个）；
	 * 手选或兜底由发动层填。
	 */
	TArray<FPersonHandle> ChosenTargets;

	/** 谁在施法 */
	FPersonHandle Caster;

	/** 本次普攻打的是谁（追击术式的 `AttackTarget` 读它） */
	FPersonHandle AttackTarget;

	// --- 触发器专用：**是谁打了谁** ---
	//
	//   ⚠️ 这两个**不能混** —— 弄反了「凝视寂灭野」会去削自己人。

	/** 打人的那一个 */
	FPersonHandle TriggerSource;

	/** 挨打的那一个 */
	FPersonHandle TriggerTarget;

	/** 触发它的那次伤害有多少（`PercentOfTriggerDamage` 读它） */
	float TriggerDamage = 0.0f;

	/** 第几回合（从 1 起） */
	int32 Round = 1;

	// --- 累计触发的条件 ---

	/** 当前触发器**已经触发过几次**（`CumulativeCount` 读它） */
	int32 TriggerFireCount = 0;

	/** 正在发动的是哪条术式：挂上的效果记成它的来源；「本术式的燃烧」按它认 */
	FName SkillId;

	/** 这串指令造成的伤害算哪一类来源（主动术式 / 追击术式；触发器按挂它的术式类型） */
	EDamageFilter HitSource = EDamageFilter::ActiveSkill;

	/** 触发它的那一下：是不是策略、来源是什么（`TriggerDamageIs` 读；Num = 不是伤害触发的） */
	bool bTriggerStrategy = false;
	EDamageFilter TriggerHitSource = EDamageFilter::Num;

	/** 触发它的那一下前后，挨打的人神性占上限的比例（血线触发器读） */
	float TriggerHpRatioBefore = -1.0f;
	float TriggerHpRatioAfter = -1.0f;

	/** 施法者在暴走：选好的目标不分敌我都算「敌军」 */
	bool bAnySide = false;

	/** 这条术式的距离（敌我混合目标时，友方那一边按它挑）；INDEX_NONE = 不知道 */
	int32 SkillRange = INDEX_NONE;

	/** 随机挑人的第几下（从 1 起；0 = 不在随机挑人里） */
	int32 RepeatIndex = 0;

	/** 这次发动里每个人被打中几次（子指令共用；恩威并施）。空 = 不记 */
	TSharedPtr<TMap<FPersonHandle, int32>> CastHits;

	/** 触发器二选一掷到的支（1 / 2；0 = 没掷） */
	int32 Branch = 0;

	// --- 神赐领域 ---

	/** 「状态挂上之后」「被挂控制之前」：挂的是哪个状态（当场跳一次读它） */
	FName TriggerStatus;

	/** 「主动术式发动后」：发动的是哪条（重放读它） */
	FName TriggerSkill;

	/** 挑友方术式挑中的那条：这时挂的发动率 / 伤害加成只对它有效 */
	FName PickedSkill;

	/** 这次发动的效果倍率（回响万门廊重放 0.5）：伤害率、恢复率、数值都乘它，回合数、次数、几率不变 */
	float EffectScale = 1.0f;
	/** 配装：施法者武器的流派和这条术式对上，恢复也乘（战斗那一层算好往下传，执行器不往上调） */
	float HealScale = 1.0f;

	/** 「被挂控制之前」：触发器写 true 就挡掉这次施加。空 = 不在这个事件里 */
	TSharedPtr<bool> CancelApply;

	bool IsValid() const
	{
		return World != nullptr && Effects != nullptr && Params != nullptr;
	}
};


namespace XWEffectExec
{
	/**
	 * 把一条 op 的目标解出来。
	 *
	 * 按地图：单体 / 群体取 `ChosenTargets` 里按敌我筛出的人；
	 * 「相邻」= 攻击目标（或被伤害者）相邻格上的敌人、不含他本人；「属性最高者」「兵力最低者」在施法者 `ZoneRadius` 格内挑。
	 * 前 / 中 / 后军没有编队了，解不出目标（`Run` 计入「没接线」）。确定性：按格号 / 注册表序。
	 */
	XWCORE_API void ResolveTargets(const FEffectOp& Op, const FEffectContext& Ctx,
		TArray<FPersonHandle>& Out);

	/** 两个条件都过了吗（**与**关系；`bNegate` 取反） */
	XWCORE_API bool EvaluateConditions(const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Target);

	/**
	 * 算出这条 op 的实际数值。
	 *
	 * 五种来源 + **属性缩放**（`GetAttributeScale()`）。
	 */
	XWCORE_API float ResolveMagnitude(const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Target, EScalingAttribute Scaling);

	/** 按顺序跑一串指令 */
	XWCORE_API FRunReport Run(const TArray<FEffectOp>& Ops, const FEffectContext& Ctx,
		EScalingAttribute Scaling = EScalingAttribute::None);

	/** 读一个人的心气（读心气的条件用；战斗的心气那边登记，效果不回头调它；没登记 = 50） */
	using FMoraleReader = float (*)(const FXWWorld& World, FPersonHandle Person);
	XWCORE_API void SetMoraleReader(FMoraleReader Reader);
}
