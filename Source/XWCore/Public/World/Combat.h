// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/EffectExecutor.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"
#include "Entity/PersonTypes.h"

class FXWWorld;
struct FCombatStats;
struct FCombatParams;

/**
 * ============================================================================
 * ⭐⭐ 战斗演算器 + 重伤 + 失控者无差别攻击（L5-2，M7.3）
 * ============================================================================
 *
 * 【⏳⏳ 演算规则是**占位**的】（2026-09-06 用户定）
 *
 *   > 「先不用我的规则，用最简单的攻防血速做占位，
 *   >   **你打我一下我打你一下**就好了」
 *
 *   ⭐ 所以这里的演算刻意朴素：固定回合数、轮流出手、按血最少的打。
 *   ⚠️⚠️ 真正要长久的是**这一层的边界** ——
 *      ⭐ 设计者那套规则来的时候，换掉的应该只有 `ResolveBattle` 的循环体。
 *
 * 【⭐⭐ 输了是**重伤**，不是死】（2026-09-06 用户定）
 *
 *   > 「一般来说是**重伤 可以被处置，但是不是实际上死亡**，
 *   >   序列会对重伤战败死亡带来影响，但是现在不做先占位」
 *
 *   ```
 *   血 ≤ 0  →  ⭐⭐ 重伤（`FPerson::bIncapacitated`）—— ⚠️ **不调 KillPerson**
 *              ├─ ⭐ 不能移动、不能上岗、⚠️ 不能攻击
 *              ├─ ⭐ 可以被喂神性         ← ⚠️ 用户定，与"不能上岗"相反
 *              ├─ ⭐⭐ **不占格**          ← ⚠️ 敌人走得进来
 *              ├─ ⭐ 自愈，回到 30% 站起来
 *              └─ ⭐ 被 `Execute` 处决 → **那才是死**
 *   ```
 *
 *   ⚠️⚠️ 守恒的账在这里**反而更简单**：重伤的人**还活着** ——
 *      ⭐ 理性和神性都还在他身上，两条守恒照旧算他，一分不差。
 *      ⚠️ 真正动账的是 `Execute`，而它走的是现成的 `KillPerson`。
 *
 * 【⭐⭐ 「不占格」和「打赢占格」是配套的】
 *
 *   ⚠️ 我原本拟"赢家不占格"，理由是「占格要处理格子上还躺着的人」。
 *   ⭐ 用户把**两条一起改了**，于是那个麻烦根本不存在：
 *
 *   ```
 *   倒下  →  ⭐ 不再占 1UPT 名额  →  赢家走得进来  →  ⭐⭐ 处决有了**空间语义**
 *   ```
 *
 *   ⭐⭐ **「走到倒下的人身上」就是补刀的动作** —— 处决不必另造目标选择。
 *
 * 【⚠️ 这一步**放宽**了 M7.2 刚加上的 1UPT】
 *
 *   `FXWWorld::CanStandAt` 把重伤者排除出计数，于是：
 *     - ⚠️ 一格上可以是「3 个站着的人 + N 个躺着的人」
 *     - ⚠️ **异文明也能同格** —— 只要对方全躺着（⭐ 这正是处决要的）
 *     - ⏳ 躺着的人**不设上限**
 *
 * 【⚠️ 这一步留下的欠账】
 *
 *   ⏳ `Rescue`（救助技能）**没有调用方** —— 🔗 M8 / M10
 *   ⏳ 序列对「重伤战败死亡」的影响 —— 用户定：先占位
 *   ⏳ 补刀换成 **LLM 驱动** —— 🔗 M10 / M11（用户：「目前是这样」）
 *   ⚠️ 重伤者**仍然施加控制区**（ZoC 在 M1 层，没动）—— 🔗 待定
 * ============================================================================
 */


/** ⭐ 一次挥击的记录 —— ⚠️ 观测用，不参与判定 */
struct FCombatBlow
{
	FPersonHandle Attacker;
	FPersonHandle Defender;

	/** 第几回合（从 1 数） */
	int32 Round = 0;

