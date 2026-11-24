// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SkillOpTypes.h"
#include "World/EffectExecutor.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"

struct FNeutralSkillDef;
class FXWWorld;
struct FPerson;
struct FCombatStats;
struct FCombatParams;

/**
 * ============================================================================
 * 战斗：血量、出手、伤害与倒下
 * ============================================================================
 *
 * 【血打空是**倒下**，不是死】
 *
 *   ```
 *   血（= 神性）≤ 0  →  倒下（`FPerson::bIncapacitated`，系统卡叫「濒死」）—— **不调 KillPerson**
 *              ├─ 不能移动、不能上岗、不能出手；不施加控制区
 *              ├─ **不占格**          ← 敌人走得进来
 *              ├─ 在地图上：伤兵池每回合 × `WoundedDecayPerTurn`，满 `DownedDeathTurns` 回合直接死（`TickDowned`）
 *              ├─ 同一格的敌对者处决（`ExecuteFallen` → `Execute` → `KillPerson`）或俘获（`Captives.h`）
 *              ├─ 同一格的同一边救回最近的城（`RescueFallen`），当场站起来
 *              ├─ 同一格本文明的人移动时把他一起带走（`XWMovement::MovePersonTo`）
 *              └─ 在自己的城里回血，回到上限的 `StandUpRatio` 就站起来（`TickRecovery`）
 *   ```
 *
 *   准神（`XWGodKingdom::IsKingdomGod`）倒下不死：神性就是国库，到 0 只是虚弱到极点；
 *      不靠城里回补，国库还有神性时年末站起来（`GodKingdom.cpp`）。
 *   没建国的开国者受犹格注视，别人打不倒他（`ApplyDamage`，犹格文明的人出手除外）。
 *
 *   守恒的账因此简单：倒下的人**还活着** —— 理性一点没动，守恒照旧算他。
 *      真正动账的是死（处决或倒下到期），走的是现成的 `KillPerson`。
 *
 * 【「不占格」和「打赢占格」是配套的】
 *
 *   ```
 *   倒下  →  不再占 1UPT 名额  →  赢家走得进来  →  处决有了**空间语义**
 *   ```
 *
 *   **「走到倒下的人身上」就是补刀的动作** —— 处决不必另造目标选择。
 *
 * 【倒下的人与 1UPT】
 *
 *   `XWMovement::CanStandAt` 把倒下的人排除出计数，于是：
 *     - 一格上可以是「3 个站着的人 + N 个躺着的人」
 *     - **异文明也能同格** —— 只要对方全躺着（这正是处决要的）
 *     - 躺着的人**不设上限**
 * ============================================================================
 */


/** 一次攻击的结果 */
enum class EAttackResult : uint8
{
	Ok = 0,
	NoAttacker,
	NotOnMap,          // 攻方要站在地图上（城里的人不出手；城防见 `CityDefense.h`）
	Incapacitated,     // 攻方倒下了
	NoAttacksLeft,     // 本回合攻击次数用完
	NoTarget,          // 目标格上没有站着的人（倒下的人不能再打，要杀走处决）
	NotHostile,        // 是友方
	OutOfRange,        // 超出射程（地图格距）
	CliffBlocked,      // 格距够、隔着断崖够不着（断崖距离：层差 N ≥ 2 多算 N − 1）
	NotYourTurn,       // 交战中，出手队列还没轮到他
	NothingToDo,       // 没给普攻目标，也没有能放的主动术式
	CityDefenseEmpty,  // 打市中心格，但这座城的城防已经打空了（占城见 `XWCityDefense`）
	CityCannotShoot,   // 城出手：没城防减伤、没出手守军、本回合打过了，或动手的不是出手守军

	Num
};

struct FAttackReport
{
	FPersonHandle Target;
	float Damage = 0.0f;
	bool bDowned = false;
};

