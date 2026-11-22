// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/SkillOpTypes.h"

/**
 * ============================================================================
 * ⭐⭐⭐ 效果指令表（2026-09-20，阶段 7b-3）
 * ============================================================================
 *
 * ⭐ 一条术式 = **一串 `FEffectOp`**。用户 2026-09-20 在三个表示法里选了
 *    **甲 · 指令表**（另两个是「参数化模板」与「一条术式一个 C++ 函数」）。
 *
 * ⚠️⚠️ **为什么不是那两个**：
 *   - 参数化模板：18 条底子里至少 5 条塞不进任何一个干净的模板；
 *   - 一术式一函数：⭐⭐ 与表驱动**直接冲突** ——
 *     途径表搬进 JSON 之后效果还留在代码里，「不写死在代码里」就只做了一半。
 *
 * 【⚠️ 这些表**不是拍出来的**】
 *
 *   ⭐ 每一项都是把 **18 条术式（9 主技能 + 9 领域）逐条翻到 op 级**
 *      逼出来的，⚠️ 翻译过程与九个缺口记在
 *      `docs/进行中/系统重构/效果指令表.md` §7 / §8。
 *   ⭐⭐ 另有四项是**回头读**
 *      `docs/进行中/系统重构/参照-率土之滨战斗系统拆解.md` 才补上的
 *      （修正层 / 伤害过滤 / 无视属性 / 触发器计数单位）—— 见各处注释。
 *
 * 【⭐ 正文在哪】
 *
 *   效果指令表      `docs/进行中/系统重构/效果指令表.md`
 *   建模依据        参照拆解 第 2 部分 §7 §9 §13、第 3 部分 §三 §十三
 *
 * 【代码怎么分】
 *
 *   词汇（枚举）    `Entity/SkillOpTypes.h`
 *   指令与校验      本文件
 *   一行一条的构造器 `Entity/SkillOpBuilders.h`（`XWOps::`，现在没有调用者）
 * ============================================================================
 */


/**
 * ⭐ 一条 op 挂**两个**条件，**与**关系（缺口 ③，用户 2026-09-20 确认）。
 *
 * ⚠️⚠️ **故意不做「或」** —— ⭐ 一旦有了「或」，下一步就是括号和优先级，
 *    而那时它已经是一门表达式语言了。⭐⭐ 真需要「或」的时候，**写两条 op**。
 */
struct FOpCondition
{
	EOpCondition Kind = EOpCondition::None;
	float Value = 0.0f;
	FName Tag;

	/** ⭐ 取反（缺口 ⑤：克图格亚主技能的「若目标**未**处于燃烧」） */
	bool bNegate = false;

	/** 只认同一个施法者用同一条术式挂上的那份（「本术式的燃烧」；ER-6-11g c2） */
	bool bSameSkill = false;

	bool IsSet() const { return Kind != EOpCondition::None; }

	friend FArchive& operator<<(FArchive& Ar, FOpCondition& C)
	{
		Ar << C.Kind << C.Value << C.Tag << C.bNegate << C.bSameSkill;   // bSameSkill：ER-6-11g c2 —— 49 → 50
		return Ar;
	}
};


// ---------------------------------------------------------------------------
// ⭐⭐⭐ 一条指令
// ---------------------------------------------------------------------------
/**
 * ⚠️ 字段不少（18 个），⭐ 但**每一个上面都有至少一条术式点名要它** ——
 *    没有一个是「以后可能用得上」加的。缺口与出处见
 *    `docs/进行中/系统重构/效果指令表.md` §8。
 */
struct FEffectOp
{
	EEffectVerb Verb = EEffectVerb::None;
	EOpTarget   Target = EOpTarget::EnemySingle;

	/** ⭐ 两个条件，**与**关系 */
	FOpCondition Cond[2];

	EMagnitudeSource Source = EMagnitudeSource::Literal;
	float Magnitude = 0.0f;

	EValueGrowth  Growth = EValueGrowth::None;
	EGrowthTarget GrowthTarget = EGrowthTarget::Magnitude;
	float GrowthStep = 0.0f;

	/** ⭐ `PerNTriggers` 的那个 N */
	int32 GrowthEvery = 1;

	/** ⭐ `PerTroopsLostStep` 的档距（例：0.10 = 每低 10% 一层） */
	float GrowthRatioStep = 0.0f;

	/** ⚠️ 0 = 不封顶（持续至战斗结束） */
	int32 MaxStacks = 0;

	/**
	 * ⭐⭐ 次数 / 目标数 / 持续回合。
	 *
	 * ⚠️⚠️ **离散量，三档投射一律按 100% 给**（用户 2026-09-20 定）——
	 *    ⭐ 回合数 × 0.5 = 1.5 回合，取整后三档很可能同值，
	 *       ⭐⭐「看起来缩了其实没缩」比「没缩」更糟。
	 */
	int32 Count = 1;

	/** 状态名 / 属性名 / 效果组名 */
	FName Tag;

