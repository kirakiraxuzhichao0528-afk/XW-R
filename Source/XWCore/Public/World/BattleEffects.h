// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

// ⭐ `FEffectInstance::SubOps` 要 `FEffectOp`
#include "Entity/SkillOps.h"
#include "World/SignatureSkills.h"

class FXWWorld;

/**
 * ============================================================================
 * ⭐⭐ 效果系统骨架（战斗与途径系统 · 阶段 7a）
 * ============================================================================
 *
 * 【⚠️⚠️ 这是**骨架，没有内容**】
 *
 *   ⭐ 这里只立**类别**（控制 / 伤害修正 / 触发器…），
 *      ⚠️ **不立具体词条**（怯战、燃烧、挑衅…）——
 *      ⭐⭐ 用户 2026-09-19 定：词条等 7b，跟途径能力一起设计。
 *
 *   ⚠️⚠️ 所以**现在一个效果都不会被施加** —— ⭐ 术式在 7b，
 *      而 7b 的内容又等着 旧 H-35 重新设计。🔗 旧 H-58。
 *
 * 【⭐⭐ 为什么先做骨架】
 *
 *   ⚠️ 真正让模拟跑偏的不是伤害公式，是**效果系统**：
 *      效果怎么产生、附着在哪、什么时候读数值、怎么与别的效果竞争、
 *      什么时候消失 —— ⭐ 这些错了以后**调参救不回来**。
 *
 *   ⭐ 四张表（参照文件的说法）：
 * ```
 * ① 效果定义   这是什么          →  `EEffectCategory` + `FEffectInstance`
 * ② 效果冲突   能不能共存、怎么算 →  `FStackRule`
 * ③ 事件优先级 同一节点谁先结算   →  `EBattleEvent` 的**枚举顺序**
 * ④ 生命周期   何时生效/到期      →  `EExpireAnchor` + `FEffectInstance`
 * ```
 *
 * 【⭐⭐ 效果实例**只活在战斗内**】（用户 2026-09-19 定）
 *
 *   ⚠️ 不进 `FPerson`、不进存档 —— ⭐ 一场仗打完就没了。
 *   ⭐ 跨战斗的状态（**重伤 / 失控 / 半疯**）已经是 `FPerson` 上的
 *      独立字段，⚠️ 它们**不是**效果实例，别混。
 *
 *   ⭐ 好处：不用处理「存档里躺着一个来源已经死了的效果」那一类问题。
 *   ⚠️ 代价：做不了「中毒十个世界回合」那种跨战斗效果 —— ⏳ 要的话另开设计。
 *
 * 【⚠️ 四个必须分清的东西】（参照文件反复强调）
 *
 * ```
 * 术式  一套发动条件 + 效果组合      →  ⏳ 7b
 * 效果  一次具体操作 / 一条持续规则   →  ⭐ 本文件
 * 状态  附着在单位上、跨事件保存      →  ⭐ `FEffectInstance`
 * 事件  战斗里发生的事实            →  ⭐ `EBattleEvent`
 * ```
 *
 *   ⚠️⚠️ 「受到伤害时有概率恢复」**不是**每回合调一次治疗 ——
 *      ⭐ 它是：建立持续效果 → 监听受伤事件 → 判定 → 产生恢复事件。
 * ============================================================================
 */


// ---------------------------------------------------------------------------
// ⭐⭐ ③ 事件优先级表 —— **枚举顺序就是同节点的结算顺序**
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **不要只有一个 `OnDamage`。**
 *
 *   ⭐ 「发动攻击」「选中目标」「造成正数伤害」「损失兵力」
 *      **未必是同一个触发条件** —— ⚠️ 合成一个节点之后，
 *      「攻击被规避了还算不算触发过」这类问题就永远答不了。
 *
 * ⚠️ 加新节点时**插在语义正确的位置**，别图省事追加到末尾 ——
 *    ⭐ 枚举顺序在这里是**有含义的**。
 */
enum class EBattleEvent : uint8
{
	/** ⭐ 布阵阶段（零随机）—— 被动术式在这里建立 */
	Setup = 0,

	/** ⭐ 准备回合 —— 指挥（**领域**）在这里发动 */
	PrepareRound,

	RoundBegin,

