// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SkillOps.h"
#include "World/BattleEffects.h"

/**
 * ============================================================================
 * ⭐⭐⭐ 效果冲突表 ③ + 生命周期表 ④（2026-09-20，阶段 7b-3 第五步）
 * ============================================================================
 *
 * ⭐ 四张表到这里齐了：
 *
 * ```
 * ① 效果定义表    ✅ `Entity/SkillOps.h`
 * ② 状态定义表    ✅ `Entity/StatusTable.h`
 * ③ 效果冲突表    ⭐⭐ **本文件**
 * ④ 生命周期表    ⭐⭐ **本文件**
 * ```
 *
 * ⚠️⚠️ 参照拆解 §3-十五 那句警告说的就是这四张：
 *
 * > 在这些表明确之前，即使伤害公式算得很准，
 * > **完整战斗仍会因为状态处理错误而迅速偏离原版。**
 *
 * 【⚠️ 本文件**只有表**，没有执行器】
 *
 *   ⭐ 读它的是 `FBattleEffects` —— ⏳ 而那还是空的（🔗 H-58）。
 *
 * 【⭐ 建模依据】
 *
 *   参照拆解 第 3 部分 §四（生命周期）§五（叠加冲突覆盖）
 *            §六（持续时间绑节点）§十二（免疫/净化/压制）§十三（计数单位）
 * ============================================================================
 */


// ===========================================================================
// ⭐⭐ ③ 效果冲突表
// ===========================================================================
/**
 * ⚠️⚠️ 参照 §3-五 开宗明义：**这是两个问题，不能合并。**
 *
 * ```
 * 问题一  两个效果能不能同时存在？   →  ⭐ `EStackPolicy`（BattleEffects.h）
 * 问题二  都存在时数值怎么一起算？   →  ⭐ `EModifierLayer`（SkillOps.h）
 * ```
 *
 * ⭐ 本节解的是**问题一的选择规则**：什么情况下算「同类」、算出来用哪条策略。
 */

/** ⭐ 「取强」到底按什么算强 —— ⚠️ 参照 `comparison_basis` */
enum class EComparisonBasis : uint8
{
	/** 按数值大小 */
	Magnitude = 0,

	/** 按剩余持续 */
	RemainingDuration,

	/** ⭐ 按**施加者**的相关属性（同一个 -20% 由谁施加不一样强） */
	SourceAttribute,

	/** ⚠️ 兜底：谁先来谁算强 —— ⭐ 确定性，但**不是设计**，用它说明这条还没想清 */
	ApplyOrder,

	Num
};

/** ⭐ 共存 / 替换之后**持续时间**怎么办 —— ⚠️ 参照 `duration_resolution` */
enum class EDurationResolution : uint8
{
	/** 取长的 */
	KeepLonger = 0,

	/** 用新的 */
	KeepIncoming,

	/** 保留旧的 */
	KeepExisting,

	/** ⚠️ 相加 —— ⭐ 很容易做出无限续期，用之前想清楚 */
	Sum,

	Num
};

/** ⭐ 来源关系 */
enum class ESourceRelation : uint8
{
	Any = 0,       // 不看来源
	SameSource,    // 必须同一个施加者
	DifferentOnly, // 必须不同施加者
	Num
};

// ⭐ `EEffectDirection` **不在这里** —— 它搬去了 `Entity/SkillOps.h`。
//    ⚠️ `FEffectInstance` 要用它，⭐ 而那边不能反过来依赖 `World/`。

/**
 * ⭐⭐ 选择器：一条冲突规则**认哪些效果**。
 *
 * ⚠️⚠️ 参照 §3-五 原话：「**同类效果冲突不能实现成一句全局规则**」，
 *    并列出**至少**要检查的六项 —— ⭐ 下面六个字段就是那六项：
 *
 * ```
 * 效果类别是否相同          →  Category
 * 是否同一来源              →  SourceRelation
 * 来源战法类型是否相关      →  SourceSkillType
 * 作用于造成还是受到伤害    →  Direction
 * 作用于普攻、主动还是全部  →  Filter
 * 是否明确标注可叠加        →  StackGroup（空 = 没标注）
 * ```
 */