	float Damage = 0.0f;

	/** ⭐⭐ 这一下把对方**打倒了**（⚠️ 不是打死了） */
	bool bDowned = false;
};


/** ⭐ 一场战斗的结果 */
struct FBattleResult
{
	/** ⚠️ 假的话这场仗**根本没打起来**（有一方没人站着） */
	bool bResolved = false;

	int32 AttackerTile = INDEX_NONE;
	int32 DefenderTile = INDEX_NONE;

	TArray<FPersonHandle> Attackers;
	TArray<FPersonHandle> Defenders;

	/** ⭐ 每一下挥击 —— ⚠️ 「结果看得懂」全靠它 */
	TArray<FCombatBlow> Blows;

	/** ⭐⭐ 这一场**倒下**的人（⚠️ 不是死掉的） */
	TArray<FPersonHandle> Downed;

	/**
	 * ⭐⭐ 这一仗里术式跑出来的账（2026-09-20 R28）。
	 *
	 * ⚠️⚠️ `NotWired` 非零 = **有动词还没接线** ——
	 *    ⭐ 不是 bug，但它让「术式发动了却没效果」**看得见**。
	 */
	FRunReport SkillReport;

	/** ⭐ 守方全倒了 */
	bool bAttackerWon = false;

	/** ⭐ 攻方全倒了 */
	bool bDefenderWon = false;

	/** ⭐ 守方吃到城市加成了吗 */
	bool bCityDefense = false;

	int32 Rounds = 0;

	/** ⭐ 这一场灌进响动的量 */
	float Clamor = 0.0f;

	float GetTotalDamage() const
	{
		float Sum = 0.0f;
		for (const FCombatBlow& Blow : Blows) { Sum += Blow.Damage; }
		return Sum;
	}
};


/** ⭐ 这一回合打了些什么 —— ⚠️ 观测层用，不参与判定 */
struct FCombatTurnReport
{
	int32 BattleCount = 0;
	int32 RampageCount = 0;

	/** ⭐⭐ **谁家出了暴走的失控者**（M8.3 修正）—— ⚠️ 同上，全局计数会串台 */
	TSet<FCivilizationHandle> RampageCivs;

	/** ⭐⭐ 这一回合有多少人**倒下** */
	int32 DownedCount = 0;

	/** ⭐⭐ 这一回合有多少人**被处决**（⚠️ 那才是死） */
	int32 ExecutedCount = 0;

	/** ⭐ 这一回合有多少人**站了起来** */
	int32 RecoveredCount = 0;

	float Clamor = 0.0f;

	void Reset() { *this = FCombatTurnReport(); }

	/** MF.7 存档：AI 战略层（同回合里先于战斗结算）读的是上一回合这份报告，所以要进存档 */
	friend FArchive& operator<<(FArchive& Ar, FCombatTurnReport& R)
	{
		Ar << R.BattleCount << R.RampageCount;
		XWArchive::SerializeSorted(Ar, R.RampageCivs);
		Ar << R.DownedCount
		   << R.ExecutedCount << R.RecoveredCount << R.Clamor;
		return Ar;
	}
};


/** 一次攻击的结果（ER-6-11d d1） */
enum class EAttackResult : uint8
{
	Ok = 0,
	NoAttacker,
	NotOnMap,          // 攻方要站在地图上（城里的人不出手；城防见 d3）
	Incapacitated,     // 攻方倒下了
	NoAttacksLeft,     // 本回合攻击次数用完
	NoTarget,          // 目标格上没有站着的人（倒下的人不能再打，要杀走处决）
	NotHostile,        // 是友方
	OutOfRange,        // 超出射程（地图格距）
	CliffBlocked,      // 近战（射程 1）打不到断崖上下（高度差 ≥ 2 层）

	Num
};

struct FAttackReport
{
	FPersonHandle Target;
	float Damage = 0.0f;
	bool bDowned = false;
};

namespace XWCombat
{
	// --- ⭐ 血量 ---------------------------------------------------------

