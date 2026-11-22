// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 效果指令的词汇：术式类型、目标群体、动词、目标、条件、数值来源与增长、修正层、伤害过滤、
 * 造成 / 受到、触发器计数单位与扣次时机、指令位标志。
 * 指令本身（`FOpCondition`、`FEffectOp`）与校验在 `Entity/SkillOps.h`。
 */


/** ⭐ 四种战法类型 —— ⚠️ 与率土一一对应（指挥在本作叫**领域**） */
enum class ESkillType : uint8
{
	Command = 0,   // 指挥 → ⭐ 本作的「领域」，⚠️ 只有天使阶及以上才有
	Active,        // 主动
	Passive,       // 被动
	Pursuit,       // 追击

	Num
};



/** ⭐ 术式打谁 */
enum class ETargetGroup : uint8
{
	Self = 0,      // 自己
	AllySingle,    // 我军单体
	AllyGroup,     // 我军群体
	EnemySingle,   // 敌军单体
	EnemyGroup,    // 敌军群体
	AttackTarget,  // ⭐ 攻击目标 —— 追击专用，跟着普攻走

	Num
};


// ---------------------------------------------------------------------------
// ⭐⭐ 动词（15 个）
// ---------------------------------------------------------------------------
/**
 * ⭐ 参照拆解 §13 给的基础操作是 9 个：
 *    `DealDamage / Heal / ModifyAttribute / ApplyStatus / RemoveStatus /
 *     ModifyMorale / GrantExtraBasicAttack / RepeatSkill / RegisterTrigger`
 *
 * ⚠️ 本作**去掉 `ModifyMorale`** —— 没有士气（六条自觉分岔之一）。
 * ⭐ 另外拆开/补上七个，每一个都有术式点名要它（见括号）。
 */
enum class EEffectVerb : uint8
{
	None = 0,

	/** 造成伤害。⚠️ 物理 / 策略由 `Flags` 的 `IsStrategy` 区分 */
	Damage,

	/** 恢复兵力 */
	Heal,

	/** 施加状态（混乱 / 燃烧 / 规避 / 避锐…） */
	ApplyStatus,

	/** 移除效果。⚠️⚠️ 参照 §十二：免疫 / 净化 / 移除增益**不能共用一个函数** */
	RemoveStatus,

	/** ⭐ **花掉** N 层某状态 —— ⚠️ 与移除不同（不熄薪火堂的避锐） */
	ConsumeStatus,

	/** ⭐ 立即引爆某状态的**剩余**伤害（克图格亚主技能） */
	DetonateStatus,

	/** 改四维（点数或百分比） */
	ModifyAttribute,

	// --- ⚠️⚠️ 下面四个**不能合并成一个 `DamageBonus`** ---
	//
	//   ⭐ 参照拆解 §7 点名：至少要区分
	//      「增加攻击属性 / 降低目标防御 / 无视部分防御 / 增加伤害率 /
	//        提高造成的伤害 / 提高目标受到的伤害 / 降低受到的伤害 /
	//        修改特定伤害分量」八种。
	//   ⚠️ 合并之后**运算顺序就没法表达了** —— 原防御 200、减防 50、无视 50%：
	//      先减防 (200−50)×0.5 = 75，先无视 200×0.5−50 = 50，**差 50%**。

	/** 改「**造成**的伤害」 */
	ModifyDamageDealt,

	/** 改「**受到**的伤害」 */
	ModifyDamageTaken,

	/**
	 * ⭐ 改「**受到**的恢复效果」（达贡的异化「抖擞」）。
	 *
	 * ⚠️ 2026-09-20 翻 27 条异化时补的 —— ⭐ `EEffectCategory` 里早就有
	 *    `HealingModifier` 这一类，⚠️ 但**没有对应的动词**。
	 * ⏳ 对称的 `ModifyHealingDone` **没加** —— 现在没有一条内容要它。
	 */
	ModifyHealingTaken,

	/**
	 * ⭐ 改**自身施加的状态**的持续回合数（现在只有装备词条 `Affix.LongControl` 用：追击术式施加的控制多 1 回合）。
	 *
	 * ⚠️⚠️ 它改的不是某一个状态实例，是**以后施加的每一个** ——
	 *    ⭐ 所以它是一条常驻修正，不是一次性操作。
	 */
	ModifyStatusDuration,