struct FEffectSelector
{
	/** ⚠️ `Num` = 不限 */
	EEffectCategory Category = EEffectCategory::Marker;
	bool bAnyCategory = true;

	/** ⚠️ 空 = 不限 */
	FName StackGroup;

	/** ⚠️ `Num` = 不限 */
	ESkillType SourceSkillType = ESkillType::Num;

	ESourceRelation SourceRelation = ESourceRelation::Any;
	EEffectDirection Direction = EEffectDirection::Any;

	/** ⚠️ `All` = 不限 */
	EDamageFilter Filter = EDamageFilter::All;
};

/**
 * ⭐⭐ 一条冲突规则。
 *
 * ⚠️ 按**声明顺序**匹配，第一条命中的说了算 —— ⭐ 所以表尾要有一条兜底。
 */
struct FConflictRule
{
	FEffectSelector Incoming;
	FEffectSelector Existing;

	EStackPolicy Resolution = EStackPolicy::Independent;
	EComparisonBasis ComparisonBasis = EComparisonBasis::Magnitude;
	EDurationResolution DurationResolution = EDurationResolution::KeepLonger;

	/** ⭐ 为什么是这条 —— ⚠️ 不写理由的规则，半年后没人敢改 */
	const TCHAR* Why = TEXT("");
};


// ===========================================================================
// ⭐⭐ ④ 生命周期表
// ===========================================================================

/**
 * ⭐⭐⭐ 效果**为什么没了** —— ⚠️⚠️ 参照 §3-四 点名：
 *
 * > 退出原因应**分别记录**，不能都叫「状态消失」。
 * > ⭐ 例：若存在「效果被移除后触发」的机制，
 * >    **自然到期是否属于"被移除"必须单独定义。**
 *
 * ⭐ 所以这个枚举不是日志用的装饰 —— **它是规则的一部分**。
 */
enum class EExpireReason : uint8
{
	/** 时间到了 */
	NaturalExpiry = 0,

	/** 次数用完了 */
	UsesExhausted,

	/** ⭐ 被镇静 / 看破**主动清掉** */
	Dispelled,

	/** ⭐ 被同组的新效果**顶掉** */
	Overwritten,

	/** ⚠️ 来源重伤 / 离场，且该效果不随来源留存 */
	SourceInvalidated,

	/** 目标重伤 */
	TargetWounded,

	/** 战斗结束 */
	BattleEnd,

	Num
};

XWCORE_API const TCHAR* GetExpireReasonName(EExpireReason Reason);

/**
 * ⭐⭐ **「自然到期」算不算「被移除」** —— ⚠️ 参照点名要单独定义。
 *
 * ⭐ 本作定：**不算**。
 *    ⚠️ 只有 `Dispelled` 与 `Overwritten` 触发「被移除后」类机制；
 *    ⭐⭐ 自然到期与次数用尽是**这个效果自己走完了**，不是被人拿掉的。
 */
XWCORE_API bool CountsAsRemoved(EExpireReason Reason);


/**
 * ⭐⭐⭐ 三种计数**必须分开** —— ⚠️⚠️ 参照 §3-六 原话：
 *
 * > **持续时间、触发次数、生效次数要分开。**
 * > 一个效果可以同时「持续到来源下次行动前 + 最多触发两次 + 每次另有概率」。
 *
 * ⚠️ 骨架里原来只有一个 `RemainingUses` —— ⭐ 那把三件事压成了一件。
 */
struct FEffectCounters
{
	/** ⭐ 还能活几个「锚点」（配合 `EExpireAnchor`）。⚠️ -1 = 不看时间 */
	int32 RemainingRounds = -1;

	/** ⭐ 还能**尝试触发**几次。⚠️ -1 = 不限 */
	int32 RemainingTriggers = -1;

	/** ⭐ 还能**成功生效**几次。⚠️ -1 = 不限 */
	int32 RemainingEffects = -1;

