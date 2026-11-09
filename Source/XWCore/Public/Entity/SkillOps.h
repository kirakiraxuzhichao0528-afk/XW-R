// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"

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
 * ============================================================================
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
	 * ⭐ 改**自身施加的状态**的持续回合数（撒托古亚的异化「停滞」）。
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

	/** 额外行动 / 额外普攻 / 连击 */
	ExtraAction,

	/** ⭐ 再次发动（本术式 / 指定术式 / 场上随机一条） */
	Recast,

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

	/** 付出神性（舍身击、血战；第 4 步 4f-1）：目标按现有神性的 `数值` 比例掉神性（照挨打的分法进伤兵池），不吃增减伤，最少留 1 点 */
	PayTroops,

	/** 让两个敌人互打（纷争诅咒；第 4 步 4f-2）：术式距离内神性最多的敌人攻击神性最少的（伤害率 = `数值`），后者再对前者策略攻击 */
	EnemyDuel,

	/** 恐惧 + `Value`（负数 = 退恐惧，心气跟着升；望风而降的恐慌、悬权而动提升友军心气；第一版落地 L7b） */
	AddTerror,

	Num
};

XWCORE_API const TCHAR* GetEffectVerbName(EEffectVerb Verb);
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

XWCORE_API const TCHAR* GetOpTargetName(EOpTarget Target);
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

/** 伤害类型的中文名（`SkillEffects.json` 的「伤害类型」栏按它认） */
XWCORE_API const TCHAR* GetDamageFilterName(EDamageFilter Filter);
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
namespace EOpFlags
{
	enum Type : uint16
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
}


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

	uint16 Flags = EOpFlags::None;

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


// ---------------------------------------------------------------------------
// ⭐ 构造器 —— ⚠️ 让内容表里一条 op 占**一行**
// ---------------------------------------------------------------------------
/**
 * ⚠️ 不加这一组的话，`GodContent.cpp` 里每条 op 要写六七行赋值 ——
 *    ⭐⭐ 而那会让「术式原文」与「翻译结果」**没法并排看**，
 *    而并排看正是 `FSkillDef::Effect` 原文保留下来的全部理由。
 */
namespace XWOps
{

inline FEffectOp Damage(EOpTarget Target, float Rate, int32 Count = 1,
	uint16 Flags = EOpFlags::None)
{
	FEffectOp O;
	O.Verb = EEffectVerb::Damage;
	O.Target = Target;
	O.Magnitude = Rate;
	O.Count = Count;
	O.Flags = Flags;
	return O;
}

inline FEffectOp Heal(EOpTarget Target, float Rate)
{
	FEffectOp O;
	O.Verb = EEffectVerb::Heal;
	O.Target = Target;
	O.Magnitude = Rate;
	return O;
}

inline FEffectOp ApplyStatus(EOpTarget Target, const TCHAR* Tag, float Mag = 0.0f,
	int32 Rounds = 1, uint16 Flags = EOpFlags::None)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ApplyStatus;
	O.Target = Target;
	O.Tag = Tag;
	O.Magnitude = Mag;
	O.Count = Rounds;
	O.Flags = Flags;
	return O;
}

inline FEffectOp RemoveStatus(EOpTarget Target, const TCHAR* Tag)
{
	FEffectOp O;
	O.Verb = EEffectVerb::RemoveStatus;
	O.Target = Target;
	O.Tag = Tag;
	return O;
}

inline FEffectOp ConsumeStatus(EOpTarget Target, const TCHAR* Tag, int32 Stacks = 1)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ConsumeStatus;
	O.Target = Target;
	O.Tag = Tag;
	O.Count = Stacks;
	return O;
}

inline FEffectOp DetonateStatus(EOpTarget Target, const TCHAR* Tag)
{
	FEffectOp O;
	O.Verb = EEffectVerb::DetonateStatus;
	O.Target = Target;
	O.Tag = Tag;
	return O;
}

/** ⚠️ 默认按**百分比**改属性；⭐ 要改点数就把 `Source` 改成 `Literal` */
inline FEffectOp ModifyAttribute(EOpTarget Target, const TCHAR* Attr, float Mag,
	EMagnitudeSource Src = EMagnitudeSource::PercentOfAttribute)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ModifyAttribute;
	O.Target = Target;
	O.Tag = Attr;
	O.Magnitude = Mag;
	O.Source = Src;
	return O;
}

inline FEffectOp ModifyDamageDealt(EOpTarget Target, float Mag,
	EDamageFilter Filter = EDamageFilter::All)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ModifyDamageDealt;
	O.Target = Target;
	O.Magnitude = Mag;
	O.Filter = Filter;
	return O;
}

inline FEffectOp ModifyDamageTaken(EOpTarget Target, float Mag,
	EDamageFilter Filter = EDamageFilter::All)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ModifyDamageTaken;
	O.Target = Target;
	O.Magnitude = Mag;
	O.Filter = Filter;
	return O;
}

