// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Battle.h"

#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/BattleEffects.h"
#include "World/EffectExecutor.h"
#include "Entity/GodTypes.h"
#include "Entity/SequenceTable.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"

namespace XWBattle
{

// ---------------------------------------------------------------------------
// ⭐ 小工具
// ---------------------------------------------------------------------------

/** ⭐ 这一队里还有人站着吗 */
static bool AnyStanding(const FXWWorld& World, const TArray<FPersonHandle>& Team)
{
	for (FPersonHandle Handle : Team)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (Person && Person->IsStanding()) { return true; }
	}
	return false;
}

/**
 * ⭐⭐ 出手快慢读的是**敏捷**（用户 2026-09-19：「率土的顺序明明是看敏捷的，
 * 谁敏捷高谁先出手，包括指挥的生效顺序也是」）。
 *
 * ⚠️⚠️ **过渡态**：途径加值还没接（🔗 阶段 7 / H-35），
 *    ⭐⭐ 所以**现在序列完全不影响出手顺序** ——
 *    ⚠️ 一个敏捷成长高的凡人可以比天使之王先出手。
 *    ⭐ 等途径加值接上（`FAttributes::AddBonus`，按成长投射），
 *       高序列的敏捷自然会涨上去，这条就自己正过来了。
 */
static float AgilityOf(const FPerson& Person)
{
	return Person.Attributes.Get(EAttribute::Agility);
}

/** ⭐ 这个人打一场仗灌多少响动 —— ⚠️ 与 `XWCombat` 那边共用同一条 */
static float ClamorOf(const FPerson& Person, const FCombatParams& Params)
{
	// ⭐⭐ 「神话形态会比较多」（用户定）——
	//    ⚠️ 它**盖过**序列那一档，不是叠加。
	if (Person.bMythicFormActive)
	{
		return GetMythicFormClamor();
	}

	// ⭐ 响动分档是**序列的属性**，表在 `Entity/SequenceTable.h`
	(void)Params;
	return GetSequenceClamor(Person.Rank);
}


// ---------------------------------------------------------------------------
// ⭐⭐ 出手序列
// ---------------------------------------------------------------------------

/** ⭐ 出手序列上的一格 */
struct FActor
{
	FPersonHandle Handle;
	EBattleSlot Slot = EBattleSlot::Front;
	bool bAttacker = false;

	/** ⭐⭐ 敏捷 —— 排序主键 */
	float Agility = 0.0f;

	/** ⚠️ 只在敏捷完全相同时才用到的兜底（0~5 空间序） */
	int32 Line = 0;
};

/**
 * ⭐⭐ 定序（率土原规则）：
 *
 * ```
 * ① 先手状态（⏳ 本作还没有）
 * ② ⭐ **敏捷降序** —— 真正决定顺序的是这一条
 * ③ ⚠️ 敏捷完全相同时才轮到：空间序 → 再相同：句柄
 * ```
 *
 * ⚠️⚠️ 第 ③ 条里**必须**有一个绝对唯一的兜底（句柄）——
 *    ⭐ 否则同敏捷同位置的两个人谁先出手取决于数组顺序，
 *    ⚠️ 而那会让同一场仗算两遍得到不同结果，**且不报错**。
 *
 * ⚠️ 每回合重建 —— ⭐ 敏捷可能被战法改过（⏳ 战法在阶段 7）。
 *    ⚠️ 但**本回合内不再重排**（率土：定序后冻结）。
 */