	/** ⭐ 轮到某人行动 —— ⚠️ 控制状态在这里拦 */
	ActorTurnBegin,

	/** ⭐ 主动术式发动判定 */
	ActiveSkillRolled,

	/** ⭐ 宣告一次攻击（⚠️ 还没选目标） */
	AttackDeclared,

	/** ⭐ 目标已选定（⚠️ 目标干预在这之后、伤害之前生效） */
	TargetSelected,

	/** ⭐ 伤害算出来了，⚠️ **还没落到人身上** —— 规避/拦截在这里 */
	BeforeDamage,

	/** ⭐ 伤害已落下 */
	DamageApplied,

	AfterDamage,

	/** ⭐ 一次**普通攻击**走完 —— ⚠️ 追击挂在这里 */
	BasicAttackCompleted,

	/** ⭐⭐ 有人倒下了（⚠️ 重伤，不是死） */
	UnitBecameWounded,

	// --- ⚠️⚠️ 下面两个是 2026-09-20 加的（用户确认缺口 ⑥）---
	//
	//   ⭐ 把 18 条术式逐条翻成指令时，有两条**翻不动** ——
	//      原来的 15 个节点里没有它们要监听的时刻。

	/**
	 * ⭐ 一层状态被**花掉**的那一刻（⚠️ 与「被移除」「自然到期」都不同）。
	 *
	 * ⚠️ 逼出它的是克图格亚的领域「不熄薪火堂」：
	 *    「**避锐生效后**有 50% 几率令敌军单体陷入燃烧」——
	 *    ⭐ 那个「生效后」既不是受伤前也不是受伤后，是**消耗那一层**的瞬间。
	 */
	StatusConsumed,

	/**
	 * ⭐ 某人**试图发动追击术式**的那一刻 —— ⚠️ 不管发没发出来。
	 *
	 * ⚠️ 逼出它的是格赫罗斯的主技能：
	 *    「每当其**试图**发动追击术式，将额外受到妖术诅咒」。
	 * ⭐⭐ 「试图」是关键 —— 参照 §十三 专门点名过
	 *    「次数在**尝试**时消耗还是**成功**后消耗」是两回事。
	 */
	PursuitAttempted,

	ActorTurnEnd,
	RoundEnd,
	BattleEnd,


	/** 主动术式真的发动之后，对施法者派发（ER-6-11g c5c：红颜连斩、九征不休） */
	ActiveSkillFired,

	/** 追击术式真的发动之后，对施法者派发（ER-6-11g c6：千军夺帅） */
	PursuitFired,

	/** 造成伤害之前：算伤害、读四维之前对打人的那一个派发（王旗不倒之城；第 4 步 4e-2b2）。挨打的那一个同时收 `BeforeDamage`；预估伤害不派发 */
	BeforeDealDamage,

	/** 被挂控制之前（定命审判庭；4e-2b2）：免控判定之后、挂上之前对要挨控制的人派发，触发器可以挡掉这次施加（`BlockStatus`） */
	ControlAboutToApply,

	/** 状态挂上之后（劫火燎原野；4e-2b2）：对挂上的人派发，带上状态名 */
	StatusApplied,

	/** 被挂上属性下降之后（蚀骨恐惧；第一版落地 L5e）：降属性的指令真挂上时对挨降的人派发，每种属性各一次，带上属性名 */
	AttributeLowered,

	/** 规避掉一下伤害之后（2.0 落地 B6-23，装备词条「轻身」）：对躲开的那一个派发 */
	Evaded,

	Num
};

XWCORE_API const TCHAR* GetBattleEventName(EBattleEvent Event);
XWCORE_API const TCHAR* GetBattleEventId(EBattleEvent Event);   // 英文 Id（日语版 T-1a）


// ---------------------------------------------------------------------------
// ⭐⭐ ① 效果定义表 —— **只有类别，没有词条**
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **有益 / 有害不是足够精确的分类** —— ⭐ 它只服务于展示和部分移除规则。
 *    底层要按**功能**分：改什么、在哪一层生效。
 *
 * ⚠️ 一个术式可能**同时包含收益和代价**（例：「无法普攻」+「策略伤害提高」）——
 *    ⭐ 所以**术式是容器**，每个效果项自己有类别、时长、移除规则。
 */