inline FEffectOp ModifyHealingTaken(EOpTarget Target, float Mag)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ModifyHealingTaken;
	O.Target = Target;
	O.Magnitude = Mag;
	return O;
}

/** `Delta` 是**回合数** —— ⚠️ 所以 `Source = Literal` */
inline FEffectOp ModifyStatusDuration(EOpTarget Target, int32 Delta,
	const TCHAR* Group = nullptr)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ModifyStatusDuration;
	O.Target = Target;
	O.Magnitude = (float)Delta;
	O.Source = EMagnitudeSource::Literal;
	if (Group) { O.Tag = Group; }
	return O;
}

inline FEffectOp IgnoreAttribute(EOpTarget Target, const TCHAR* Attr, float Ratio,
	EDamageFilter Filter = EDamageFilter::All)
{
	FEffectOp O;
	O.Verb = EEffectVerb::IgnoreAttribute;
	O.Target = Target;
	O.Tag = Attr;
	O.Magnitude = Ratio;
	O.Filter = Filter;
	return O;
}

/** `Which`：`AttackRange` 攻击距离 / `SkillRange` 术式距离 */
inline FEffectOp ModifyRange(EOpTarget Target, int32 Delta, const TCHAR* Which)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ModifyRange;
	O.Target = Target;
	O.Tag = Which;
	O.Magnitude = (float)Delta;
	O.Source = EMagnitudeSource::Literal;
	return O;
}

/** `Kind`：`BasicAttack` 多打一次普攻 / `FullTurn` 整个行动再来一次 */
inline FEffectOp ExtraAction(EOpTarget Target, int32 Times, const TCHAR* Kind)
{
	FEffectOp O;
	O.Verb = EEffectVerb::ExtraAction;
	O.Target = Target;
	O.Tag = Kind;
	O.Count = Times;
	return O;
}

/** `Pool`：`Self` 本术式 / `RandomActiveOnField` 场上随机一条主动术式 */
inline FEffectOp Recast(EOpTarget Target, const TCHAR* Pool,
	uint16 Flags = EOpFlags::None)
{
	FEffectOp O;
	O.Verb = EEffectVerb::Recast;
	O.Target = Target;
	O.Tag = Pool;
	O.Flags = Flags;
	return O;
}

/** ⚠️ `Event` 传 `(uint8)EBattleEvent::X` —— ⭐ 存 uint8 是为了不让本层依赖 `World/` */
inline FEffectOp Trigger(EOpTarget Target, uint8 Event, TArray<FEffectOp> SubOps,
	ETriggerCountUnit Unit = ETriggerCountUnit::PerDamageEvent)
{
	FEffectOp O;
	O.Verb = EEffectVerb::AddTrigger;
	O.Target = Target;
	O.ListenEvent = Event;
	O.SubOps = MoveTemp(SubOps);
	O.CountUnit = Unit;
	return O;
}

/** ⭐ 加位标志 —— ⚠️ 传值返回，可以套在构造器外面 */
inline FEffectOp Flag(FEffectOp Op, uint16 Flags)
{
	Op.Flags |= Flags;
	return Op;
}

/** ⭐ 挂条件 —— ⚠️ 最多两个，**与**关系；第三个会被丢掉 */
inline FEffectOp If(FEffectOp Op, EOpCondition Kind, float Value = 0.0f,
	const TCHAR* Tag = nullptr, bool bNegate = false)
{
	FOpCondition* Slot = !Op.Cond[0].IsSet() ? &Op.Cond[0]
		: (!Op.Cond[1].IsSet() ? &Op.Cond[1] : nullptr);
	if (Slot)
	{
		Slot->Kind = Kind;
		Slot->Value = Value;
		Slot->bNegate = bNegate;
		if (Tag) { Slot->Tag = Tag; }
	}
	return Op;
}

/** ⭐ 挂增长 */
inline FEffectOp Grow(FEffectOp Op, EValueGrowth Kind, float Step,
	int32 Every = 1, EGrowthTarget What = EGrowthTarget::Magnitude)
{
	Op.Growth = Kind;
	Op.GrowthStep = Step;
	Op.GrowthEvery = Every;
	Op.GrowthTarget = What;
	return Op;
}

/** ⭐ 挂「按兵力比例增长」—— ⚠️ 档距是小数，走 `GrowthRatioStep` */
inline FEffectOp GrowByTroops(FEffectOp Op, float RatioStep, float Step, int32 MaxStacks)
{
	Op.Growth = EValueGrowth::PerTroopsLostStep;
	Op.GrowthRatioStep = RatioStep;
	Op.GrowthStep = Step;
	Op.MaxStacks = MaxStacks;
	return Op;
}

/** ⭐ 挂叠加上限 */
inline FEffectOp Stacks(FEffectOp Op, int32 Max)
{
	Op.MaxStacks = Max;
	return Op;
}

} // namespace XWOps