	/**
	 * ⭐ 把 `CurrentHealth` 补齐 —— ⚠️ **0 视为"还没初始化"**。
	 *
	 * ⭐ 这样老存档不用迁移；⚠️ 而且 `MaxHealth` 是派生的（会随序列、
	 *    失控、神话形态变），所以每次都要顺手夹一下上限。
	 */
	XWCORE_API void EnsureHealth(FPerson& Person, const FCombatParams& Params);

	/**
	 * ⭐⭐ 掷一下属性基础伤害的随机数（0.30~0.39 十档，阶段 4）。
	 *
	 * ⚠️⚠️ **走世界随机流**（`World.GetSimulationStream()`）——
	 *    ⭐ `FMath::Rand` 会让同一局跑两遍结果不同，**且不报错**（🔗 H-48）。
	 *
	 * ⚠️ 每一下攻击掷一次 —— ⭐ 别一场仗只掷一次然后重用，
	 *    那样普攻就**没有波动**了（而波动正是这一项的一半意义）。
	 */
	XWCORE_API float RollBaseDamage(FXWWorld& World);

	/** ⭐ 他现在还剩多少血（⚠️ 会顺手补齐未初始化的） */
	XWCORE_API float GetHealth(const FPerson& Person, const FCombatParams& Params);

	/**
	 * ⭐⭐ 扣血。⚠️ 归零 = **重伤**，**不调 `KillPerson`**。
	 * @return 这一下是不是把他**打倒了**
	 */
	XWCORE_API bool ApplyDamage(FPerson& Person, float Damage,
		const FCombatParams& Params);

	/**
	 * ⚠️⚠️ 这个人是**非战斗人员**吗（M7.4 被测试逼出来的）。
	 *
	 * ⭐⭐ 起因：城防炮与 AI 开战接上之后，`XW.Trade.Route` 与
	 *    `XW.Trade.Penetration` **当场变红** —— 日志写着
	 *    「**商人半路死亡 → 路线断，人不归队**」。
	 *
	 * ⚠️ 根子在 M1 那条占位规则：「**外国人一律视为敌对**」——
	 *    ⭐ 我们还没有外交，⚠️ 于是 AI 的队伍和城防炮都分不出
	 *       "商队"和"敌军"，⭐⭐ 整个贸易系统被**静默关掉**。
	 *
	 * ⏳ 所以给正在跑商路的商人开一个豁免（⚠️ 我拟的占位规则）。
	 *
	 * ⚠️⚠️ **失控者不受这条约束** —— ⭐ 他谁都打，商人也不例外：
	 *    那是「无差别」的本意，⚠️ 而且失控不是文明做的决定。
	 *
	 * 🔗 L6 外交上线后这个函数就该删掉，⭐ 改成「和我交战的才打」。
	 */
	XWCORE_API bool IsNonCombatant(const FXWWorld& World, FPersonHandle Person);

	// --- 交战模型（ER-6-11d d1，规格 07）------------------------------------

	/** 两个人是不是敌对：同文明，或都没文明但信同一位神 → 友方；其余一律敌对（没有外交） */
	XWCORE_API bool AreHostile(const FPerson& A, const FPerson& B);

	/** 攻方打目标格上站着的那个人：单向结算一次，防守方不反击；打倒只是重伤（处决 / 救助另说） */
	XWCORE_API EAttackResult Attack(FXWWorld& World, FPersonHandle Attacker, int32 TargetTile, FAttackReport* OutReport = nullptr);

	XWCORE_API const TCHAR* GetAttackResultName(EAttackResult Result);

	/** 每回合：交战状态下伤兵池衰减；连续 `DisengageTurns` 回合没交手算脱战，不再衰减 */
	XWCORE_API void TickEngagement(FXWWorld& World);

	// --- ⭐⭐ 演算器本体 -------------------------------------------------