enum class EEffectCategory : uint8
{
	/** 攻防谋速等 —— ⭐ 进属性计算链 */
	AttributeModifier = 0,

	/** ⚠️ 「造成的」与「受到的」是**两件事**，用标签区分方向 */
	DamageModifier,

	/** ⚠️ 施疗方给的 与 受疗方收的，同样分开 */
	HealingModifier,

	/** ⭐⭐ 控制 —— ⚠️ 改的是**行动权限**，不是「跳过这个人」 */
	ActionRestriction,

	/** ⭐ 挑衅 / 暴走 / 援护 —— ⚠️ 改「打谁」或「谁挨打」 */
	TargetOverride,

	/** ⭐ 连击 / 分兵 / 重复施法 —— ⚠️ 产生**额外行动** */
	ExtraAction,

	/** ⭐ 受伤时 / 攻击后 / 行动前执行 —— 监听事件 */
	Trigger,

	/** ⭐ 持续伤害 / 持续恢复 —— ⚠️ 在**指定节点**结算，不是回合末一刀切 */
	Periodic,

	/** ⭐⭐ 规避 / 避锐 —— ⚠️ **次数型拦截**，不是百分比减伤 */
	Interceptor,

	/** ⭐ 免疫 —— ⚠️ 只拒绝**新**状态，不清除已有的 */
	Immunity,

	/** ⭐ 无视防御 / 无视规避 —— ⚠️ 改**本次结算的规则** */
	RuleOverride,

	/** ⏳ 某个术式自己定义的标记或计数 —— ⚠️ 别硬塞进通用控制 */
	Marker,

	Num
};



// ---------------------------------------------------------------------------
// ⭐⭐ ④ 生命周期表
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 「持续 1 回合」**不能**实现成全局回合末减一 ——
 *    ⭐ 必须说清楚是「**谁的什么节点**」。
 */
enum class EExpireAnchor : uint8
{
	/** ⭐ 持续到战斗结束 */
	BattleEnd = 0,

	/** 当前全局回合结束 */
	RoundEnd,

	/** ⭐ **拥有者**下次行动前 */
	OwnerTurnBegin,

	/** 拥有者本次行动后 */
	OwnerTurnEnd,

	/** ⭐⭐ **来源**下次行动前 —— ⚠️ 与拥有者那条**不是一回事** */
	SourceTurnBegin,

	/** ⭐ 生效若干次后（读 `RemainingEffects`） */
	AfterUses,

	/**
	 * ⭐ **指定的某个回合**结束 —— ⚠️ 与「当前回合结束」不是一回事。
	 *
	 * ⚠️ 2026-09-20 对参照 §3-六 的七个锚点时补的：
	 *    原来只有「当前全局回合结束」，⭐ 而「前 3 回合有效」那类
	 *    要的是**到第 3 回合末**，不是「每回合末都掉一个」。
	 */
	SpecificRound,

	Num
};

/**
 * ⚠️⚠️ **叠加与共存是两个问题，不能合并**：
 *
 * ```
 * 问题一  两个效果**能不能同时存在**   →  ⭐ 本枚举
 * 问题二  都存在时**数值怎么一起算**   →  ⚠️ 那是各计算链自己的事
 * ```
 */
enum class EStackPolicy : uint8
{
	/** 各自保存数值和时长 */
	Independent = 0,

	/** 同一实例加层数 */
	StackCount,

	/** ⭐ 不增强度，只重置到期 */
	RefreshDuration,

	/** 新的替换旧的 */
	Replace,

	/** 按明确规则保留较强的 */
	KeepStronger,

	/** ⚠️ 原效果存在时，新效果**不生效** */
	Reject,

	/**
	 * ⭐⭐ **暂时压制**：两者都在，⚠️ 但只有一个参与计算。
	 *
	 * ⚠️ 2026-09-20 对参照 §3-五 的八种策略时补的 —— ⭐ 原来只有六种。
	 * ⚠️⚠️ 它与 `Reject` 的区别很要紧：`Reject` 是**新的没进来**，
	 *    ⭐ `Suppress` 是**两个都在**，只是暂时有一个不算数 ——
	 *    ⭐⭐ 压制解除之后它会**自己回来**。
	 *
	 * ⏳ 判它压没压的是 `XWEffectRules::IsEffectSuppressed()`（🔗 参照 §3-十二
	 *    点名「免疫 / 净化 / 压制**不能共用一个函数**」）。
	 */
	Suppress,