	/**
	 * ⭐ **本术式叫什么** —— ⚠️⚠️ 只有 `Recast` 用，用来**排同名**。
	 *
	 * ⭐⭐ 用户 2026-09-20 定的那条规则：「不能选中与**本术式**同名的术式」。
	 * ⚠️ 不排的话，两个犹格·索托斯途径的人对打会 A 选 B、B 又选回 A —— **无限递归**。
	 * ⏳ 由术式发动层在 `CastSkill` 里填。
	 */
	FString SourceSkillName;

	/** ⭐ 冲突分组 —— ⚠️ 同组按 `Layer` 的规则合并 */
	FName StackGroup;

	EModifierLayer Layer = EModifierLayer::Additive;
	EDamageFilter  Filter = EDamageFilter::All;

	EOpFlags Flags = EOpFlags::None;

	/**
	 * 这一条吃哪一维（ER-6-11d d2-b）。None = 不缩放。
	 * D 级常见「削弱部分：力量（对抗）」——同一条术式里只有削弱那条缩放，所以缩放挂在指令上。
	 */
	EScalingAttribute Scaling = EScalingAttribute::None;

	/** 对抗缩放：看施法者与目标的差值（`GetContestedScale`）；否则只看施法者（`GetAttributeScale`） */
	bool bContested = false;

	// --- ⭐ 只有 `AddTrigger` 用 -----------------------------------------

	/** ⚠️ 监听哪个节点（值域是 `EBattleEvent`，⭐ 这里存 uint8 避免反向依赖） */
	uint8 ListenEvent = 0xFF;

	ETriggerCountUnit CountUnit = ETriggerCountUnit::PerDamageEvent;
	ETriggerConsume   Consume = ETriggerConsume::OnSuccess;

	/** ⚠️ 触发器里跑的指令。⭐⭐ **它里面不许再有 `AddTrigger`** */
	TArray<FEffectOp> SubOps;

	/**
	 * 持续伤害每次跳之前先掷的几率（ER-6-11g c2，`每跳几率`）；1 = 必跳。施加状态时抄进实例的 `Probability`。
	 * ⚠️ `SubOps` 在不同动作上意思不同：挂触发器 = 触发后；施加持续伤害 = 每跳之后；造成伤害 / 引爆 / 恢复 = 对这个目标成功之后。
	 */
	float TickChance = 1.0f;

	/** 伤害修正：持有人每挨一下伤害，数值按原值的这个比例往 0 退，退到 0 移除（`每受一次少`；ER-6-11g c3b） */
	float DecayPerHit = 0.0f;

	/** 次数（ER-6-11g c3c 从 MaxStacks 拆出来）：挂触发器 = 最多触发几次；规避 = 免几次；伤害修正 = 作用几下就没；0 = 不限 */
	int32 Uses = 0;

	/** 次数掷骰的上限（`次数` 写 `[1, 2]`；ER-6-11g c4）：0 = 不掷，就是 Uses */
	int32 UsesMax = 0;

	/** 伤害率随机区间的上限（`数值` 写 `[0.8, 1.6]`；ER-6-11g c5b）：0 = 不掷，就是 Magnitude */
	float MagnitudeMax = 0.0f;

	/** 随机挑人的距离（`挑人距离`；ER-6-11g c5b）：0 = 用术式距离（没有就用攻击距离） */
	int32 PickRange = 0;

	/** 叠层时一次加几层（`加几层`；ER-6-11g c3c）。叠层上限用 `MaxStacks`（0 = 不叠层） */
	int32 AddStacks = 1;

	/** 被动触发器的血线（`血线`，神性占上限的比例，如 0.9）：每条线每场交战只在首次跌破时触发一次（ER-6-11g c3c） */
	TArray<float> HpLines;

	bool IsValid() const { return Verb != EEffectVerb::None; }

	/** 存档（ER-6-11d d2-c：术式挂在人身上的状态跨世界回合保留，触发器里带着指令） */
	friend FArchive& operator<<(FArchive& Ar, FEffectOp& O)
	{
		Ar << O.Verb << O.Target << O.Cond[0] << O.Cond[1] << O.Source << O.Magnitude
		   << O.Growth << O.GrowthTarget << O.GrowthStep << O.GrowthEvery << O.GrowthRatioStep
		   << O.MaxStacks << O.Count << O.Tag << O.SourceSkillName << O.StackGroup << O.Layer << O.Filter
		   << O.Flags << O.Scaling << O.bContested << O.ListenEvent << O.CountUnit << O.Consume << O.SubOps
		   << O.TickChance     // ER-6-11g c2 —— 49 → 50
		   << O.DecayPerHit    // ER-6-11g c3b —— 50 → 51
		   << O.Uses << O.AddStacks << O.HpLines   // ER-6-11g c3c —— 51 → 52
		   << O.UsesMax   // ER-6-11g c4 —— 52 → 53
		   << O.MagnitudeMax << O.PickRange;   // ER-6-11g c5b —— 53 → 54
		return Ar;
	}
};

/**
 * ⭐⭐ 校验一串 op。⚠️ **加载途径表时就要跑** ——
 *    参照 §十三：递归边界是**战斗规则**，不能靠运行时深度限制兜底。
 *
 * @return 通过返回 true；⚠️ 失败时 `OutWhy` 说明哪一条、为什么
 */
XWCORE_API bool ValidateEffectOps(const TArray<FEffectOp>& Ops, FString& OutWhy);