	/**
	 * ⭐⭐ 次数在**尝试**时扣还是**成功**后扣。
	 *
	 * ⚠️ 参照 §3-十三 专门点名 `consume_on_attempt_or_success` ——
	 *    ⭐ 两者差别在「概率没过」那一次算不算。
	 */
	ETriggerConsume Consume = ETriggerConsume::OnSuccess;
};


/**
 * ⭐⭐ 施加一个效果要走的**十步** —— ⚠️ 参照 §3-四 原样：
 *
 * ```
 * 产生施加请求 → 检查目标合法 → 检查触发条件 → 概率判定 →
 * 检查免疫/阻止 → 检查已有同类 → 执行叠加/覆盖/拒绝 →
 * 创建或更新实例 → 注册监听器/属性修正 → 记录施加结果
 * ```
 *
 * ⚠️⚠️ 参照紧接着一句**必须记住**的：
 *
 * > 概率、免疫、冲突检查的实际先后**需按战报验证** ——
 * > ⭐ 它影响**随机数消耗**和「施加失败」类触发。
 *
 * ⭐⭐ 也就是说：下面这个顺序是**照参照的文字排的，没有实测依据**。
 *    ⚠️ 改动它会改变同一种子下的随机序列 —— 🔗 挂 H-64。
 */
enum class EApplyStage : uint8
{
	TargetLegal = 0,   // 检查目标合法
	TriggerCondition,  // 检查触发条件
	ProbabilityRoll,   // ⚠️ 概率判定 —— ⭐ 它消耗随机数
	ImmunityCheck,     // 检查免疫 / 阻止
	ConflictCheck,     // 检查已有同类
	Resolve,           // 执行叠加 / 覆盖 / 拒绝
	CreateOrUpdate,    // 创建或更新实例
	RegisterListener,  // 注册监听器 / 属性修正

	Num
};

/** ⭐ 施加的结果 —— ⚠️ 「没施加上」有五种，不能都叫失败 */
enum class EApplyResult : uint8
{
	Applied = 0,        // 新建了一个
	Refreshed,          // 刷新了已有的
	Stacked,            // 加了一层
	Replaced,           // 顶掉了旧的
	Suppressed,         // ⭐ 存在但暂时不参与结算

	RejectedByImmunity, // ⚠️ 被免疫挡住
	RejectedByConflict, // ⚠️ 被同组已有效果拒绝
	FailedProbability,  // ⚠️ 概率没过
	IllegalTarget,      // ⚠️ 目标不合法

	Num
};

XWCORE_API const TCHAR* GetApplyResultName(EApplyResult Result);


namespace XWEffectRules
{
	/** ⭐ 冲突规则表（⚠️ 按声明顺序匹配，第一条命中的说了算） */
	XWCORE_API const TArray<FConflictRule>& GetConflictRules();

	/**
	 * ⭐⭐ 给一对「新来的 / 已有的」找规则。
	 *
	 * ⚠️ 一定找得到 —— ⭐ 表尾有兜底那条。
	 */
	XWCORE_API const FConflictRule& ResolveConflict(
		const FEffectInstance& Incoming, const FEffectInstance& Existing);

	/**
	 * ⭐⭐⭐ 参照 §3-十二 要的**三个分开的函数**，第三个：
	 *
	 * ```
	 * CanApplyEffect(effect, target)     免疫 —— 阻止施加，⚠️ 不清除已有
	 * RemoveEffects(filter, target)      净化 —— 删除已有，⚠️ 不阻止再施加
	 * IsEffectSuppressed(effect, ctx)    压制 —— ⭐ 存在但不参与结算
	 * ```
	 *
	 * ⚠️⚠️ 前两个 `FBattleEffects` 已有雏形（`IsImmuneTo` / `Remove`），
	 *    ⭐ **压制一直没有** —— 而 `EStackPolicy::Suppress` 要靠它。
	 */
	XWCORE_API bool IsEffectSuppressed(const FEffectInstance& Effect,
		const class FBattleEffects& All);
}