	Num
};


// ---------------------------------------------------------------------------
// ⭐⭐ ② 效果实例
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **不能只按「状态名称」存一份** —— ⭐ 同名效果可能有不同来源、
 *    数值、剩余时间和冲突规则。
 *
 * ⚠️ 几个最容易漏掉的字段已经标出来了。
 */
struct FEffectInstance
{
	/** ⭐ 战斗内唯一 —— ⚠️ 不跨战斗，所以不用世代号句柄 */
	int32 Id = INDEX_NONE;

	// --- ⭐ 来源与归属 ---

	/** ⭐ **谁施加的** */
	FPersonHandle Source;

	/**
	 * ⭐⭐ **现在由谁执行** —— ⚠️ 未必等于 `Source`。
	 *
	 * ⭐ 例：A 给 B 挂一个「B 受伤时反击」，⚠️ 那么 Source = A，Owner = B。
	 */
	FPersonHandle Owner;

	/** ⏳ 来自哪个术式（7b 填） */
	FName SourceSkill;

	/** ⭐ 同一术式里的**第几个效果** —— ⚠️ 冲突规则要用它分辨 */
	int32 SourceEffectIndex = 0;

	// --- ⭐ 分类 ---

	EEffectCategory Category = EEffectCategory::Marker;

	/** ⭐ 自由标签：方向（造成/受到）、伤害类型过滤、词条名… */
	TArray<FName> Tags;

	// --- ⭐⭐ 2026-09-20（R29）补的三个 —— ⚠️ 前两个销掉 旧 H-65 的一半 ---

	/**
	 * ⭐ 这条修正在**哪一层**结算（加法 / 乘法 / 取强）。
	 *
	 * ⚠️⚠️ 参照 §2-7：`1+20%+30% = 1.50` 而 `(1.2)(1.3) = 1.56` ——
	 *    ⭐ 差 6%，**没有默认答案**，所以必须逐条带着。
	 */
	EModifierLayer Layer = EModifierLayer::Additive;

	/**
	 * ⭐ 这条修正**只认哪一种伤害**。
	 *
	 * ⚠️ 没有它的话「强韧（受普攻伤害降低）」「坚忍（受主动术式伤害降低）」
	 *    「不移（受所有伤害降低）」会塌成同一条。
	 */
	EDamageFilter Filter = EDamageFilter::All;

	/**
	 * ⭐ 这个触发器**已经触发过几次**（`CumulativeCount` 条件读它）。
	 *
	 * ⚠️ 与 `RemainingTriggers` 不是一回事：⭐ 那个是**还剩几次**，
	 *    这个是**已经几次** —— 「每生效 3 次 +5%」要的是后者。
	 */
	int32 FireCount = 0;

	/** ⚠️ 只服务于展示与「移除有益/有害」，⭐ **不参与功能判断** */
	bool bBeneficial = false;

	// --- ⭐ 数值 ---

	float Magnitude = 0.0f;

	/**
	 * ⭐⭐ **快照** —— ⚠️ 施加那一刻算死的值。
	 *
	 * ⚠️⚠️ 快照要**细化到每个变量**，不能给整个术式一个 `bSnapshot`：
	 *    ⭐ 同一个效果里，「伤害数值」可能施加时算死，
	 *       而「目标资格」每次触发才查。
	 * ⏳ 现在只放一个通用槽，🔗 7b 有真内容时再拆。
	 */
	TMap<FName, float> Snapshot;

	// --- ⭐ 触发 ---

	/** ⭐ 监听哪个节点 —— ⚠️ `Num` 表示不监听（纯被动修正） */
	EBattleEvent Trigger = EBattleEvent::Num;

	/** ⏳ 触发概率（1 = 必定）—— ⚠️ 掷它**必须走世界随机流** */
	float Probability = 1.0f;

	// --- ⭐ 生命周期 ---

	EExpireAnchor ExpireAnchor = EExpireAnchor::BattleEnd;