	/**
	 * ⭐⭐ 一场战斗：`AttackerTile` 上站着的人 打 `DefenderTile` 上站着的人。
	 *
	 * ```
	 * 编队      ⭐ 现成 —— 1UPT 已经保证一格只有一方，队伍就是那 ≤3 个人
	 * 出手顺序  ⭐ 按速度降序（⚠️ 平手用句柄槽位兜底，保证可复现）
	 * 目标      ⏳ 对面**血最少**的还站着的人（占位）
	 * 时长      ⭐ 固定 `RoundsPerBattle` 回合（L5-2）
	 * 干预      ⚠️ **没有** —— L5-2：完全自动，玩家只能看
	 * ```
	 *
	 * ⚠️ 倒下的人**当场退出出手序列** —— ⭐ 「重伤不能攻击」（用户定）。
	 */
	/**
	 * ⭐⭐ 演算器的**核心**：给定两支队伍，打一场（M7.4 拆出来的）。
	 *
	 * ⚠️⚠️ 拆出来的理由是**守军不站在格子上** ——
	 *    ⭐ 用户定「守军是城里的人（`InCity`），不占中心格」，
	 *       ⚠️ 所以按格子收人的 `ResolveBattle` 收不到他们。
	 *
	 * @param DefenderDefenseMult  ⭐ 守方吃的**防御**加值（城墙给的）
	 *
	 */
	XWCORE_API FBattleResult ResolveBattleBetween(FXWWorld& World,
		const TArray<FPersonHandle>& Attackers,
		const TArray<FPersonHandle>& Defenders,
		float DefenderDefenseMult = 1.0f);

	XWCORE_API FBattleResult ResolveBattle(FXWWorld& World,
		int32 AttackerTile, int32 DefenderTile);

	// --- ⭐ 重伤的两条出路 -----------------------------------------------

	/**
	 * ⭐⭐ **处决**一个重伤的人 —— ⚠️ 这才是死。
	 *
	 * ⚠️ 走现成的 `FXWWorld::KillPerson`：⭐ 理性回归犹格、
	 *    体内神性散在原地，⚠️ 两条守恒都不破。
	 *
	 * ⚠️ 只对**重伤**的人生效 —— ⭐ 站着的人不能被"处决"，那是战斗的事。
	 *
	 * ⭐⭐ `Slayer` 会拿走他身上的**特质**（M7.5）——
	 *    ⚠️ 那正是「杀掉对方的准神来抢特质」的落点。
	 */
	XWCORE_API bool Execute(FXWWorld& World, FPersonHandle Person,
		FPersonHandle Slayer = FPersonHandle());

	/**
	 * ⏳ **救助** —— 用技能回血（2026-09-06 用户定：先占位）。
	 *
	 * ⚠️⚠️ 目前**没有任何调用方** —— ⭐ 这是一个**登记在册**的空接口，
	 *    🔗 M8 / M10 接上。⚠️ 别当它已经在跑。
	 */
	XWCORE_API bool Rescue(FXWWorld& World, FPersonHandle Person, float Amount);

	// --- ⭐ 每回合 -------------------------------------------------------

	/**
	 * ⭐ 自愈：每回合回一点，⭐ 回到 `StandUpRatio` 就**站起来**。
	 *
	 * ⚠️ 不自愈的话第一次挨打就永久报废 —— ⭐ 那和死没区别。
	 */
	XWCORE_API void TickRecovery(FXWWorld& World);

	/**
	 * ⭐⭐ 失控者**无差别攻击附近的人**（系统 B 的后一半，用户定）。
	 *
	 * ⚠️⚠️ **不分敌我** —— ⭐ 自己文明的人也打。
	 * ⚠️ 重伤的失控者**不出手**（用户定：重伤不能攻击）。
	 */
	XWCORE_API void TickRogueRampage(FXWWorld& World);

	// ⚠️⚠️ **没有任何东西会发起野战** —— ⭐ 演算器在野外一次都不会跑，
	//    ⚠️ 打不打得起来完全取决于新 AI。🔗 H-53。

	/** ⭐⭐ 这一回合的战斗总结算 —— ⚠️ 顺序：自愈 → 开战 → 失控者暴走 */
	XWCORE_API void TickCombat(FXWWorld& World);
}
