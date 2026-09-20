// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SkillOps.h"
#include "World/BattleFormation.h"

class FXWWorld;
class FBattleEffects;
struct FCombatParams;

/**
 * ============================================================================
 * ⭐⭐⭐ 效果执行器（2026-09-20，阶段 7b-3 第六步）
 * ============================================================================
 *
 * ⭐ 四张表齐了之后的那一步：**让 `FEffectOp` 真的跑起来**。
 *
 * ```
 * ① 效果定义表  `Entity/SkillOps.h`      ✅
 * ② 状态定义表  `Entity/StatusTable.h`   ✅
 * ③ 效果冲突表  `World/EffectRules.h`    ✅
 * ④ 生命周期表  同上                      ✅
 * ⑤ **执行器**   ⭐⭐ **本文件**
 * ```
 *
 * 【⚠️⚠️ 先说清楚它**现在跑不起来**的两条外因】
 *
 *   🔗 **H-53** AI 整个删除 → ⭐ **没有任何东西会发起战斗**
 *   🔗 **H-49** 征兵链断   → ⭐ 神性 = 兵力，而**没人拿得到神性**
 *
 *   ⚠️ 所以执行器写完也**看不到实机效果** —— ⭐ 但演算器自己的测试跑得到。
 *
 * 【⭐ 分四步做，本轮是前三步】
 *
 * ```
 * 目标解析  13 种 EOpTarget          ⭐ 本轮
 * 条件判定  10 种 EOpCondition       ⭐ 本轮
 * 数值解析  5 种来源 + H-61 缩放      ⭐ 本轮
 * 动词执行  16 个                     ⚠️ 本轮**只接得动世界支持的那些**
 * ```
 *
 *   ⚠️⚠️ 接不动的动词**不会静悄悄跳过** —— ⭐ 它们计进 `FRunReport::NotWired`，
 *      调用方看得见。⭐⭐ 这正是这个项目反复要避免的那种「悄悄没生效」。
 * ============================================================================
 */


/**
 * ⭐ 跑完一串指令的报告。
 *
 * ⚠️⚠️ **`NotWired` 是这个结构存在的理由** —— ⭐ 没有它，
 *    「这个动词其实没接」和「这个动词跑了但没效果」在外面看起来一模一样。
 */
struct FRunReport
{
	/** 真的做了事的指令数 */
	int32 Executed = 0;

	/** ⚠️ 条件没过（正常，不是错） */
	int32 ConditionFailed = 0;

	/** ⚠️ 选不到目标 */
	int32 NoTarget = 0;

	/** ⚠️⚠️ **动词还没接线** —— ⭐ 不是 bug，是没做完 */
	int32 NotWired = 0;

	/** ⭐ 总共造成多少伤害（给观测用） */
	float TotalDamage = 0.0f;

	/** ⭐ 总共恢复多少 */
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
 * ⭐⭐ 执行一条指令要知道的**全部**上下文。
 *
 * ⚠️ 为什么不往 `Dispatch` 上继续加参数：⭐ 参照 §3-三 列的实例字段里有
 *    `parent_event_id` / `source_effect_index` 这类东西 ——
 *    ⭐⭐ 上下文只会越来越厚，**一开始就该是个结构体**。
 */
struct FEffectContext
{
	FXWWorld* World = nullptr;
	FBattleEffects* Effects = nullptr;
	const FCombatParams* Params = nullptr;

	/**
	 * ⭐ 施法者这一方 / 对面 —— ⚠️ 「我军」「敌军」全靠这两个分。
	 *
	 * ⭐⭐ 用 `FBattleTeam` 而不是 `TArray` —— ⚠️ 它的 `Slots[3]` **就是位序**，
	 *    前军 / 中军 / 后军那三个目标项直接读得到，⭐ 不用另外记谁在哪。
	 */
	const FBattleTeam* CasterSide = nullptr;
	const FBattleTeam* OtherSide = nullptr;

	/** ⭐ 谁在施法 */
	FPersonHandle Caster;

	/** ⭐ 本次普攻打的是谁（追击战法的 `AttackTarget` 读它） */
	FPersonHandle AttackTarget;

	// --- ⭐⭐ 触发器专用：**是谁打了谁** ---
	//
	//   ⚠️⚠️ 这两个**不能混** —— R23 就是把它们弄反了，
	//      结果「目下无活物」会去削自己人。

	/** ⭐ 打人的那一个 */
	FPersonHandle TriggerSource;

	/** ⭐ 挨打的那一个 */
	FPersonHandle TriggerTarget;

	/** ⭐ 触发它的那次伤害有多少（`PercentOfTriggerDamage` 读它） */
	float TriggerDamage = 0.0f;

	/** ⭐ 第几回合（从 1 起） */
	int32 Round = 1;

	// --- ⭐⭐ 2026-09-20（R29）补的四样，专门为了接上那三个动词与两个条件 ---

	/**
	 * ⭐ 场上**所有主动战法** —— `Recast` 的随机池（🔗 门之钥主技能靠它）。
	 *
	 * ⚠️⚠️ 池子里**含施法者自己那条** —— ⭐ 排同名是在 `Recast` 里做的，
	 *    因为用户定的规则是「不能选中与**本战法**同名的」，不是「不能选自己」。
	 */
	TArray<const struct FSkillDef*> ActiveSkillPool;

	/** ⭐ 发动一条战法 —— ⚠️ 由 `Battle.cpp` 塞进来（执行器不认识战法发动层） */
	TFunction<FRunReport(const struct FSkillDef&, const FEffectContext&)> CastSkill;

	/** ⭐ 谁欠几次额外行动 —— ⚠️ 主循环消费它 */
	TMap<FPersonHandle, int32>* PendingExtraActions = nullptr;

    /** ⭐ 本回合**已经行动过**的人（`TargetHasActed` 读它） */
	const TSet<FPersonHandle>* ActedThisRound = nullptr;

	/** ⭐ 当前触发器**已经触发过几次**（`CumulativeCount` 读它） */
	int32 TriggerFireCount = 0;

	bool IsValid() const
	{
		return World != nullptr && Effects != nullptr && Params != nullptr
			&& CasterSide != nullptr && OtherSide != nullptr;
	}
};


namespace XWEffectExec
{
	/**
	 * ⭐ 把一条 op 的目标解出来。
	 *
	 * ⚠️ 顺序固定（按队伍槽位序），⭐ **确定性** ——
	 *    随机只在 `EnemySingle` 那类「随机单体」上发生，且走世界随机流。
	 */
	XWCORE_API void ResolveTargets(const FEffectOp& Op, const FEffectContext& Ctx,
		TArray<FPersonHandle>& Out);

	/** ⭐ 两个条件都过了吗（⚠️ **与**关系；`bNegate` 取反） */
	XWCORE_API bool EvaluateConditions(const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Target);

	/**
	 * ⭐⭐ 算出这条 op 的实际数值。
	 *
	 * ⭐ 五种来源 + ⭐⭐ **H-61 的属性缩放** —— ⚠️ 这是 `GetAttributeScale()`
	 *    第一次真的被调用（R20 落的时候它零调用方）。
	 */
	XWCORE_API float ResolveMagnitude(const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Target, EScalingAttribute Scaling);

	/** ⭐⭐ 按顺序跑一串指令 */
	XWCORE_API FRunReport Run(const TArray<FEffectOp>& Ops, const FEffectContext& Ctx,
		EScalingAttribute Scaling = EScalingAttribute::None);
}