/** 对倒下的人做事（处决 / 救助）的结果 */
enum class EFallenActionResult : uint8
{
	Ok = 0,
	NoActor,
	NotOnMap,        // 动手的人要站在地图上
	ActorDown,       // 动手的人自己倒下了
	NoAttacksLeft,   // 本回合次数用完
	NoFallen,        // 没有这个人
	NotDowned,       // 他没倒下
	NotSameTile,     // 要站在同一格
	NotHostile,      // 处决只能对敌对者
	NotFriendly,     // 救助只能救同一边的
	NoCity,          // 没有能送回的城（没文明、信的神也没文明）
	NotYourTurn,     // 交战中，出手队列还没轮到他

	Num
};

namespace XWCombat
{
	// --- 血量 ---------------------------------------------------------

	/**
	 * 血 = 神性，没有「还没初始化」的状态；`MaxHealth` 是派生的（会随序列、
	 *    神话形态变），这里只读一次面板。
	 */
	XWCORE_API void EnsureHealth(FPerson& Person, const FCombatParams& Params);

	/**
	 * 在世界里的数值：先照 `XWCombatStats::GetStatsFor`，人的血量上限再乘效果「神性上限」`DivinityCapPct`（来源是角色词条，如天使血脉、天生凝聚），
	 * 兵力跟着夹到新上限。回血、征兵、交手都读这一个
	 */
	XWCORE_API FCombatStats GetStatsIn(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person);
	/** 同 `EnsureHealth`，上限读 `GetStatsIn`（超出的那截散掉，回补不花国库） */
	XWCORE_API void EnsureHealthIn(const FXWWorld& World, FPersonHandle Handle, FPerson& Person);

	/**
	 * 掷一下属性基础伤害的随机数（0.30~0.39 十档）。
	 *
	 * ⚠️ **走世界随机流**（`World.GetRandom(EXWRandom::Combat)`）——
	 *    `FMath::Rand` 会让同一局跑两遍结果不同，**且不报错**。
	 *
	 * ⚠️ 每一下攻击掷一次 —— 别一场仗只掷一次然后重用，
	 *    那样普攻就**没有波动**了（而波动正是这一项的一半意义）。
	 */
	XWCORE_API float RollBaseDamage(FXWWorld& World);

	/** 他现在还剩多少血（会顺手补齐未初始化的） */
	XWCORE_API float GetHealth(const FPerson& Person, const FCombatParams& Params);

	/**
	 * 扣血。归零 = **倒下**，**不调 `KillPerson`**。
	 * @param bByYog 打的人是犹格文明的：没建国的开国者受犹格注视的保护不算
	 * @return 这一下是不是把他**打倒了**
	 */
	XWCORE_API bool ApplyDamage(FPerson& Person, float Damage,
		const FCombatParams& Params, bool bByYog = false);

	// 非战斗人员的判定在「交战状态与数值」：`XWBattleState::IsNonCombatant`

	// --- 交战模型 ----------------------------------------------------------