	/**
	 * ⭐ **无视目标百分之几的某属性**（`Tag` 说哪个属性）。
	 *
	 * ⚠️⚠️ 这一个是**回头读参照 §7 才补的** —— 我的第一版表里没有它，
	 *    ⭐ 而犹格·索托斯的异化「颖悟」（造成的策略伤害无视目标 10% 的智力）
	 *       已经落在 `GodContent.cpp` 里了，⚠️ 没它就翻译不出来。
	 */
	IgnoreAttribute,

	/** 改攻击距离 / 术式距离（`Tag` 区分） */
	ModifyRange,

	/**
	 * ⭐⭐ 在某事件上挂一串 `SubOps`。
	 *
	 * ⚠️⚠️ **唯一会递归的动词** —— ⭐ `SubOps` 里再出现 `AddTrigger` 必须在
	 *    **加载途径表时就拒绝**。⚠️ `FBattleEffects::MaxDispatchDepth`
	 *    是**运行时兜底**，参照 §十三 明说：
	 *    「全局递归深度限制只能作为程序保护，**不能代替战斗规则**」。
	 */
	AddTrigger,

	/** 反击（ER-6-11g c3c，用户定：全作只有「反击」一个词条）：持有人对目标打一下，按攻击算，伤害来源 = 反击 */
	Counter,

	/** 普攻（ER-6-11g c4，用户定：原文「攻击」不带伤害率 = 普攻）：施法者对目标打一次完整的普攻（援护、反击、普攻完成、追击都照常） */
	BasicAttack,

	/**
	 * 随机挑人（ER-6-11g c5a）：在术式距离内随机挑一个人，对他跑子指令（子指令里「被伤害者」= 他，「第几下」= 第几次）；
	 * 重复 `次数` 次，每次各自挑、可能挑到同一个人。目标写「敌军群体」= 挑敌人，「任意一人」= 自己以外任意一人
	 */
	PickRandom,

	/** 修改发动率（ER-6-11g c5b）：直接加百分点；伤害类型写「主动术式 / 追击术式」只管那一类，可写只算本术式 / 只算带伤害的 */
	ModifySkillChance,

	/** 修改伤害率（ER-6-11g c5b）：只加到挂它的那条术式自己的伤害率上，伤害类型可写攻击 / 策略 */
	ModifySkillRate,

	/**
	 * 让友方出手（ER-6-11g c5c）：在 `挑人距离` 内挑 `属性` 最高的另一个友方（不含自己），
	 * 由他对他攻击距离内最近的两个敌人各打一下（数值 = 伤害率，按攻击）
	 */
	AllyAttack,

	/** 发动术式（ER-6-11g c6）：施法者当场发动 `Tag` 那条术式（不掷几率、跳过准备），目标 = 这条指令的目标（三环连计） */
	CastSkill,

	/** 借术（ER-6-11g c6）：从 `挑人距离` 内自己以外所有人（敌我）身上已接好的主动术式里随机抽一条（不含同名），当场发动（奇门借术） */
	Borrow,

	// --- 第 4 步 4e-2b2（神赐领域）---

	/** 当场跳一次（劫火燎原野）：目标身上 `Tag` 那条持续伤害（没写 = 刚挂上的那一种）立刻多结算一跳，剩余回合不变 */
	TickStatus,

	/** 重放刚发动的术式（回响万门廊）：「伤害来源」以施法者身份把刚发动的那条主动术式再发动一次（不掷几率、跳过准备），数值 × `数值` */
	RecastFired,

	/** 挑友方术式（千门洞开处）：领域距离内友方（含自己）装着的主动术式里随机挑 `次数` 条（施法者身上有 `Tag` 标记就多挑一条并去掉标记），对每条跑子指令（「被伤害者」= 持有人） */
	PickAllySkills,

	/** 对范围内每个人各跑一次（迅者噬血场）：领域距离（或 `挑人距离`）内自己以外每个站着的人（敌我都算），以他为「被伤害者」跑子指令 */
	ForEachInRange,

	/** 挡掉（定命审判庭）：「被挂控制之前」触发的，取消这次施加 */
	BlockStatus,

	/** 恐惧 + `Value`（负数 = 退恐惧，心气跟着升；望风而降的恐慌、悬权而动提升友军心气；第一版落地 L7b） */
	AddTerror,

	Num
};

XWCORE_API const TCHAR* GetEffectVerbId(EEffectVerb Verb);   // 英文 Id（日语版 T-1a）