static void BuildOrder(const FXWWorld& World,
	const FBattleTeam& Attackers, const FBattleTeam& Defenders,
	TArray<FActor>& OutOrder)
{
	OutOrder.Reset();

	auto AddSide = [&World, &OutOrder](const FBattleTeam& Team, bool bAttacker)
	{
		for (int32 Index = 0; Index < GetBattleSlotCount(); ++Index)
		{
			const FPersonHandle Handle = Team.Slots[Index];
			if (!Handle.IsSet()) { continue; }

			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || !Person->IsStanding()) { continue; }

			FActor Actor;
			Actor.Handle = Handle;
			Actor.Slot = (EBattleSlot)Index;
			Actor.bAttacker = bAttacker;
			Actor.Agility = AgilityOf(*Person);
			Actor.Line = GetLinePosition(bAttacker, Actor.Slot);
			OutOrder.Add(Actor);
		}
	};

	AddSide(Attackers, /*bAttacker*/ true);
	AddSide(Defenders, /*bAttacker*/ false);

	OutOrder.Sort([](const FActor& A, const FActor& B)
	{
		// ② 敏捷高的先出手
		if (A.Agility != B.Agility) { return A.Agility > B.Agility; }

		// ③ 同敏捷 → 空间序 → 句柄（⚠️ 确定性兜底）
		if (A.Line != B.Line) { return A.Line < B.Line; }
		return A.Handle < B.Handle;
	});
}


// ---------------------------------------------------------------------------
// ⭐⭐ 目标选择
// ---------------------------------------------------------------------------

/**
 * ⭐⭐ 普通攻击的目标：**攻击距离内随机一个还站着的敌人**（率土原规则）。
 *
 * ⚠️⚠️ 旧版占位选的是「**血最少**的」—— ⭐ 那让战斗变成确定的集火，
 *    ⚠️ 而率土是随机，于是「谁挨打」本身就是一个不确定源。
 *
 * ⚠️⚠️ 随机**必须**走 `World.GetSimulationStream()` ——
 *    ⭐ `FMath::Rand` 会让同一局跑两遍结果不同，**且不报错**（🔗 H-48）。
 *
 * ⚠️ 候选表按**槽位序**收集（前→中→后），⭐ 这样"第 N 个候选是谁"是确定的，
 *    随机只决定下标。
 *
 * @return 打谁 —— ⚠️ 无效句柄 = **这一下整个没有**（距离不足 / 对面全倒）
 */
static FPersonHandle PickTarget(FXWWorld& World, const FActor& Me,
	const FBattleTeam& Mine, const FBattleTeam& Foes)
{
	TArray<FPersonHandle, TInlineAllocator<(int32)EBattleSlot::Num>> Reachable;

	const int32 MyRange = XWFormation::GetWeaponRange(World, Me.Handle);

	for (int32 Index = 0; Index < GetBattleSlotCount(); ++Index)
	{
		const FPersonHandle Handle = Foes.Slots[Index];
		if (!Handle.IsSet()) { continue; }

		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || !Person->IsStanding()) { continue; }

		// ⭐⭐ 按**有效位序**算距离 —— ⚠️ **倒下的人不占攻击距离**
		//    （用户 2026-09-19：「前面的人倒下了，就不占用攻击距离了」）。
		//    ⚠️ 距离不足就够不着这一个 —— ⭐ 不是换目标，是这一格不在候选里
		const int32 Distance = XWFormation::GetLiveAttackDistance(
			World, Mine, Me.Slot, Foes, (EBattleSlot)Index);

		if (MyRange < Distance) { continue; }

		Reachable.Add(Handle);
	}

	if (Reachable.Num() == 0) { return FPersonHandle(); }

	const int32 Pick = World.GetSimulationStream().RandRange(0, Reachable.Num() - 1);
	return Reachable[Pick];
}