	/** 两个人是不是敌对（口径在 `XWRelations::AreHostile`：不同文明看外交关系，交战才敌对） */
	XWCORE_API bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B);

	/** 只给普攻目标的一次出手（= `Act` 只填普攻格；装着的主动 / 追击术式照样掷、目标走兜底） */
	XWCORE_API EAttackResult Attack(FXWWorld& World, FPersonHandle Attacker, int32 TargetTile, FAttackReport* OutReport = nullptr);

	// --- 出手 --------------------------------------------------------------

	/** 一次出手的指令：普攻打哪格（INDEX_NONE = 不普攻，只放主动）；术式目标预填哪几格（没填 / 失效走兜底） */
	struct FActOrder
	{
		int32 AttackTile = INDEX_NONE;
		TArray<int32> SkillTiles;

		/** 设了 = 城出手：动手的必须是这座城的出手守军，从市中心出手；只打地图上的单位、不打别的城 */
		FCityHandle AsCity;
	};

	struct FActReport
	{
		FAttackReport Attack;          // 普攻（没打就是空的）
		TArray<FName> Fired;           // 放出来的术式（主动 + 追击）
		TArray<FName> Prepared;        // 掷中了、在准备的（乱击）
		FPersonHandle CoveredBy;       // 普攻被谁援护挡了
		float CounterDamage = 0.0f;    // 挨了多少反击
		FCityHandle Captured;          // 这次出手占下的城
	};

	/**
	 * 一次出手：主动术式（术式距离内有目标才掷；准备好的直接打出）→ 普攻（射程内有目标才打，被挑衅就只能打挑衅者）
	 * → 普攻打中后掷追击。挨打的一方当场触发援护（改打援护者）、反击（反击方射程够得着才反）；普攻完成派发触发器（横扫）。
	 * 只放主动也算用掉这次出手；什么都做不了返回 NothingToDo、不花次数。
	 */
	XWCORE_API EAttackResult Act(FXWWorld& World, FPersonHandle Actor, const FActOrder& Order, FActReport* OutReport = nullptr);

	/**
	 * 出手的检查（不改世界；`Act` 用的是同一段）：人在、城出手资格、在地图上、站着、轮到自己、还有攻击次数；
	 * 给了普攻格时再查那一格的目标（敌不敌对、射程、断崖、城防空没空）。
	 * 不模拟「行动开始」触发的效果，也不处理挑衅、暴走改目标——那两种情况只查前半段。
	 */
	XWCORE_API EAttackResult CanAct(const FXWWorld& World, FPersonHandle Actor, const FActOrder& Order);

	/**
	 * 一次完整的普攻（出手和术式动作「普攻」共用）：援护改打援护者 → 伤害 → 普攻完成 → 反击 → 追击。
	 * 双方有一个站不住就不打。@return 普攻打出的伤害
	 */
	XWCORE_API float PerformBasicAttack(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target);

	/**
	 * 以某人为施法者当场发动一条术式（三环连计、奇门借术）：不掷几率、跳过准备；
	 * Forced 有值就打他，否则按那条术式自己的规则在距离内挑；按施法者的阶投射。@return 执行了几条指令
	 */
	XWCORE_API int32 CastSkillAs(FXWWorld& World, FPersonHandle Caster, FName SkillId, FPersonHandle Forced);

	/** 同上，数值（伤害率、恢复率、挂的数值）× Scale，回合数、次数、几率不变（回响万门廊重放） */
	XWCORE_API int32 RecastScaled(FXWWorld& World, FPersonHandle Caster, FName SkillId, float Scale);

	/** 某条持续伤害当场多跳一次，剩余回合不变（劫火燎原野）；不是持续伤害、挂的人倒了返回 false */
	XWCORE_API bool TickNow(FXWWorld& World, int32 EffectId);

	/**
	 * 烙罪祭火坛：Target 身上有 Actor 这一边点着的标记、Actor 这一回合还没打过他第一下、两人都在点火那人展开着的领域范围内
	 * → Actor 的普攻和主动术式打他无视距离（界面的可攻击高亮也读它）
	 */
	XWCORE_API bool IgniteReachable(const FXWWorld& World, FPersonHandle Actor, FPersonHandle Target);

	/** 回合结束：对交战中、身上有监听「回合结束」触发器的人派发（雪刃近身） */
	XWCORE_API void DispatchRoundEnd(FXWWorld& World);

	/** 回合开始：交战中、站着的人身上监听「每回合开始」的触发器跑（领域：不沉渊之城、长眠无醒殿……） */
	XWCORE_API void DispatchRoundBegin(FXWWorld& World);

	// 交战第几回合在「交战状态与数值」：`XWBattleState::GetEngagedRound`

	/**
	 * 这条术式此刻的发动几率：表里几率 × 投射（必发 100%）+ 身上的发动率加成（直接加百分点），封顶 100%。
	 * bConsume = 真的在掷：「用一次就没」的加成扣掉。
	 */
	XWCORE_API float GetFireChance(FXWWorld& World, FPersonHandle Person, const FNeutralSkillDef& Skill, bool bConsume);

	/** 攻击距离 = 武器的距离档 + 身上的「攻击距离」修正（至少 1） */
	XWCORE_API int32 GetAttackRange(const FXWWorld& World, FPersonHandle Person);

	/**
	 * A 打 B 一下多少伤害：四维吃身上的修正，造成 / 受到的伤害吃身上的修正与被动；Rate = 伤害率。
	 * bStrategy：策略伤害——攻方力量换成智力、守方耐力换成智力
	 */
	/**
	 * Source = 这一下的来源（普攻 / 反击 / 主动术式 / 追击术式 / 持续伤害）：写了来源的伤害修正只对那一类生效。
	 * bIgnoreDefense = 这一下无视防御（攻击无视耐力、策略无视智力）。
	 */
	XWCORE_API float ComputeHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, float FixedRoll = -1.0f,
		EDamageFilter Source = EDamageFilter::BasicAttack, bool bIgnoreDefense = false, FName FromSkill = NAME_None);   // FromSkill：这一下来自哪条术式（只认同源的修正）

	/** 换算后的伤害（掷点取中值，不动随机流）：比较两份持续伤害谁更高用 */
	XWCORE_API float PreviewHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy,
		EDamageFilter Source = EDamageFilter::DamageOverTime);

	/**
	 * 伤害落到 B 身上：双方进入战斗（进入时施加被动的开战效果），打倒记倒下回合；返回是否打倒。
	 * OutDealt：实际落下的伤害（被规避 = 0；战报记这个）
	 */
	XWCORE_API bool ApplyHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Damage,
		bool bStrategy = false, EDamageFilter Source = EDamageFilter::BasicAttack, bool bIgnoreEvade = false, float* OutDealt = nullptr);

	/** 记为交战；这一下之前不在交战中的，施加他被动术式里写了回合的效果（先驱：先手 2 回合） */
	XWCORE_API void MarkEngaged(FXWWorld& World, FPersonHandle Person);

	/** 这一次出手里谁打了谁 → 进出手队列（`XWBattle::OnEngaged`）并往下推 */
	XWCORE_API void FlushHits(FXWWorld& World);

	/** 每回合结算：持续效果跳一次——动摇掉神性（算受到伤害）、休整从伤兵池回 */
	XWCORE_API void TickPeriodic(FXWWorld& World);
	/** 维持到脱离交战的效果：挂在谁身上，谁脱离交战就移除 */
	XWCORE_API void ExpireDisengaged(FXWWorld& World);

	XWCORE_API const TCHAR* GetAttackResultName(EAttackResult Result);

	/** 每回合：交战状态下伤兵池衰减；连续 `DisengageTurns` 回合没交手算脱战，不再衰减 */
	XWCORE_API void TickEngagement(FXWWorld& World);


	// --- 怪物钩子 ----------------------------------------------------------
	//
	//   战斗里轮到怪物行动、怪物被杀、怪物休整、结算打空的怪物这几个时机，由怪物在自己的 cpp 里用
	//   `FXWCombatMonsterHooksRegistrar` 登记，战斗不回头调怪物。只登记一份，后登记的覆盖先登记的。

	struct FCombatMonsterHooks
	{
		bool (*Act)(FXWWorld& World, FPersonHandle Monster) = nullptr;
		FString (*Slay)(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer) = nullptr;
		int32 (*TickRecovery)(FXWWorld& World) = nullptr;
		int32 (*ResolveDeaths)(FXWWorld& World) = nullptr;
	};

	XWCORE_API void SetMonsterHooks(const FCombatMonsterHooks& Hooks);

	/** 轮到怪物：它自己决定打谁、往哪走 */
	XWCORE_API void MonsterAct(FXWWorld& World, FPersonHandle Monster);
	/** 怪物死了：掉落、记账都归怪物 */
	XWCORE_API void MonsterSlain(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer);
	/** 回合末：脱战的怪物原地休整 */
	XWCORE_API void MonsterTickRecovery(FXWWorld& World);
	/** 一轮伤害结算完：打空的怪物先死 */
	XWCORE_API void ResolveMonsterDeaths(FXWWorld& World);

	/** 城在交战期间，城里的人每回合各回自己上限的百分之几（`Combat.CityEngagedRecoveryPct`） */
	XWCORE_API float GetCityEngagedRecoveryPct(const FXWWorld& World, FCityHandle City);

	// --- 处决 ---------------------------------------------------------

	/**
	 * **处决**一个倒下的人 —— 这才是死（倒下的怪物走 `MonsterSlain`）。
	 *
	 * 走现成的 `FXWWorld::KillPerson`：理性回归犹格、
	 *    体内神性散在原地，两条守恒都不破。
	 *
	 * 只对**倒下**的人生效 —— 站着的人不能被"处决"，那是战斗的事。
	 *
	 * `Slayer` 会拿走他身上的**特质** ——
	 *    那正是「杀掉对方的准神来抢特质」的落点。
	 */
	XWCORE_API bool Execute(FXWWorld& World, FPersonHandle Person,
		FPersonHandle Slayer = FPersonHandle());

	// --- 倒下的人：处决 / 救助 ---------------------------------------------
	//
	//   地图上倒下满 `DownedDeathTurns`（5）回合直接死（准神除外）；期间伤兵池每回合衰减。
	//   两件事都要**站在同一格**（倒下的人不占格），各花一次攻击次数、清空剩余移动力。
	//   俘获见 `Captives.h`。

	/** 处决：同一格的**敌对者**就地斩杀；装备掉在原地，处决者就站在那格，回合结算时捡走 */
	XWCORE_API EFallenActionResult ExecuteFallen(FXWWorld& World, FPersonHandle Executioner, FPersonHandle Fallen);

	/**
	 * 救助：同一格的**同一边**把他送回最近的城，当场站起来（神性至少 1），之后按城里的恢复规则回血。
	 * 目标城：他自己文明离这一格最近的城；没文明的人送到他信的那位神的文明最近的城并入籍，那位神没文明就救不了。
	 */
	XWCORE_API EFallenActionResult RescueFallen(FXWWorld& World, FPersonHandle Rescuer, FPersonHandle Fallen,
		FCityHandle* OutCity = nullptr);

	XWCORE_API const TCHAR* GetFallenActionResultName(EFallenActionResult Result);

	/** 处决 / 救助的检查（不改世界；执行函数先调它们） */
	XWCORE_API EFallenActionResult CanExecuteFallen(const FXWWorld& World, FPersonHandle Executioner, FPersonHandle Fallen);
	XWCORE_API EFallenActionResult CanRescueFallen(const FXWWorld& World, FPersonHandle Rescuer, FPersonHandle Fallen);


	/** 每回合：地图上倒下的人伤兵池衰减、满回合数就死（准神不死，怪物走 `MonsterSlain`）；站起来的清掉倒下回合 */
	XWCORE_API void TickDowned(FXWWorld& World);

	// --- 每回合 -------------------------------------------------------

	/**
	 * 回血（征兵链）：
	 *   自己城里的人（准神除外：神性就是国库）先回伤兵池、再按城的征兵速度回阵亡那份，倒下的回到上限的 `StandUpRatio` 就**站起来**；
	 *   交战中的城每人每回合最多回上限的 `CityEngagedRecoveryPct`，被包围的城不回；
	 *   野外站着、这回合没交手的本国人回上限的 `FieldRecoveryPct`，花 `FieldRecoveryGold` 金。
	 */
	XWCORE_API void TickRecovery(FXWWorld& World);

	// 这里不发起战斗：开战由规则 AI 与玩家指令决定。

	/** 这一回合的战斗总结算 —— 顺序：自愈 → 怪物休整 → 神迹回血 → 交战中伤兵池衰减 → 倒下满回合数的死去 */
	XWCORE_API void TickCombat(FXWWorld& World);
}

/** 在 .cpp 里用：`static FXWCombatMonsterHooksRegistrar GHooks(Hooks);` */
struct XWCORE_API FXWCombatMonsterHooksRegistrar
{
	explicit FXWCombatMonsterHooksRegistrar(const XWCombat::FCombatMonsterHooks& Hooks) { XWCombat::SetMonsterHooks(Hooks); }
};