	/** ⭐ 锚在**谁**身上 —— ⚠️ `OwnerTurn*` 用 Owner，`SourceTurn*` 用 Source */
	FPersonHandle AnchorUnit;

	// --- ⭐⭐⭐ 三种计数**必须分开**（对参照 §3-六）------------------------
	//
	//   ⚠️⚠️ 参照原话：**「持续时间、触发次数、生效次数要分开。」**
	//      ⭐ 一个效果可以同时
	//        「持续到来源下次行动前 **+** 最多触发两次 **+** 每次另有概率」。
	//
	//   ⚠️ 这里原来只有一个 `RemainingUses`，⭐ 它把三件事压成了一件 ——
	//      ⭐⭐ 2026-09-20（R30）**已删除**，三个分开的计数接管了它。

	/** ⭐ 还能活几个锚点（配合 `ExpireAnchor`）。⚠️ -1 = 不看时间 */
	int32 RemainingRounds = -1;

	/** ⭐ 还能**尝试触发**几次。⚠️ -1 = 不限 */
	int32 RemainingTriggers = -1;

	/** ⭐ 还能**成功生效**几次。⚠️ -1 = 不限 */
	int32 RemainingEffects = -1;

	/**
	 * ⭐⭐ 触发时要跑的指令（`Category == Trigger` 才有）。
	 *
	 * ⚠️ 2026-09-20 执行器上线时加的 —— ⭐ 在那之前 `Dispatch()` 触发之后
	 *    **没有东西可执行**，那正是 🔗 旧 H-58 的形状。
	 * ⚠️⚠️ 里面**不会有**嵌套的 `AddTrigger` —— 加载校验已经挡掉了。
	 */
	TArray<FEffectOp> SubOps;

	/**
	 * ⚠️⚠️ 在**施加它的那个事件内部**，要不要立刻算掉一次计数。
	 *
	 * ⭐ 例：在「行动开始」事件里挂一个按行动开始计时的效果 ——
	 *    ⚠️ 不说清楚的话会出现**刚施加就到期**。
	 */
	bool bIncludeCurrentEvent = false;

	// --- ⭐ 冲突 ---

	/** ⭐ 同组的才互相冲突 */
	FName StackGroup;

	EStackPolicy StackPolicy = EStackPolicy::Independent;

	int32 StackCount = 1;

	// --- ⭐ 免疫与来源失效 ---

	/** ⭐ 目标身上有这些免疫标签之一，就**拒绝施加** */
	TArray<FName> ImmunityTags;

	/** ⚠️ 来源重伤之后，这个效果还留着吗 —— ⭐ 不同术式规则不同 */
	bool bPersistsAfterSourceWounded = true;

	bool IsValid() const { return Id != INDEX_NONE; }

	/** 存档（ER-6-11d d2-c） */
	friend FArchive& operator<<(FArchive& Ar, FEffectInstance& E)
	{
		Ar << E.Id << E.Source << E.Owner << E.SourceSkill << E.SourceEffectIndex << E.Category << E.Tags << E.Layer << E.Filter
		   << E.FireCount << E.bBeneficial << E.Magnitude << E.Snapshot << E.Trigger << E.Probability << E.ExpireAnchor << E.AnchorUnit
		   << E.RemainingRounds << E.RemainingTriggers << E.RemainingEffects << E.SubOps << E.bIncludeCurrentEvent << E.StackGroup
		   << E.StackPolicy << E.StackCount << E.ImmunityTags << E.bPersistsAfterSourceWounded;
		return Ar;
	}
};


// ---------------------------------------------------------------------------
// ⭐⭐ 控制 = **行动权限**，不是「跳过这个人」
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 怯战禁普攻会**间接**掐掉追击，⭐ 但**不能**实现成「禁用他的追击术式」。
 *
 * ⭐ 正确的依赖是：
 * ```
 * 普攻没发生 → 不产生 `BasicAttackCompleted` → 依赖它的追击没有触发机会
 * ```
 *
 * ⚠️ 即便某人不能行动，他**已经建立**的指挥 / 被动 / 持续效果**照旧生效** ——
 *    ⭐ 「混乱」删掉的是行动，不是他之前留下的东西。
 */