// ---------------------------------------------------------------------------
// ⭐ 目标（13 个）
// ---------------------------------------------------------------------------
/**
 * ⭐ 前六个与 `ETargetGroup` 一一对应（术式自己的目标群体），
 *    ⚠️ 后七个是 op 级的**选择器** —— 参照 §4：
 *    「用目标筛选器，不要只存『打两个人』」。
 */
enum class EOpTarget : uint8
{
	Self = 0,
	AllySingle,
	AllyGroup,
	EnemySingle,
	EnemyGroup,

	/** ⭐ 本次普攻打的那个人（追击术式用） */
	AttackTarget,

	/** ⭐ 触发目标的**相邻位**（黄衣回音剧场、克图格亚主技能） */
	Adjacent,

	/** ⭐ 某属性最高的一个 —— `Tag` 说哪个属性 */
	HighestAttribute,

	/** ⭐ 兵力最低的一个 */
	LowestTroops,

	/** ⭐ **伤害来源** —— ⚠️ 打人的那一个（深潜之相的反击） */
	TriggerSource,

	/**
	 * ⭐⭐ **被打的那一个** —— ⚠️ 与 `TriggerSource` 是两回事。
	 *
	 * ⚠️⚠️ 2026-09-20 翻异化时逮到的：R23 翻「凝视寂灭野」时我**用错了**
	 *    `TriggerSource` —— ⭐ 原文是「已行动的敌军受到伤害后，令**目标**属性下降」，
	 *    那个「目标」是**挨打的敌人**，不是打他的人。
	 *    ⭐⭐ 没有这个目标项，那条领域会去削自己人。已改。
	 */
	TriggerTarget,

	// --- ⚠️ 位序目标：缺口 ④，伊塔库亚主技能逼出来的 ---
	//
	//   ⭐ 率土原文打「敌方**大营**」，本作站位是前 / 中 / 后。
	EnemyFront,
	EnemyMiddle,
	EnemyBack,

	/** 自己以外任意一人（随机挑人用；ER-6-11g c5a） */
	AnyOther,

	/** 术式距离内最远的敌人（焚仓火计；ER-6-11g c6） */
	FarthestEnemy,

	/** 攻击距离外、术式距离（或挑人距离）内最近的两个敌人（雪刃近身；ER-6-11g c6） */
	BeyondAttackRange,

	/** 神性最高的一个敌人（千钧石缚庭；第 4 步 4e-2b1） */
	HighestTroops,

	/** 神性占上限比例最低的一个友方（定命审判庭；第 4 步 4e-2b2） */
	LowestTroopsRatio,

	/** 术式距离内最近的敌人（贴身斩；第 4 步 4f-1） */
	NearestEnemy,

	/** 术式距离内某项属性（`Tag`）最高的一个友方，不含自己（统帅号令；第 4 步 4f-2） */
	AllyHighestAttribute,

	/** 某项属性（`Tag`）最低的一个敌人（弱点猎杀；第一版落地 L5e） */
	LowestAttribute,

	Num
};

XWCORE_API const TCHAR* GetOpTargetId(EOpTarget Target);   // 英文 Id（日语版 T-1a）


// ---------------------------------------------------------------------------
// ⭐ 条件（10 个）
// ---------------------------------------------------------------------------
enum class EOpCondition : uint8
{
	None = 0,

	/** 概率。⚠️⚠️ 掷它**必须走 `World.GetRandom(EXWRandom::Effects)`** */
	Chance,

	/** 第 N 回合**起** */
	RoundAtLeast,

	/** **前** N 回合 */
	RoundAtMost,

	/** 目标身上有某状态（`Tag`） */
	TargetHasStatus,

	/** 自己身上有某状态（`Tag`） */
	SelfHasStatus,

	/** 自身某属性（`Tag`）高于场上所有人 */
	AttributeHighest,

	/** 兵力低于上限的某比例 */
	TroopsBelowRatio,

	/** 累计次数达到 N */
	CumulativeCount,

	/** ⭐ 目标**本回合已经行动过**（凝视寂灭野） */
	TargetHasActed,

	/** 触发它的那一下是某类伤害（`Tag` = 伤害类型中文名：攻击 / 策略 / 普攻 / 反击 / 主动术式 / 追击术式 / 持续伤害；ER-6-11g c3a） */
	TriggerDamageIs,

	/** 随机挑人的第几下（`Value`，从 1 起；ER-6-11g c5a） */
	RepeatIs,

	/** 目标是施法者的敌人（取反 = 友方；ER-6-11g c5a） */
	TargetIsEnemy,