// ---------------------------------------------------------------------------
// ⭐⭐ 演算器本体
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// ⭐⭐⭐ 战法发动层（⚠️⚠️ **临时接线**，2026-09-20 R28）
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **这一层是临时的**（用户 2026-09-20：「顺便可以**临时**给他们装一下副技能」）。
 *
 * ⭐ 它解的是一个很实在的缺口：**演算器从来不去看谁身上有什么战法** ——
 *    `FPerson::Skills` 里有 id、途径表里有 `FSkillDef`，⚠️ 但两者从没被接起来，
 *    ⭐⭐ 于是执行器写完也永远跑 0 条 op。
 *
 * ⚠️ 为什么说临时：
 *   - ⭐ 真正的装配是**四个槽位**（主技能 / 中立池 ×2 / 领域），⏳ 中立池还不存在
 *   - ⚠️ 这里只认**途径表里的那两条**（主技能 + 领域），⏳ 别的一律看不见
 *   - ⚠️ 没有「装备界面」，⭐ 谁有什么全靠 `GrantSkillsForRank` 发
 */
namespace
{
	/** ⭐ 这个人的途径定义 —— ⚠️ 查不到就是没途径（凡人） */
	const FPathwayDef* PathwayOf(const FXWWorld& World, FPersonHandle Handle)
	{
		return XWPantheonContent::FindPathway(World.GetPathwayOf(Handle));
	}

	/**
	 * ⭐⭐ 发动一条战法。
	 *
	 * ⚠️ 三档投射在这里落地 —— ⭐ `GetSignatureSkillRatio()` 也是到这一轮
	 *    才有了第一个调用方。
	 * ⚠️⚠️ 比例**只乘连续量与概率**：⭐ 离散量（`Count`）三档一律按 100% 给
	 *    （用户 2026-09-20 定）。
	 */
	FRunReport CastSkill(const FSkillDef& Skill, const FEffectContext& Ctx,
		ESequenceRank Rank, bool bRollProbability)
	{
		FRunReport Report;
		if (!Skill.IsValid() || Skill.Ops.Num() == 0) { return Report; }

		const float Ratio = GetSignatureSkillRatio(Rank);
		if (Ratio <= 0.0f) { return Report; }

		// ⚠️ 指挥战法**不掷** —— ⭐ 开场自动生效，持续整场
		if (bRollProbability)
		{
			const float Chance = Skill.Probability * Ratio;
			if (Ctx.World->GetSimulationStream().GetFraction() >= Chance)
			{
				return Report;
			}
		}

		// ⭐ 三档缩放：⚠️ 只动 `Magnitude`，**不动 `Count`**
		TArray<FEffectOp> Scaled = Skill.Ops;
		for (FEffectOp& Op : Scaled)
		{
			if (!FMath::IsNearlyEqual(Ratio, 1.0f)) { Op.Magnitude *= Ratio; }

			// ⭐ `Recast` 靠它排同名（⚠️ 不排会无限递归）
			Op.SourceSkillName = Skill.Name;
		}

		return XWEffectExec::Run(Scaled, Ctx, Skill.ScalingAttribute);
	}

	/** ⭐ 按类型挑：这个人在这个时机该发动哪一条 */
	void FireSkills(const FXWWorld& World, FPersonHandle Handle,
		ESkillType Wanted, const FEffectContext& Ctx, FRunReport& OutTotal)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		const FPathwayDef* Def = PathwayOf(World, Handle);
		if (!Person || !Def) { return; }

		const ESequenceRank Rank = Person->Rank;

		// --- ⭐ 主技能（槽 1）：⚠️ **初阶就有** ---
		if (Def->SignatureSkill.Type == Wanted
			&& Person->Skills.Contains(Def->SignatureSkill.Id))
		{
			OutTotal.Add(CastSkill(Def->SignatureSkill, Ctx, Rank,
				/*bRoll*/ Wanted != ESkillType::Command));
		}

		// --- ⭐ 领域（槽 4）：⚠️⚠️ **智天使及以上才开** ---
		if (Def->Domain.Type == Wanted
			&& Rank >= ESequenceRank::Angel
			&& Person->Skills.Contains(Def->Domain.Id))
		{
			// ⚠️ 领域不掷，⭐ 且不吃三档缩放（它不是主技能）
			OutTotal.Add(CastSkill(Def->Domain, Ctx,
				ESequenceRank::HighExtraordinary, /*bRoll*/ false));
		}
	}
}