struct FActionRights
{
	bool bCanBasicAttack = true;
	bool bCanCastActive = true;
	bool bCanCompletePrepared = true;
	bool bCanCounterattack = true;
	bool bCanReceiveHealing = true;

	/** ⚠️ 暴走 / 挑衅会关掉它 —— ⭐ 他还能打，只是**不能自己挑**打谁 */
	bool bCanChooseOwnTarget = true;
};


// ---------------------------------------------------------------------------
// ⭐⭐ 目标干预：三个目标要分开记
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 「**原目标**受到攻击时」与「**实际承伤者**受到伤害时」
 *    是两个不同的触发条件 —— ⭐ 只记一个的话它们会被错误地混为一谈。
 *
 * ```
 * OriginalTarget   ⭐ 攻击者本来要打谁
 * SelectedTarget   ⭐ 经过挑衅 / 暴走等**改选**之后打谁
 * DamageReceiver   ⭐⭐ 经过**援护**重定向之后，伤害实际落在谁身上
 * ```
 */
struct FDamageRouting
{
	FPersonHandle OriginalTarget;
	FPersonHandle SelectedTarget;
	FPersonHandle DamageReceiver;

	/** ⭐ 没有任何干预时三者相同 */
	static FDamageRouting Direct(FPersonHandle Target)
	{
		return FDamageRouting{ Target, Target, Target };
	}
};

/**
 * ⚠️ 伤害为 0 可能来自**好几种**原因 —— ⭐ 后续触发条件要分得清。
 */
enum class EZeroDamageReason : uint8
{
	NotZero = 0,
	Intercepted,   // ⭐ 被规避拦下
	Mitigated,     // 被减伤压到 0
	NoTroopsLeft,  // 目标已经没兵
	Immune,        // 特殊免疫
	Num
};


// ---------------------------------------------------------------------------
// ⭐⭐ 战斗内的效果容器
// ---------------------------------------------------------------------------
/**
 * ⚠️ **一场仗一个**，打完就析构 —— ⭐ 不进 `FPerson`、不进存档。
 *
 * ⚠️⚠️ 遍历必须**确定性**：内部按施加顺序（`Id` 递增）存数组，
 *    ⭐ 不用 `TMap` 遍历（哈希序会让同一场仗算两遍结果不同，**且不报错**）。
 */
class XWCORE_API FBattleEffects
{
public:
	/**
	 * ⭐⭐ 施加一个效果 —— ⚠️ 走完整的施加流程：
	 *
	 * ```
	 * 目标合法 → 免疫检查 → 冲突检查（叠加/覆盖/拒绝）→ 创建或更新
	 * ```
	 *
	 * ⚠️ 概率判定**不在这里** —— ⭐ 那是调用方（术式）的事，
	 *    这样「发动了但没施加成功」和「压根没发动」才分得开。
	 *
	 * @return 实例 Id；⚠️ `INDEX_NONE` = 被免疫或被拒绝
	 */
	int32 Apply(FEffectInstance Effect);

	/** ⭐ 按过滤器移除 —— ⚠️ 与**免疫**是两回事（移除不阻止之后再被施加） */
	int32 Remove(TFunctionRef<bool(const FEffectInstance&)> Filter);

	/** ⭐ 这个人身上现在有哪些效果（⚠️ 按施加顺序，确定性） */
	void GetEffectsOn(FPersonHandle Person, TArray<const FEffectInstance*>& Out) const;

	/** ⭐⭐ 这个人现在**能做什么** —— 由所有 `ActionRestriction` 效果汇总 */
	FActionRights GetRights(FPersonHandle Person) const;

	/** ⭐ 他免疫这些标签里的任何一个吗 */
	bool IsImmuneTo(FPersonHandle Person, const TArray<FName>& Tags) const;

	/**
	 * ⭐⭐ 在某个节点派发 —— ⚠️ 触发器在这里执行。
	 *
	 * ⚠️⚠️ **递归边界**：子事件能不能再触发同一个效果，
	 *    ⭐ 由效果自己说了算；⚠️ 全局深度限制**只是程序保护，不能代替规则**。
	 *
	 * @return 触发了几次
	 */
	/**
	 * ⭐⭐ 派发一个事件节点。
	 *
	 * ⚠️⚠️ `Ctx` 传了才会**真的执行** —— ⭐ 不传就只是走一遍监听器、
	 *    数一数有几条本该触发（⏳ 那是 7a 到 R26 之间的行为）。
	 *    ⭐⭐ 传了之后，命中的触发器会跑自己的 `SubOps`。
	 *
	 * @param Ctx ⭐ 执行上下文；⚠️ `nullptr` = 只数不跑
	 */
	int32 Dispatch(FXWWorld& World, EBattleEvent Event, FPersonHandle Actor,
		const struct FEffectContext* Ctx = nullptr);