	/** 这个触发器这是第 N、2N、3N…次（`Value` = N；配合「没掷中也算次数」；ER-6-11g c5c） */
	EveryNth,

	/** 伤害来源离施法者不超过 N 格（`Value`；ER-6-11g c5c） */
	SourceWithin,

	/** 这次发动中这个人已被打中至少 N 次（恩威并施；ER-6-11g c6） */
	HitThisCastAtLeast,

	/** 触发器二选一掷到的是第几支（`Value` = 1 / 2；ER-6-11g c6） */
	BranchIs,

	/** 施法者自身攻击距离大于 N（取反 = 不大于；雪刃近身；ER-6-11g c6） */
	AttackRangeAbove,

	/** 这次术式选中的第一个目标智力低于施法者（三环连计；ER-6-11g c6） */
	ChosenIntLower,

	/** 这次术式选中的第一个目标身上有某状态（`Tag`；三环连计；ER-6-11g c6） */
	ChosenHasStatus,

	/** 目标的智力比施法者低（千创不朽庭；第 4 步 4e-2b1） */
	TargetIntLower,

	/** 目标身上 `Tag` 至少 `Value` 层（烙罪祭火坛、千叠浪回廊；第 4 步 4e-2b2） */
	StacksAtLeast,

	/** 施法者身上 `Tag` 至少 `Value` 层（迅者噬血场、千叠浪回廊；4e-2b2） */
	SelfStacksAtLeast,

	/** 「被伤害者」的敏捷比施法者低（迅者噬血场：对范围内每个人各跑一次时；4e-2b2） */
	OtherAgiLower,

	/** 施法者自己的神性低于上限的 `Value`（绝境反扑；第 4 步 4f-2） */
	SelfTroopsBelowRatio,

	/** 「被伤害者」的神性比例比施法者低（伺机猎杀；4f-2） */
	OtherRatioLower,

	/** 触发它的那条主动术式是要准备的（战术大师；4f-2） */
	TriggerSkillPrepared,

	/** 这次术式选中了至少 `Value` 个目标（战戟风暴；4f-2） */
	ChosenAtLeast,

	/** 交战第 From ~ Until 回合（`Value` = From × 100 + Until；同时写 FromRound 与 UntilRound 时只占一个条件位；穷追猎场，第 4 步 4f-3） */
	RoundBetween,

	/** 目标不是施法者自己（远射高塔「友军」；4f-3） */
	NotSelf,

	/** 「伤害来源」身上有某状态（`Tag`；挑衅之盾：受到嘲讽中的人的伤害；L5e） */
	SourceHasStatus,

	/** 施法者自己的心气 ≥ `Value`（胜负先征；第一版落地 L7b，心气 0~100 代替率土的士气） */
	SelfMoraleAtLeast,

	/** 目标的心气比施法者低（望风而降、激水之疾；L7b） */
	TargetMoraleLower,

	/** 目标是施法者身边（`ZoneRadius` 格内）本方心气最高的（悬权而动；L7b） */
	MoraleHighestAlly,

	Num
};


// ---------------------------------------------------------------------------
// ⭐ 数值来源（5 个）
// ---------------------------------------------------------------------------
/**
 * ⚠️ 这张表是翻到「黄衣回音剧场」才发现非有不可的 ——
 *    ⭐ 它要「**触发它的那次伤害**的 15%」，而 `Magnitude` 只能存常数。
 */
enum class EMagnitudeSource : uint8
{
	/** 就是 `Magnitude` 这个数 */
	Literal = 0,

	/** ⭐ 触发它的那次伤害的百分比（黄衣回音剧场） */
	PercentOfTriggerDamage,

	/** ⭐ **神性上限**的百分比（呓语 / 蜕 / 全部神话形态的每回合消耗） */
	PercentOfMaxTroops,

	/** ⏳ 当前兵力的百分比 —— ⚠️ 暂时没人用 */
	PercentOfCurrentTroops,

	/** 某属性（`Tag`）的百分比 */
	PercentOfAttribute,

	Num
};


// ---------------------------------------------------------------------------
// ⭐ 数值增长（4 个）
// ---------------------------------------------------------------------------
/**
 * ⚠️ 「可叠加」在率土文本里极频繁，⭐ 但**叠加的触发时机有三种**，不能合并。
 */
enum class EValueGrowth : uint8
{
	None = 0,

	/** ⭐ 每次**发动本术式**（达贡主 +30% / 格赫罗斯主 +5%） */
	PerCast,