FBattleResult Resolve(FXWWorld& World,
	const FBattleTeam& Attackers, const FBattleTeam& Defenders,
	const FBattleContext& Context)
{
	FBattleResult Result;

	const FCombatParams& Params = World.CombatParams;

	// --- ⭐ L1 布阵：收还站着的人（零随机）---
	//
	//   ⏳ 被动战法也在这一层生效 —— 阶段 3 还没有战法（🔗 阶段 7）。
	auto Collect = [&World](const FBattleTeam& Team, TArray<FPersonHandle>& Out)
	{
		for (int32 Index = 0; Index < GetBattleSlotCount(); ++Index)
		{
			const FPersonHandle Handle = Team.Slots[Index];
			if (!Handle.IsSet()) { continue; }

			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (Person && Person->IsStanding()) { Out.Add(Handle); }
		}
	};
	Collect(Attackers, Result.Attackers);
	Collect(Defenders, Result.Defenders);

	// ⚠️ 有一方没人站着 —— ⭐ 这仗**打不起来**，不是打了个 0 比 0
	if (Result.Attackers.Num() == 0 || Result.Defenders.Num() == 0)
	{
		return Result;
	}

	Result.bResolved = true;
	Result.bCityDefense = Context.IsCityDefense();

	const float DefMult = FMath::Max(1.0f, Context.DefenderDefenseMult);

	// --- ⭐⭐ 效果系统（阶段 7a）---
	//
	//   ⚠️ **一场仗一个，打完就没了**（用户 2026-09-19 定：效果只活在战斗内）。
	//   ⚠️⚠️ 现在它**一个效果都不会收到** —— ⭐ 施加效果的是战法，而战法在 7b。
	//      ⭐⭐ 但事件节点**现在就接上**：⚠️ 不接的话 7b 要回头改主循环，
	//         而那时候改动面会大得多。🔗 H-58。
	FBattleEffects Effects;

	// --- ⭐⭐⭐ 执行上下文（R27）---
	//
	//   ⚠️ 传了它，`Dispatch` 命中的触发器才会**真的跑** ——
	//      ⭐ 不传就只是数一数有几条本该触发（那是 7a~R26 的行为）。
	//   ⚠️⚠️ `CasterSide` / `OtherSide` **每个行动者都要换** ——
	//      ⭐ 「我军」「敌军」是相对施法者说的。
	FEffectContext Ctx;
	Ctx.World = &World;
	Ctx.Effects = &Effects;
	Ctx.Params = &Params;
	Ctx.CasterSide = &Attackers;
	Ctx.OtherSide = &Defenders;

	// --- ⭐⭐ R29：把三个动词缺的那几样塞进去 ---

	/** ⭐ 谁欠几次额外行动 —— ⚠️ 下面主循环消费它 */
	TMap<FPersonHandle, int32> PendingExtra;
	Ctx.PendingExtraActions = &PendingExtra;

	/** ⭐ 本回合已经行动过的人（`TargetHasActed` 读它） */
	TSet<FPersonHandle> ActedThisRound;
	Ctx.ActedThisRound = &ActedThisRound;

	// ⭐ `Recast` 的随机池：场上所有人的**主动**主技能
	for (bool bSide : { true, false })
	{
		const FBattleTeam& Team = bSide ? Attackers : Defenders;
		for (const FPersonHandle& H : Team.Slots)
		{
			if (!H.IsSet()) { continue; }
			if (const FPathwayDef* Def = PathwayOf(World, H))
			{
				if (Def->SignatureSkill.Type == ESkillType::Active
					&& Def->SignatureSkill.IsValid())
				{
					Ctx.ActiveSkillPool.Add(&Def->SignatureSkill);
				}
			}
		}
	}

	// ⚠️ 施法入口 —— ⭐ 执行器不认识战法发动层，由这里递进去
	Ctx.CastSkill = [&World](const FSkillDef& Skill, const FEffectContext& SubCtx)
	{
		const FPerson* P = World.GetEntities().FindPerson(SubCtx.Caster);
		const ESequenceRank Rank = P ? P->Rank : ESequenceRank::Mortal;
		return CastSkill(Skill, SubCtx, Rank, /*bRoll*/ false);
	};

	// ⭐⭐ 布阵：**被动战法**在这里建立
	{
		Effects.Dispatch(World, EBattleEvent::Setup, FPersonHandle(), &Ctx);

		for (bool bAttackerSide : { true, false })
		{
			const FBattleTeam& Team = bAttackerSide ? Attackers : Defenders;
			Ctx.CasterSide = bAttackerSide ? &Attackers : &Defenders;
			Ctx.OtherSide  = bAttackerSide ? &Defenders : &Attackers;

			for (const FPersonHandle& H : Team.Slots)
			{
				if (!H.IsSet()) { continue; }
				Ctx.Caster = H;
				FireSkills(World, H, ESkillType::Passive, Ctx, Result.SkillReport);
			}
		}
	}

	// ⭐ 准备回合：⏳ 指挥（**领域**）在这里发动，按敏捷降序（7b）
	//    ⚠️ 领域是天使才有的能力，⭐ 所以凡人互砍时这一层**本来就该是空的**。
	// ⭐⭐ 准备回合：**领域（指挥）**在这里发动 ——
	//    ⚠️ 领域是天使才有的能力，⭐ 所以凡人互砍时这一层**本来就该是空的**。
	{
		Effects.Dispatch(World, EBattleEvent::PrepareRound, FPersonHandle(), &Ctx);

		for (bool bAttackerSide : { true, false })
		{
			const FBattleTeam& Team = bAttackerSide ? Attackers : Defenders;
			Ctx.CasterSide = bAttackerSide ? &Attackers : &Defenders;
			Ctx.OtherSide  = bAttackerSide ? &Defenders : &Attackers;

			for (const FPersonHandle& H : Team.Slots)
			{
				if (!H.IsSet()) { continue; }
				Ctx.Caster = H;
				FireSkills(World, H, ESkillType::Command, Ctx, Result.SkillReport);
			}
		}
	}

	// --- ⏳ L2 准备回合：指挥（**领域**）在这里发动，按敏捷降序 ---
	//
	//   ⚠️⚠️ **阶段 3 这一层是空的** —— 领域是天使才有的能力，
	//      ⭐ 而途径能力整套在阶段 7（🔗 H-47 / H-35）。
	//   ⭐ 留着这段注释是为了它不会被当成"忘了写" —— 它是**有意空着**的。

	// --- ⭐⭐ L3 正式回合（最多 8 回合）---
	TArray<FActor> Order;

	for (int32 Round = 1; Round <= FMath::Max(1, Params.RoundsPerBattle); ++Round)
	{
		Result.Rounds = Round;

		Ctx.Round = Round;
		ActedThisRound.Reset();   // ⭐ 「本回合已行动」每回合重来
		Effects.Dispatch(World, EBattleEvent::RoundBegin, FPersonHandle(), &Ctx);

		// ⚠️ 每回合重建定序，⭐ 但本回合内**不再重排**（率土：定序后冻结）
		BuildOrder(World, Attackers, Defenders, Order);

		for (const FActor& Actor : Order)
		{
			// ⭐⭐ 「重伤不能攻击」（2026-09-06 用户定）——
			//    ⚠️ 这一回合里倒下的人当场退出，⭐ 否则倒下没有战术代价
			{
				const FPerson* Me = World.GetEntities().FindPerson(Actor.Handle);
				if (!Me || !Me->IsStanding()) { continue; }
			}

			Effects.ExpireAt(EExpireAnchor::OwnerTurnBegin, Actor.Handle);
			Effects.ExpireAt(EExpireAnchor::SourceTurnBegin, Actor.Handle);

			// ⭐⭐ 换边 —— ⚠️ 「我军 / 敌军」是**相对当前行动者**说的
			Ctx.Caster = Actor.Handle;
			Ctx.CasterSide = Actor.bAttacker ? &Attackers : &Defenders;
			Ctx.OtherSide  = Actor.bAttacker ? &Defenders : &Attackers;
			Ctx.AttackTarget = FPersonHandle();
			Ctx.TriggerSource = FPersonHandle();
			Ctx.TriggerTarget = FPersonHandle();
			Ctx.TriggerDamage = 0.0f;

			Effects.Dispatch(World, EBattleEvent::ActorTurnBegin, Actor.Handle, &Ctx);

			// ⭐⭐ 控制 = **行动权限**，不是「跳过这个人」 ——
			//    ⚠️ 他不能普攻，不等于他身上已经建立的效果停掉。
			//    ⏳ 现在没有任何限制效果，⭐ 所以这几项恒为 true。
			const FActionRights Rights = Effects.GetRights(Actor.Handle);

			// --- ⭐⭐ ① 主动战法判定 ---
			//
			//   ⚠️ 控制类的「犹豫」就关在这一项上（参照 §3-八：控制 = 行动权限）
			if (Rights.bCanCastActive)
			{
				Effects.Dispatch(World, EBattleEvent::ActiveSkillRolled,
					Actor.Handle, &Ctx);
				FireSkills(World, Actor.Handle, ESkillType::Active, Ctx,
					Result.SkillReport);
			}

			// --- ⭐ ② 普通攻击 ---
			//
			//   ⚠️⚠️ 普攻没发生 → **不产生 `BasicAttackCompleted`** →
			//      ⭐ 依赖它的追击自然没有触发机会。
			//      ⚠️ 别写成「禁用他的追击战法」—— 那是把依赖关系抄近路。
			if (!Rights.bCanBasicAttack)
			{
				Effects.Dispatch(World, EBattleEvent::ActorTurnEnd, Actor.Handle, &Ctx);
				Effects.ExpireAt(EExpireAnchor::OwnerTurnEnd, Actor.Handle);
				continue;
			}

			Effects.Dispatch(World, EBattleEvent::AttackDeclared, Actor.Handle, &Ctx);

			const FBattleTeam& MyTeam = Actor.bAttacker ? Attackers : Defenders;
			const FBattleTeam& Foes = Actor.bAttacker ? Defenders : Attackers;
			const FPersonHandle TargetHandle = PickTarget(World, Actor, MyTeam, Foes);

			// ⚠️⚠️ 够不着 → **这一下整个没有**（率土：距离不足则不进行普攻）。
			//    ⭐ 现在武器射程恒为 1，于是只有 `前 vs 前` 打得到 ——
			//       ⚠️ 中位与后位全程站着**不是 bug**（🔗 H-50）。
			if (!TargetHandle.IsSet())
			{
				Effects.Dispatch(World, EBattleEvent::ActorTurnEnd, Actor.Handle, &Ctx);
				Effects.ExpireAt(EExpireAnchor::OwnerTurnEnd, Actor.Handle);
				continue;
			}

			// ⭐⭐ 三个目标分开记（阶段 7a）——
			//    ⚠️ 「**原目标**受到攻击时」与「**实际承伤者**受到伤害时」
			//       是两个不同的触发条件，⭐ 只记一个就永远分不开。
			//    ⏳ 挑衅 / 暴走 改 `SelectedTarget`，援护改 `DamageReceiver`（7b）。
			FDamageRouting Routing = FDamageRouting::Direct(TargetHandle);
			Ctx.AttackTarget = TargetHandle;
			Effects.Dispatch(World, EBattleEvent::TargetSelected, Actor.Handle, &Ctx);

			// ⚠️ 每一下都重新取指针 —— ⭐ 别跨循环缓存，注册表随时可能挪动
			const FPerson* Me = World.GetEntities().FindPerson(Actor.Handle);
			const FPerson* Foe = World.GetEntities().FindPerson(Routing.DamageReceiver);
			if (!Me || !Foe) { continue; }

			FCombatStats Mine = XWCombat::GetStatsFor(*Me, Params);
			const FCombatStats Theirs = XWCombat::GetStatsFor(*Foe, Params);

			// ⭐ 城墙加值：⚠️ 攻方打守方时，守方的**防**乘它。
			//    ⭐ 守方还手时不乘任何加值 —— ⚠️ 城防里没有会开火的设施。
			float ThisDefMult = 1.0f;
			if (Actor.bAttacker) { ThisDefMult = DefMult; }

			// ⭐⭐ 伤害（阶段 4）：属性基础伤害 + 主伤害。
			//    ⚠️ 每一下都重新掷 —— ⭐ 那一掷就是普攻波动本身。
			//    ⏳ `DamageRate` 普攻恒为 1.0；战法带自己的（阶段 7）。
			const float Roll = XWCombat::RollBaseDamage(World);
			const float Damage = XWCombat::ComputeAttackDamage(
				Mine, Theirs, Params, Roll, /*DamageRate*/ 1.0f, ThisDefMult);

			// ⭐ 伤害算出来了，⚠️ **还没落到人身上** —— ⏳ 规避/拦截在这里（7b）
			Effects.Dispatch(World, EBattleEvent::BeforeDamage, Actor.Handle, &Ctx);

			FPerson* Victim = World.GetEntities().FindPerson(Routing.DamageReceiver);
			if (!Victim) { continue; }

			const bool bDowned = XWCombat::ApplyDamage(*Victim, Damage, Params);

			// ⭐⭐ 填「**是谁打了谁、打了多少**」——
			//    ⚠️⚠️ R23 把这两个弄反过一次（「目下无活物」会去削自己人），
			//       ⭐ 所以这里写全，不省。
			Ctx.TriggerSource = Actor.Handle;
			Ctx.TriggerTarget = Routing.DamageReceiver;
			Ctx.TriggerDamage = Damage;

			Effects.Dispatch(World, EBattleEvent::DamageApplied, Actor.Handle, &Ctx);

			FCombatBlow Blow;
			Blow.Attacker = Actor.Handle;
			Blow.Defender = Routing.DamageReceiver;
			Blow.Round = Round;
			Blow.Damage = Damage;
			Blow.bDowned = bDowned;
			Result.Blows.Add(Blow);

			if (bDowned)
			{
				Result.Downed.Add(Routing.DamageReceiver);

				// ⚠️ 来源倒下后效果留不留，⭐ 由效果自己说了算
				Effects.OnSourceWounded(Routing.DamageReceiver);
				Effects.Dispatch(World, EBattleEvent::UnitBecameWounded,
					Routing.DamageReceiver, &Ctx);
			}

			Effects.Dispatch(World, EBattleEvent::AfterDamage, Actor.Handle, &Ctx);

			// ⭐⭐ 一次普攻走完 —— ⚠️ **追击就挂在这个节点上**（7b）
			Effects.Dispatch(World, EBattleEvent::BasicAttackCompleted, Actor.Handle, &Ctx);

			// --- ⭐⭐ ③ 追击 ---
			//
			//   ⚠️⚠️ 它挂在**普攻完成之后** —— ⭐ 普攻没发生（怯战 / 够不着）
			//      就走不到这儿，⚠️ 那正是「不要去禁用他的追击战法」的落地方式。
			FireSkills(World, Actor.Handle, ESkillType::Pursuit, Ctx,
				Result.SkillReport);

			// ⏳ ③ 追击战法判定 —— 7b

			Effects.Dispatch(World, EBattleEvent::ActorTurnEnd, Actor.Handle, &Ctx);
			Effects.ExpireAt(EExpireAnchor::OwnerTurnEnd, Actor.Handle);

			// ⭐ 记进「本回合已行动」（`TargetHasActed` 读它）
			ActedThisRound.Add(Actor.Handle);
		}

		Effects.Dispatch(World, EBattleEvent::RoundEnd, FPersonHandle(), &Ctx);
		Effects.ExpireAt(EExpireAnchor::RoundEnd, FPersonHandle());

		// --- ⭐⭐ 回合末：**伤兵烂掉一部分**（2026-09-19 阶段 5）---
		//
		//   ⚠️⚠️ 「伤兵池 × 0.87」的含义是**伤兵会随时间变成真的阵亡**：
		//
		//   ```
		//   第 1 回合掉 100 血 → 92 进池
		//   第 2 回合  92 × 0.87 = 80    ⚠️ 那 12 变成阵亡了
		//   第 8 回合  92 × 0.87⁷ ≈ 35   ⭐ 只剩三成多捞得回来
		//   ```
		//
		//   ⭐ 率土用它逼「恢复战法要早用」。
		//   ⚠️⚠️ 我们战斗内**还没有恢复手段**（治疗战法在阶段 7）——
		//      ⭐ 所以它现在唯一的效果是：**这场仗拖得越久，
		//         打完能带回城恢复的越少**，速战速决更划算。
		//
		//   ⚠️ 对**两边的所有参战者**都算 —— 倒下的人也一样烂。
		{
			const float Decay = FMath::Clamp(Params.WoundedDecayPerRound, 0.0f, 1.0f);

			auto DecayTeam = [&World, Decay](const TArray<FPersonHandle>& Team)
			{
				for (FPersonHandle Handle : Team)
				{
					if (FPerson* Person = World.GetEntities().FindPerson(Handle))
					{
						Person->WoundedTroops *= Decay;
					}
				}
			};
			DecayTeam(Result.Attackers);
			DecayTeam(Result.Defenders);
		}

		// ⭐ 一方全倒了就收兵 —— ⚠️ 剩下的回合没有意义
		if (!AnyStanding(World, Result.Attackers)
			|| !AnyStanding(World, Result.Defenders))
		{
			break;
		}
	}

	// --- ⭐ 胜负判定 ---
	//
	//   ⚠️ 两个都是 `false` 就是**平局** —— ⭐ 8 回合打完双方都有人站着。
	//      率土的口径是「攻方视为没打下来」，⭐ 而 `bAttackerWon = false`
	//      已经表达了这件事，不需要第三个字段。
	Effects.Dispatch(World, EBattleEvent::BattleEnd, FPersonHandle(), &Ctx);

	// ⚠️ 不用显式清 —— ⭐ `Effects` 是局部变量，出作用域就没了。
	//    ⭐⭐ 那正是「效果只活在战斗内」的落地形态：**没有清理代码可以漏写**。

	Result.bAttackerWon = !AnyStanding(World, Result.Defenders);
	Result.bDefenderWon = !AnyStanding(World, Result.Attackers);

	// --- ⭐⭐ 响动（2026-09-06 用户定：分档很陡）---
	//
	//   ⚠️ 按**参战者**算，不按挥击次数 —— ⭐ 否则打得久 = 更吵，
	//      而用户说的是**谁**在打，不是打了多久。
	//   ⚠️ 所以这里遍历的是**开打时的名单**，不是最后那次 `Order`
	//      （⭐ 后者已经把倒下的人滤掉了）。
	auto AddClamor = [&World, &Params, &Result](const TArray<FPersonHandle>& Team)
	{
		for (FPersonHandle Handle : Team)
		{
			if (const FPerson* Person = World.GetEntities().FindPerson(Handle))
			{
				Result.Clamor += ClamorOf(*Person, Params);
			}
		}
	};
	AddClamor(Result.Attackers);
	AddClamor(Result.Defenders);

	World.PendingCombatClamor += Result.Clamor;

	return Result;
}

} // namespace XWBattle