	/** ⭐ 结算到期 —— ⚠️ 在对应节点调一次 */
	int32 ExpireAt(EExpireAnchor Anchor, FPersonHandle AnchorUnit);

	/** ⚠️ 来源重伤了 —— ⭐ 不保留的那些要清掉 */
	int32 OnSourceWounded(FPersonHandle Source);

	/**
	 * ⭐ 身上有没有某个状态。
	 *
	 * ⚠️ 支持 `基名.来源` —— ⭐ 查 `燃烧` 能查到 `燃烧.克图格亚`；
	 *    ⚠️ 而查 `燃烧.克图格亚` **只**认那一个（克图格亚主技能靠这个分自己点的火）。
	 */
	bool HasStatus(FPersonHandle Person, FName Tag) const;

	/**
	 * ⭐⭐ **花掉** N 层某状态 —— ⚠️ 与 `Remove` 不是一回事。
	 *
	 * ⭐ 层数减到 0 才真的移除；⏳ 移除时该记 `EExpireReason::UsesExhausted`
	 *    （🔗 退出原因还没接进来）。
	 * @return 实际花掉几层
	 */
	int32 ConsumeStacks(FPersonHandle Person, FName Tag, int32 Stacks);

	/** 某人身上某状态一共几层（没有 = 0；第 4 步 4e-2b2「至少 N 层」） */
	int32 GetStacks(FPersonHandle Person, FName Tag) const;

	/**
	 * 指定术式的加成（千门洞开处；4e-2b2）：挂的时候记了是哪条术式（标签里有那条术式的 Id、`ForSkill`），只对那条有效，持有人下一次行动完就用掉。
	 * `MarkSkillFired`：那条术式这次真的发动了，记下来（下次挑多挑一条）；`SpendSkillBoosts`：持有人这次行动完，他身上的都用掉
	 */
	void MarkSkillFired(FPersonHandle Person, FName SkillId);
	void SpendSkillBoosts(FPersonHandle Person);

	/** ⭐ 拿到某个效果实例（执行器要读它的 `SubOps`） */
	const FEffectInstance* FindById(int32 Id) const;

	/** 可写的按 Id 找（叠加规则刷新旧效果用；ER-6-11g c3b） */
	FEffectInstance* FindMutable(int32 Id);

	// --- ⭐⭐⭐ 常驻修正的读取口（2026-09-20 R29，🔗 旧 H-68）------------------
	//
	//   ⚠️⚠️ 在这一组之前，七个 `Modify*` 动词**挂上了实例但没人读** ——
	//      ⭐ 症状是「术式发动了、日志也有，但数字没变」。
	//
	//   ⭐⭐ 按 `EModifierLayer` 分三层算，⚠️ 参照 §2-7 点名这三种**不能混**：
	//      加法层同层相加、乘法层逐条连乘、取强层同组只留最强的一条。

	/**
	 * ⭐ 某一类修正的**合计乘数**（1.0 = 没有任何修正）。
	 *
	 * @param Category  `DamageModifier` / `HealingModifier` / `AttributeModifier`
	 * @param Direction 只在伤害类上有意义：`Dealt` 造成 / `Taken` 受到
	 * @param Filter    只认哪一种伤害；⭐ `All` 的修正对每一种都算
	 */
	float GetModifierMultiplier(FPersonHandle Person, EEffectCategory Category,
		EEffectDirection Direction = EEffectDirection::Any,
		EDamageFilter Filter = EDamageFilter::All, EDamageFilter AlsoFilter = EDamageFilter::Num, FName FromSkill = NAME_None) const;

	/** ⭐ 四维上挂着的加值 —— ⚠️ 百分比与点数分开返回 */
	void GetAttributeBonus(FPersonHandle Person, EAttribute Attribute,
		float& OutFlat, float& OutPercent) const;