	/** 每回合（长眠无醒殿 / 黄衣回音剧场 / 石化之相） */
	PerRound,

	/** ⭐ 每**生效** N 次（万蜕重生宫：每 3 次 +5%） */
	PerNTriggers,

	/**
	 * ⭐ 兵力**每低于上限一个档**涨一层（达贡的异化「涨落」：每低 10% → +6%）。
	 *
	 * ⚠️ 2026-09-20 翻异化时补的 —— ⭐ 档距是**小数**，
	 *    所以它用 `GrowthRatioStep` 而不是 `GrowthEvery`（那个是整数）。
	 */
	PerTroopsLostStep,

	/** 触发器没触发的回合几率涨、触发后清零（御风逐猎场；第 4 步 4e-2b1） */
	PerMiss,

	Num
};

/** ⭐ 缺口 ⑨：长的到底是**数值**还是**概率**（万蜕重生宫长的是概率） */
enum class EGrowthTarget : uint8
{
	Magnitude = 0,
	Probability,

	Num
};


// ---------------------------------------------------------------------------
// ⭐⭐ 修正层（3 个）—— ⚠️⚠️ 读参照 §7 才补的
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 参照拆解 §7 点名：**百分比叠加不能猜**。
 *
 * ```
 * 1 + 20% + 30%      = 1.50      ⭐ 加法层
 * (1 + 20%)(1 + 30%) = 1.56      ⭐ 乘法层
 * 还可能两者冲突，只保留其中一个    ⭐ 取强层
 * ```
 *
 * ⭐ 所以每条伤害/属性修正都要说明自己在**哪一层**结算。
 * ⚠️ 我的第一版表**没有这个字段** —— 那会让上面三种算法变成实现细节，
 *    ⭐⭐ 而它们差 6%，且**没有默认答案**。
 */
enum class EModifierLayer : uint8
{
	/** 同层内**相加**，最后一起乘 */
	Additive = 0,

	/** 逐条**连乘** */
	Multiplicative,

	/** ⭐ 同组只保留**最强**的一条 */
	KeepStrongest,

	Num
};


// ---------------------------------------------------------------------------
// ⭐⭐ 伤害过滤（位标志）—— ⚠️⚠️ 同样是读参照 §7 才补的
// ---------------------------------------------------------------------------
/**
 * ⚠️ 修正类 op 要说明它**修哪一种伤害** ——
 *    ⭐ 落在代码里的异化词条已经在用了：
 *    「强韧 · 受到的**普通攻击**伤害降低」「坚忍 · 受到的**主动术式**伤害降低」
 *    「不移 · 受**所有**伤害降低」。
 * ⚠️ 没有这个过滤器，三条会变成同一条。
 */
enum class EDamageFilter : uint8
{
	All = 0,          // 所有伤害
	BasicAttack,      // 只认普通攻击
	ActiveSkill,      // 只认主动术式
	PursuitSkill,     // 只认追击术式
	Physical,         // 只认攻击（物理）
	Strategy,         // 只认策略
	DamageOverTime,   // 只认持续伤害（燃烧 / 恐慌 / 妖术 / 火攻）
	Counter,          // 只认反击（ER-6-11g c3a：反击是单独的动作，不算普攻）
	Bleed,            // 只认流血 = 按攻击的持续伤害（2.0 落地 B6-23，装备词条「血槽」）
	Burn,             // 只认燃烧 = 按策略的持续伤害（B6-23，「余烬」）

	Num
};

/** 一条写了伤害类型 Want 的修正认不认这一下（Kind 攻击 / 策略，Source 普攻 / 主动 / 追击 / 持续 / 反击 或 Num）；`All` 都认（B6-23 收拢） */
inline bool DamageFilterMatches(EDamageFilter Want, EDamageFilter Kind, EDamageFilter Source)
{
	if (Want == EDamageFilter::All) { return true; }
	if (Want == EDamageFilter::Bleed) { return Source == EDamageFilter::DamageOverTime && Kind == EDamageFilter::Physical; }
	if (Want == EDamageFilter::Burn) { return Source == EDamageFilter::DamageOverTime && Kind == EDamageFilter::Strategy; }
	return Want == Kind || (Source != EDamageFilter::Num && Want == Source);
}

XWCORE_API const TCHAR* GetDamageFilterId(EDamageFilter Filter);   // 英文 Id（日语版 T-1a）


/** ⭐ 作用在「造成」还是「受到」—— ⚠️ 参照 §2-7 点名这两个必须分开 */
enum class EEffectDirection : uint8
{
	Any = 0,
	Dealt,      // 造成的伤害
	Taken,      // 受到的伤害
	Num
};

// ---------------------------------------------------------------------------
// ⭐⭐ 触发器的计数单位 —— ⚠️⚠️ 参照 §十三 点名，我的第一版漏了
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 参照原文：
 *
 * > 「造成伤害后叠层」的可能计数单位：
 * >   一次术式 / 一次攻击 / 一个命中的目标 / 一段正数伤害 / 一次兵力减少
 * > ⚠️ 三目标两段伤害 = **六个伤害事件**，⭐ 但不一定产生六次叠层。
 *
 * ⭐⭐ 所以「触发了几次」**不是一个自明的量** —— 必须由术式自己说。
 */
enum class ETriggerCountUnit : uint8
{
	PerDamageEvent = 0,  // 每一段伤害
	PerHitTarget,        // 每个命中的目标
	PerSkillCast,        // 每次术式
	PerAction,           // 每次行动
	PerRound,            // 每回合

	Num
};

/** ⭐ 次数在**尝试**时扣还是**成功**后扣 —— ⚠️ 参照 §十三 明确点名要区分 */
enum class ETriggerConsume : uint8
{
	OnSuccess = 0,
	OnAttempt,

	Num
};


// ---------------------------------------------------------------------------
// ⭐ `FEffectOp` 的位标志
// ---------------------------------------------------------------------------
enum class EOpFlags : uint16
{
	None               = 0,

	/** 策略伤害（⭐ 不置位 = 物理攻击） */
	IsStrategy         = 1 << 0,

	/** 无视规避 */
	IgnoreEvasion      = 1 << 1,

	/** ⭐ 无视距离（犹格·索托斯主技能） */
	IgnoreRange        = 1 << 2,

	/** ⭐ 多次攻击**每次重新选目标**（哈斯塔主技能） */
	IndependentTargets = 1 << 3,

	/** 施加的状态**不可被移除**（炽芒之相） */
	Undispellable      = 1 << 4,

	/** 持续至战斗结束 —— ⚠️ 覆盖 `Count` */
	PersistToEnd       = 1 << 5,

	/** 每场战斗只生效一次（新鳞 · 蜕） */
	OncePerBattle      = 1 << 6,

	/** ⭐ 施加的是**有益**效果 —— ⚠️ 只服务于「移除增益 / 移除减益」 */
	Beneficial         = 1 << 7,

	/** ⭐ 读属性时**取快照**（参照 §七：快照 vs 实时读取要说清） */
	SnapshotAttributes = 1 << 8,

	/**
	 * ⭐⭐ **赋值**而不是**增减**。
	 *
	 * ⚠️ 率土文本里「**视为**」和「提高 / 降低」是两件事：
	 *    ⭐ 万门之相「距离**视为**全场」、重瞳·凝视「敏捷**视为** 0」——
	 *    ⚠️ 用增减表达的话，它们会随目标原值变化，**而原文是绝对的**。
	 */
	SetInsteadOfAdd    = 1 << 9,
	/** 挂触发器：施法者下次行动时失效（ER-6-11g c3a，`到施法者下次行动前`） */
	UntilSourceTurn    = 1 << 10,
	/** 造成伤害：这一下无视目标的防御（攻击无视耐力、策略无视智力；ER-6-11g c3a，`无视防御`） */
	IgnoreDefense      = 1 << 11,
	/** 挂触发器：子指令的几率没掷中也扣次数（举旗讨逆「接下来 2 次伤害，每次 50%」；ER-6-11g c4，`没掷中也算次数`） */
	CountMisses        = 1 << 12,
	/** 修改发动率：只算本术式（`只算本术式`；ER-6-11g c5b） */
	SameSkillOnly      = 1 << 13,
	/** 修改发动率：只算带伤害的术式（`只算带伤害的`；ER-6-11g c5b） */
	DamageSkillsOnly   = 1 << 14,
	/** 挂触发器：每次触发先二选一（各 50%），子指令按「分支」分（千军夺帅；ER-6-11g c6，`二选一`）。
	 *  N 选 1（`Branches: N`，诡术大师、混沌加护；L5e）也置这一位，N 存在触发器用不上的 `AddStacks` 里（不加存档字段） */
	TwoBranches        = 1 << 15,
};
ENUM_CLASS_FLAGS(EOpFlags)