	/** ⭐ 无视目标某属性的比例（0 ~ 1）—— ⚠️ 多条取**最大**，不叠加 */
	float GetIgnoreAttributeRatio(FPersonHandle Person, EAttribute Attribute,
		EDamageFilter Filter) const;

	/** ⭐ 距离加值。`Which`：`AttackRange` / `SkillRange` */
	int32 GetRangeBonus(FPersonHandle Person, FName Which) const;

	/** ⭐ 施加状态时额外延长几回合（「停滞」）；写了只认追击术式的（装备词条，6g-2）只在 bPursuit 时算 */
	int32 GetStatusDurationBonus(FPersonHandle Person, bool bPursuit) const;

	/**
	 * ⭐⭐ **引爆**某条持续伤害：把它**没烧完的部分**一次性算出来并移除它。
	 *
	 * ⚠️ 返回的是**剩余伤害率总和**（`Magnitude × 剩余回合`），
	 *    ⭐ 不是伤害值 —— 伤害值要过一遍伤害公式。
	 */
	float DetonateRemaining(FPersonHandle Person, FName Tag, FPersonHandle OnlySource = FPersonHandle(), FName OnlySkill = NAME_None);

	int32 Num() const { return Effects.Num(); }
	void Reset() { Effects.Reset(); NextId = 0; }

	/**
	 * 一个世界回合过去（ER-6-11d d2-c）：剩余回合 > 0 的减 1，减到 0 就移除；-1（常驻）不动。
	 * 「2 回合」= 挂上那一回合与下一回合都在，第二次结算时移除。
	 * @return 移除了几条
	 */
	int32 TickRounds();

	/** 这个人身上的全部移除（死了）；返回移除了几条 */
	int32 RemoveAllOn(FPersonHandle Person);

	/**
	 * 发动率加成（ER-6-11g c5b）：身上「修改发动率」之和（× 层数）。Kind = 这条术式是主动还是追击；
	 * bHasDamage = 这条带伤害（只算带伤害的加成要它）；bConsume = 真的在掷，「用一次就没」的扣掉
	 */
	float GetSkillChanceBonus(FPersonHandle Person, FName SkillId, ESkillKind Kind, bool bHasDamage, bool bConsume);

	/** 本术式伤害率加成（ER-6-11g c5b）：挂在这人身上、来源是这条术式的「修改伤害率」之和（× 层数），按攻击 / 策略筛 */
	float GetSkillRateBonus(FPersonHandle Person, FName SkillId, bool bStrategy) const;

	/** 规避（ER-6-11g c3b）：身上有就扣一次（扣完移除），返回 true = 这一下伤害作废 */
	bool ConsumeEvade(FXWWorld& World, FPersonHandle Person);

	/** 带次数的伤害修正：作用到了一下伤害（方向、类型或来源对得上），扣一次，扣完移除（ER-6-11g c3b） */
	void ConsumeCountedModifiers(FPersonHandle Person, EEffectDirection Direction, EDamageFilter Kind, EDamageFilter Source);

	/** 递减的「受到伤害」修正：挨一下，数值按 Snapshot「Decay」往 0 退，退到 0 移除（ER-6-11g c3b） */
	void DecayOnHit(FPersonHandle Person, EDamageFilter Kind, EDamageFilter Source);

	/** 全部实例（按挂上的先后） */
	const TArray<FEffectInstance>& GetAll() const { return Effects; }

	/** 正在跑子指令的触发器（防自己触发自己；不进存档；ER-6-11g c3a） */
	TSet<int32> FiringIds;

	friend FArchive& operator<<(FArchive& Ar, FBattleEffects& B)
	{
		Ar << B.Effects << B.NextId;
		return Ar;
	}

private:
	/** ⚠️ 数组而不是 TMap —— ⭐ 遍历顺序 = 施加顺序 = 确定性 */
	TArray<FEffectInstance> Effects;

	int32 NextId = 0;

	/** ⚠️⚠️ 防止「伤害 → 追加伤害 → 再触发自己」无限递归的**程序兜底** */
	int32 DispatchDepth = 0;
	static constexpr int32 MaxDispatchDepth = 8;
};
