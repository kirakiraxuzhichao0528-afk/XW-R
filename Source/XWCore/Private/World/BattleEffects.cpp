// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleEffects.h"
#include "World/EffectHost.h"
#include "Entity/StatusTable.h"
#include "World/BattleState.h"
#include "World/Combat.h"
#include "World/NeutralSkillPool.h"

#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"
#include "World/EffectExecutor.h"
#include "Core/XWText.h"

const TCHAR* GetBattleEventName(EBattleEvent Event)
{
	switch (Event)
	{
	case EBattleEvent::Setup:                return XWText::Ptr(TEXT("Enum.EBattleEvent.Setup"));
	case EBattleEvent::PrepareRound:         return XWText::Ptr(TEXT("Enum.EBattleEvent.PrepareRound"));
	case EBattleEvent::RoundBegin:           return XWText::Ptr(TEXT("Enum.EBattleEvent.RoundBegin"));
	case EBattleEvent::ActorTurnBegin:       return XWText::Ptr(TEXT("Enum.EBattleEvent.ActorTurnBegin"));
	case EBattleEvent::ActiveSkillRolled:    return XWText::Ptr(TEXT("Enum.EBattleEvent.ActiveSkillRolled"));
	case EBattleEvent::AttackDeclared:       return XWText::Ptr(TEXT("Enum.EBattleEvent.AttackDeclared"));
	case EBattleEvent::TargetSelected:       return XWText::Ptr(TEXT("Enum.EBattleEvent.TargetSelected"));
	case EBattleEvent::BeforeDamage:         return XWText::Ptr(TEXT("Enum.EBattleEvent.BeforeDamage"));
	case EBattleEvent::DamageApplied:        return XWText::Ptr(TEXT("Enum.EBattleEvent.DamageApplied"));
	case EBattleEvent::AfterDamage:          return XWText::Ptr(TEXT("Enum.EBattleEvent.AfterDamage"));
	case EBattleEvent::BasicAttackCompleted: return XWText::Ptr(TEXT("Enum.EBattleEvent.BasicAttackCompleted"));
	case EBattleEvent::UnitBecameWounded:    return XWText::Ptr(TEXT("Enum.EBattleEvent.UnitBecameWounded"));
	case EBattleEvent::StatusConsumed:       return XWText::Ptr(TEXT("Enum.EBattleEvent.StatusConsumed"));
	case EBattleEvent::PursuitAttempted:     return XWText::Ptr(TEXT("Enum.EBattleEvent.PursuitAttempted"));
	case EBattleEvent::ActorTurnEnd:         return XWText::Ptr(TEXT("Enum.EBattleEvent.ActorTurnEnd"));
	case EBattleEvent::RoundEnd:             return XWText::Ptr(TEXT("Enum.EBattleEvent.RoundEnd"));
	case EBattleEvent::BattleEnd:            return XWText::Ptr(TEXT("Enum.EBattleEvent.BattleEnd"));
	case EBattleEvent::ActiveSkillFired:     return XWText::Ptr(TEXT("Enum.EBattleEvent.ActiveSkillFired"));
	case EBattleEvent::PursuitFired:         return XWText::Ptr(TEXT("Enum.EBattleEvent.PursuitFired"));
	case EBattleEvent::BeforeDealDamage:     return XWText::Ptr(TEXT("Enum.EBattleEvent.BeforeDealDamage"));
	case EBattleEvent::ControlAboutToApply:  return XWText::Ptr(TEXT("Enum.EBattleEvent.ControlAboutToApply"));
	case EBattleEvent::StatusApplied:        return XWText::Ptr(TEXT("Enum.EBattleEvent.StatusApplied"));
	case EBattleEvent::AttributeLowered:     return XWText::Ptr(TEXT("Enum.EBattleEvent.AttributeLowered"));
	case EBattleEvent::Evaded:               return XWText::Ptr(TEXT("Enum.EBattleEvent.Evaded"));
	default:                                return XWText::Ptr(TEXT("Enum.EBattleEvent.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetBattleEventName */
const TCHAR* GetBattleEventId(EBattleEvent Value)
{
	switch (Value)
	{
	case EBattleEvent::Setup: return TEXT("Setup");
	case EBattleEvent::PrepareRound: return TEXT("PrepareRound");
	case EBattleEvent::RoundBegin: return TEXT("RoundBegin");
	case EBattleEvent::ActorTurnBegin: return TEXT("ActorTurnBegin");
	case EBattleEvent::ActiveSkillRolled: return TEXT("ActiveSkillRolled");
	case EBattleEvent::AttackDeclared: return TEXT("AttackDeclared");
	case EBattleEvent::TargetSelected: return TEXT("TargetSelected");
	case EBattleEvent::BeforeDamage: return TEXT("BeforeDamage");
	case EBattleEvent::DamageApplied: return TEXT("DamageApplied");
	case EBattleEvent::AfterDamage: return TEXT("AfterDamage");
	case EBattleEvent::BasicAttackCompleted: return TEXT("BasicAttackCompleted");
	case EBattleEvent::UnitBecameWounded: return TEXT("UnitBecameWounded");
	case EBattleEvent::StatusConsumed: return TEXT("StatusConsumed");
	case EBattleEvent::PursuitAttempted: return TEXT("PursuitAttempted");
	case EBattleEvent::ActorTurnEnd: return TEXT("ActorTurnEnd");
	case EBattleEvent::RoundEnd: return TEXT("RoundEnd");
	case EBattleEvent::BattleEnd: return TEXT("BattleEnd");
	case EBattleEvent::ActiveSkillFired: return TEXT("ActiveSkillFired");
	case EBattleEvent::PursuitFired: return TEXT("PursuitFired");
	case EBattleEvent::BeforeDealDamage: return TEXT("BeforeDealDamage");
	case EBattleEvent::ControlAboutToApply: return TEXT("ControlAboutToApply");
	case EBattleEvent::StatusApplied: return TEXT("StatusApplied");
	case EBattleEvent::AttributeLowered: return TEXT("AttributeLowered");
	case EBattleEvent::Evaded: return TEXT("Evaded");
	default: return TEXT("?");
	}
}

// ---------------------------------------------------------------------------
// ⭐⭐ 施加：免疫 → 冲突 → 创建或更新
// ---------------------------------------------------------------------------

int32 FBattleEffects::Apply(FEffectInstance Effect)
{
	if (!Effect.Owner.IsSet()) { return INDEX_NONE; }

	// --- ⭐ ① 免疫 —— ⚠️ 它**阻止新状态**，不清除已有的 ---
	if (IsImmuneTo(Effect.Owner, Effect.ImmunityTags)) { return INDEX_NONE; }

	// --- ②a 刷新与冲突（L9c 术式搭配，用户定 5 甲；率土「刷新、冲突、消失」）---
	//   同一个人身上、同一条术式打出的同一种修正（属性、伤害、治疗；类别、伤害类型、增减益、层、标签都一样），不管是谁施加的：
	//   同一回合别人又施加一次 = 冲突，后到的作废；不同回合 = 刷新，强的留下（一样强只重置回合数），不再叠成两份。
	//   不管：领域的常驻效果（领域自己按站位增删）、写了叠层的、写了分组的（走下面的分组规则）
	if (Effect.StackGroup.IsNone() && !Effect.SourceSkill.IsNone() && !Effect.Snapshot.Contains(TEXT("MaxStacks")) && !Effect.Tags.Contains(FName(TEXT("Domain.Aura")))
		&& (Effect.Category == EEffectCategory::AttributeModifier || Effect.Category == EEffectCategory::DamageModifier || Effect.Category == EEffectCategory::HealingModifier))
	{
		for (FEffectInstance& Existing : Effects)
		{
			if (Existing.Owner != Effect.Owner || Existing.SourceSkill != Effect.SourceSkill || Existing.Category != Effect.Category || Existing.Filter != Effect.Filter
				|| Existing.bBeneficial != Effect.bBeneficial || Existing.Layer != Effect.Layer || Existing.Tags != Effect.Tags || Existing.Snapshot.Contains(TEXT("MaxStacks"))) { continue; }
			const float* Then = Existing.Snapshot.Find(TEXT("AppliedTurn"));
			const float* Now = Effect.Snapshot.Find(TEXT("AppliedTurn"));
			if (Existing.Source != Effect.Source && Then && Now && *Then == *Now) { return INDEX_NONE; }   // 冲突：先到的算
			if (FMath::Abs(Effect.Magnitude) > FMath::Abs(Existing.Magnitude))   // 刷新：新的更强就换上
			{
				const int32 KeptId = Existing.Id;
				Effect.Id = KeptId;
				Existing = MoveTemp(Effect);
				return KeptId;
			}
			Existing.RemainingRounds = FMath::Max(Existing.RemainingRounds, Effect.RemainingRounds);   // 一样强或更弱：只重置回合数
			if (Then && Now) { Existing.Snapshot.Add(TEXT("AppliedTurn"), *Now); }
			return Existing.Id;
		}
	}

	// --- ⭐⭐ ② 冲突（②号表）---
	//
	//   ⚠️⚠️ 「同类效果冲突」**不能是一句全局规则** —— ⭐ 至少要看
	//      同不同组、是不是同一来源、作用在造成还是受到的伤害上。
	//   ⏳ 现在只按 `StackGroup` 分组；🔗 7b 有真内容时补 `FStackRule` 表。
	if (!Effect.StackGroup.IsNone())
	{
		for (FEffectInstance& Existing : Effects)
		{
			if (Existing.Owner != Effect.Owner) { continue; }
			if (Existing.StackGroup != Effect.StackGroup) { continue; }

			switch (Effect.StackPolicy)
			{
			case EStackPolicy::Reject:
				// ⚠️ 原效果在，新的**不生效** —— ⭐ 不是失败，是被拒绝
				return INDEX_NONE;

			case EStackPolicy::RefreshDuration:
				// ⭐ 只重置到期，⚠️ 不增强度
				Existing.RemainingRounds = Effect.RemainingRounds;
				Existing.RemainingTriggers = Effect.RemainingTriggers;
				Existing.RemainingEffects = Effect.RemainingEffects;
				Existing.AnchorUnit = Effect.AnchorUnit;
				return Existing.Id;

			case EStackPolicy::StackCount:
				++Existing.StackCount;
				return Existing.Id;

			case EStackPolicy::KeepStronger:
				if (Effect.Magnitude <= Existing.Magnitude) { return Existing.Id; }
				// ⚠️ 新的更强 —— 落到 Replace
				// fallthrough
			case EStackPolicy::Replace:
			{
				const int32 KeptId = Existing.Id;
				Effect.Id = KeptId;
				Existing = MoveTemp(Effect);
				return KeptId;
			}

			case EStackPolicy::Independent:
			default:
				break;   // ⭐ 并存，继续往下走
			}
		}
	}

	// --- ⭐ ③ 创建 ---
	Effect.Id = NextId++;

	// ⚠️ 在**施加它的那个事件内部**是否立刻算掉一次计数（生命周期那条坑）
	// ⚠️ 只扣**触发次数** —— ⭐ 「在施加它的那个事件内部算不算一次触发」
	//    与「持续几回合」是两件事（参照 §3-六）。
	if (Effect.bIncludeCurrentEvent && Effect.RemainingTriggers > 0)
	{
		--Effect.RemainingTriggers;
	}

	Effects.Add(MoveTemp(Effect));
	return Effects.Last().Id;
}


int32 FBattleEffects::Remove(TFunctionRef<bool(const FEffectInstance&)> Filter)
{
	// ⚠️ 与**免疫**是两回事：⭐ 移除只清已有的，不阻止之后再被施加。
	return Effects.RemoveAll([&Filter](const FEffectInstance& E)
	{
		return Filter(E);
	});
}

void FBattleEffects::GetEffectsOn(FPersonHandle Person,
	TArray<const FEffectInstance*>& Out) const
{
	Out.Reset();

	// ⚠️ 按数组顺序 = 施加顺序 —— ⭐ 确定性
	for (const FEffectInstance& Effect : Effects)
	{
		if (Effect.Owner == Person) { Out.Add(&Effect); }
	}
}

FActionRights FBattleEffects::GetRights(FPersonHandle Person) const
{
	FActionRights Rights;

	// ⭐⭐ 控制是**减法**：每个限制效果关掉一项权限。
	//    ⚠️ 没有任何效果时**全开** —— 这正是现在的状态（7a 没有内容）。
	for (const FEffectInstance& Effect : Effects)
	{
		if (Effect.Owner != Person) { continue; }
		if (Effect.Category != EEffectCategory::ActionRestriction) { continue; }

		// ⏳ 具体关掉哪一项由**标签**决定 —— 🔗 词条在 7b 定。
		//    ⚠️ 这里刻意不写 `if (Tag == "怯战")` 之类：
		//       ⭐ 那会把词条硬编码进骨架，而词条还没设计。
		for (const FName& Tag : Effect.Tags)
		{
			if (Tag == TEXT("NoBasicAttack"))  { Rights.bCanBasicAttack = false; }
			else if (Tag == TEXT("NoActive"))  { Rights.bCanCastActive = false; }
			else if (Tag == TEXT("NoPrepared")){ Rights.bCanCompletePrepared = false; }
			else if (Tag == TEXT("NoCounter")) { Rights.bCanCounterattack = false; }
			else if (Tag == TEXT("NoHealing")) { Rights.bCanReceiveHealing = false; }
			else if (Tag == TEXT("NoOwnTarget")){ Rights.bCanChooseOwnTarget = false; }
		}
	}

	return Rights;
}

bool FBattleEffects::IsImmuneTo(FPersonHandle Person, const TArray<FName>& Tags) const
{
	if (Tags.Num() == 0) { return false; }

	for (const FEffectInstance& Effect : Effects)
	{
		if (Effect.Owner != Person) { continue; }
		if (Effect.Category != EEffectCategory::Immunity) { continue; }

		// ⚠️ 免疫只挡**文本列出的**那几种 —— ⭐ 不能推导成「免疫一切减益」
		for (const FName& Tag : Tags)
		{
			if (Effect.Tags.Contains(Tag)) { return true; }
		}
	}

	return false;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 派发
// ---------------------------------------------------------------------------

int32 FBattleEffects::Dispatch(FXWWorld& World, EBattleEvent Event,
	FPersonHandle Actor, const FEffectContext* Ctx)
{
	// ⚠️⚠️ 程序兜底 —— ⭐ 它**不能代替战斗规则**：
	//    「子事件能不能再触发同一个效果」该由效果自己说了算。
	if (DispatchDepth >= MaxDispatchDepth) { return 0; }

	++DispatchDepth;
	int32 Fired = 0;

	// ⚠️ 先拷一份 Id 列表 —— ⭐ 触发过程中可能施加新效果，
	//    直接遍历原数组会在扩容时失效。
	TArray<int32> Candidates;
	for (const FEffectInstance& Effect : Effects)
	{
		if (Effect.Trigger == Event) { Candidates.Add(Effect.Id); }
	}

	for (int32 Id : Candidates)
	{
		FEffectInstance* Effect = Effects.FindByPredicate(
			[Id](const FEffectInstance& E) { return E.Id == Id; });

		if (!Effect) { continue; }   // ⚠️ 这一轮里被移除了
		if (Effect->RemainingTriggers == 0) { continue; }

		// ⚠️ `Actor` 为空 = 回合级节点，⭐ 不按行动者过滤
		if (Actor.IsSet() && Effect->Owner != Actor) { continue; }

		// 只认某类伤害触发的（劫火燎原野：只认持续伤害；第 4 步 4e-2b2）：攻击 / 策略看类型，其余看来源
		if (Effect->Category == EEffectCategory::Trigger && Effect->Filter != EDamageFilter::All)
		{
			if (!Ctx || Ctx->TriggerHitSource == EDamageFilter::Num) { continue; }
			const bool bMatch = Effect->Filter == EDamageFilter::Physical ? !Ctx->bTriggerStrategy
				: Effect->Filter == EDamageFilter::Strategy ? Ctx->bTriggerStrategy : Ctx->TriggerHitSource == Effect->Filter;
			if (!bMatch) { continue; }
		}
		// 每回合限一次（劫火燎原野、回响万门廊；4e-2b2）：这一回合的第一次就算用掉，掷没掷中都算
		if (Effect->Snapshot.Contains(TEXT("OncePerRound")))
		{
			const float Turn = (float)World.GetCurrentTurn();
			if (Effect->Snapshot.FindRef(TEXT("LastRound"), -1.0f) == Turn) { continue; }
			Effect->Snapshot.Add(TEXT("LastRound"), Turn);
		}

		// --- ⭐ 概率判定 —— ⚠️⚠️ **必须走世界随机流** ---
		if (Effect->Probability < 1.0f)
		{
			// 没触发的回合几率涨、触发后清零（御风逐猎场；第 4 步 4e-2b1）
			const float* Grow = Effect->Snapshot.Find(TEXT("MissGrow"));
			const float Misses = Effect->Snapshot.FindRef(TEXT("Misses"));
			const float Chance = Effect->Probability + (Grow ? *Grow * Misses : 0.0f);
			const float Roll = World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : World.GetRandom(EXWRandom::Effects).GetFraction();
			if (Roll >= Chance)
			{
				if (Grow) { Effect->Snapshot.Add(TEXT("Misses"), Misses + 1.0f); }
				continue;
			}
			if (Grow) { Effect->Snapshot.Add(TEXT("Misses"), 0.0f); }
		}

		// --- ⭐⭐⭐ 这里**真的执行**了（2026-09-20，R27）---
		//
		//   ⚠️ 7a~R26 之间这里只有 `++Fired` —— ⭐ 那正是 旧 H-58 的形状。
		//   ⭐⭐ 现在：命中的触发器跑自己的 `SubOps`。
		//
		//   ⚠️⚠️ `Ctx == nullptr` 时**仍然只数不跑** —— ⭐ 那是留给
		//      「只想知道有几条会触发」的调用方，⚠️ 不是退化路径。
		if (FiringIds.Contains(Id)) { continue; }   // 自己子指令打出的伤害不再触发自己（ER-6-11g c3a）

		// 血线（ER-6-11g c3c）：这一下把神性从某条线以上打到线以下、这条线这场还没触发过 → 每条跌破的线各跑一次
		int32 Times = 1;
		if (Effect->Snapshot.Contains(TEXT("Line0")))
		{
			Times = 0;
			if (Ctx != nullptr && Ctx->TriggerHpRatioBefore >= 0.0f)
			{
				for (int32 L = 0; ; ++L)
				{
					const float* Line = Effect->Snapshot.Find(FName(*FString::Printf(TEXT("Line%d"), L)));
					if (!Line) { break; }
					const FName Crossed(*FString::Printf(TEXT("Crossed%d"), L));
					if (Effect->Snapshot.Contains(Crossed)) { continue; }
					if (Ctx->TriggerHpRatioBefore >= *Line && Ctx->TriggerHpRatioAfter < *Line)
					{
						Effect->Snapshot.Add(Crossed, 1.0f);
						++Times;
					}
				}
			}
			if (Times == 0) { continue; }
		}

		bool bTookEffect = true;   // 只数不跑、没有子指令的：触发了就算生效
		if (Ctx != nullptr && Effect->SubOps.Num() > 0)
		{
			// ⭐ 触发器自己的上下文：⚠️ **施法者是效果的来源**，不是当前行动者
			FEffectContext SubCtx = *Ctx;
			SubCtx.Caster = Effect->Source;
			SubCtx.SkillId = Effect->SourceSkill;
			SubCtx.Round = XWBattleState::GetEngagedRound(World, Effect->Source);   // 交战回合按施法者（c5b）
			if (const float* Branches = Effect->Snapshot.Find(TEXT("TwoBranches")))   // 二选一（千军夺帅；c6）；N 选 1 存的是 N（诡术大师；L5e）
			{
				const int32 N = *Branches >= 3.0f ? (int32)*Branches : 2;
				const float Roll = World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : World.GetRandom(EXWRandom::Effects).GetFraction();
				SubCtx.Branch = FMath::Clamp((int32)(Roll * N), 0, N - 1) + 1;
			}
			// 子指令打出的伤害按挂它的术式类型算来源（追击术式挂的算追击，其余算主动；ER-6-11g c3a）
			const FNeutralSkillDef* From = XWEffectHost::FindSkill(Effect->SourceSkill);
			SubCtx.HitSource = From && From->Kind == ESkillKind::Pursuit ? EDamageFilter::PursuitSkill : EDamageFilter::ActiveSkill;

			// ⭐ 把「这个触发器已经触发过几次」递给条件判定（`CumulativeCount`）
			SubCtx.TriggerFireCount = Effect->FireCount;

			// ⚠️ 拷一份再跑 —— ⭐ 执行过程中可能施加新效果，`Effect` 指针会失效
			const TArray<FEffectOp> Ops = Effect->SubOps;
			FiringIds.Add(Id);
			FRunReport R;
			for (int32 T = 0; T < Times; ++T) { R.Add(XWEffectExec::Run(Ops, SubCtx)); }
			FiringIds.Remove(Id);

			// ⚠️ 上面可能重排了数组，⭐ 重新找一次
			Effect = Effects.FindByPredicate(
				[Id](const FEffectInstance& E) { return E.Id == Id; });
			if (!Effect) { ++Fired; continue; }
			// 条件没过 / 没目标：不算触发一次，不扣次数（ER-6-11g c3a）；写了「没掷中也算次数」的照扣（c4）
			if (R.Executed == 0 && !Effect->Snapshot.Contains(TEXT("CountMisses"))) { continue; }
			bTookEffect = R.Executed > 0;   // 执行器回报：真有指令做了事才算生效一次
		}

		++Fired;
		++Effect->FireCount;   // ⭐ 「已经几次」—— ⚠️ 与「还剩几次」是两个数

		// ⭐ 三种计数分开扣（参照 §3-六）：触发一次扣触发次数；执行器回报真的生效了才扣生效次数
		if (Effect->RemainingTriggers > 0) { --Effect->RemainingTriggers; }
		if (bTookEffect && Effect->RemainingEffects > 0) { --Effect->RemainingEffects; }
	}

	// ⭐ 次数用尽的当场清掉 —— ⚠️ 与「自然到期」分开记（退出原因不同）
	Effects.RemoveAll([](const FEffectInstance& E)
	{
		// ⭐ 触发次数用尽的触发器，⚠️ 不管它的到期锚点是什么都该走
		if (E.RemainingTriggers == 0) { return true; }
		return E.RemainingEffects == 0 && E.ExpireAnchor == EExpireAnchor::AfterUses;
	});

	--DispatchDepth;
	return Fired;
}

int32 FBattleEffects::ExpireAt(EExpireAnchor Anchor, FPersonHandle AnchorUnit)
{
	return Effects.RemoveAll([Anchor, AnchorUnit](const FEffectInstance& E)
	{
		if (E.ExpireAnchor != Anchor) { return false; }

		// ⭐ 回合级锚点不看是谁；⚠️ 行动级锚点必须对上那个人
		const bool bUnitScoped =
			   Anchor == EExpireAnchor::OwnerTurnBegin
			|| Anchor == EExpireAnchor::OwnerTurnEnd
			|| Anchor == EExpireAnchor::SourceTurnBegin;

		return !bUnitScoped || E.AnchorUnit == AnchorUnit;
	});
}

int32 FBattleEffects::TickRounds()
{
	int32 Removed = 0;
	for (int32 I = Effects.Num() - 1; I >= 0; --I)
	{
		FEffectInstance& E = Effects[I];
		if (E.RemainingRounds <= 0) { continue; }   // -1 常驻；0 不该出现，保险起见也不动
		if (--E.RemainingRounds == 0)
		{
			Effects.RemoveAt(I);
			++Removed;
		}
	}
	return Removed;
}

int32 FBattleEffects::RemoveAllOn(FPersonHandle Person)
{
	return Effects.RemoveAll([Person](const FEffectInstance& E) { return E.Owner == Person; });
}

int32 FBattleEffects::OnSourceWounded(FPersonHandle Source)
{
	// ⚠️ 来源倒下之后效果留不留，**不同术式规则不同** —— ⭐ 所以读字段，不写死。
	return Effects.RemoveAll([Source](const FEffectInstance& E)
	{
		return E.Source == Source && !E.bPersistsAfterSourceWounded;
	});
}

// ---------------------------------------------------------------------------
// ⭐⭐ 执行器要用的三个查询（2026-09-20）
// ---------------------------------------------------------------------------

bool FBattleEffects::HasStatus(FPersonHandle Person, FName Tag) const
{
	if (!Person.IsSet() || Tag.IsNone()) { return false; }

	// 状态组（第 4 步 4e-2b1：「眩晕或混乱」）：组里任一种都算
	if (const FStatusDef* Group = XWStatusTable::Find(Tag); Group && Group->Kind == EStatusKind::Group)
	{
		for (FName Member : Group->Members) { if (HasStatus(Person, Member)) { return true; } }
		return false;
	}

	const FString Wanted = Tag.ToString();
	const bool bWantsBaseOnly = !Wanted.Contains(TEXT("."));

	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person) { continue; }

		for (FName Have : E.Tags)
		{
			if (Have == Tag) { return true; }

			// ⭐ 查基名时，`燃烧` 应该认得 `燃烧.克图格亚`
			//    ⚠️ 反过来不行 —— 查 `燃烧.克图格亚` 只认那一个。
			//    ⭐⭐ 克图格亚主技能那句「若目标已处于**本术式的**燃烧」就靠这条。
			if (bWantsBaseOnly)
			{
				const FString HaveStr = Have.ToString();
				int32 Dot = INDEX_NONE;
				if (HaveStr.FindChar(TEXT('.'), Dot) && HaveStr.Left(Dot) == Wanted)
				{
					return true;
				}
			}
		}
	}

	return false;
}

int32 FBattleEffects::ConsumeStacks(FPersonHandle Person, FName Tag, int32 Stacks)
{
	if (!Person.IsSet() || Stacks <= 0) { return 0; }

	int32 Consumed = 0;

	for (int32 Index = Effects.Num() - 1; Index >= 0 && Consumed < Stacks; --Index)
	{
		FEffectInstance& E = Effects[Index];
		if (E.Owner != Person || !E.Tags.Contains(Tag)) { continue; }

		const int32 Take = FMath::Min(Stacks - Consumed, FMath::Max(1, E.StackCount));
		E.StackCount -= Take;
		Consumed += Take;

		// ⭐ 花光了才真的移除 —— ⚠️ 与「被净化」是两种退出原因
		if (E.StackCount <= 0) { Effects.RemoveAt(Index); }
	}

	return Consumed;
}

int32 FBattleEffects::GetStacks(FPersonHandle Person, FName Tag) const
{
	int32 Sum = 0;
	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner == Person && E.Tags.Contains(Tag)) { Sum += FMath::Max(1, E.StackCount); }
	}
	return Sum;
}

void FBattleEffects::MarkSkillFired(FPersonHandle Person, FName SkillId)
{
	for (FEffectInstance& E : Effects)
	{
		if (E.Owner == Person && E.Snapshot.Contains(TEXT("ForSkill")) && !E.Snapshot.Contains(TEXT("Spent")) && E.Tags.Contains(SkillId)) { E.Snapshot.Add(TEXT("Fired"), 1.0f); }
	}
}

void FBattleEffects::SpendSkillBoosts(FPersonHandle Person)
{
	for (FEffectInstance& E : Effects)
	{
		if (E.Owner == Person && E.Snapshot.Contains(TEXT("ForSkill"))) { E.Snapshot.Add(TEXT("Spent"), 1.0f); }
	}
}

FEffectInstance* FBattleEffects::FindMutable(int32 Id)
{
	return Effects.FindByPredicate([Id](const FEffectInstance& E) { return E.Id == Id; });
}

const FEffectInstance* FBattleEffects::FindById(int32 Id) const
{
	return Effects.FindByPredicate([Id](const FEffectInstance& E)
	{
		return E.Id == Id;
	});
}

// ---------------------------------------------------------------------------
// ⭐⭐⭐ 常驻修正的读取口（2026-09-20 R29，🔗 旧 H-68）
// ---------------------------------------------------------------------------
namespace
{
	/** ⭐ 这条修正认不认这种伤害 —— ⚠️ `All` 的修正对每一种都算 */
	bool FilterMatches(EDamageFilter Have, EDamageFilter Want)
	{
		return Have == EDamageFilter::All || Have == Want;
	}

	bool DirectionMatches(const FEffectInstance& E, EEffectDirection Want)
	{
		if (Want == EEffectDirection::Any) { return true; }
		const FName Tag = (Want == EEffectDirection::Dealt)
			? FName(TEXT("Dealt")) : FName(TEXT("Taken"));
		return E.Tags.Contains(Tag);
	}
}

float FBattleEffects::GetSkillChanceBonus(FPersonHandle Person, FName SkillId, ESkillKind Kind, bool bHasDamage, bool bConsume)
{
	static const FName Tag(TEXT("SkillChance"));
	float Sum = 0.0f;
	for (int32 I = Effects.Num() - 1; I >= 0; --I)
	{
		FEffectInstance& E = Effects[I];
		if (E.Owner != Person || !E.Tags.Contains(Tag)) { continue; }
		if (E.Filter == EDamageFilter::ActiveSkill && Kind != ESkillKind::Active) { continue; }
		if (E.Filter == EDamageFilter::PursuitSkill && Kind != ESkillKind::Pursuit) { continue; }
		if (E.Snapshot.Contains(TEXT("SameSkill")) && E.SourceSkill != SkillId) { continue; }
		if (E.Snapshot.Contains(TEXT("DamageOnly")) && !bHasDamage) { continue; }
		if (E.Snapshot.Contains(TEXT("ForSkill")) && (!E.Tags.Contains(SkillId) || E.Snapshot.Contains(TEXT("Spent")))) { continue; }   // 指定术式（千门洞开处；4e-2b2）
		Sum += E.Magnitude * FMath::Max(1, E.StackCount);
		if (bConsume && E.RemainingEffects > 0 && --E.RemainingEffects == 0) { Effects.RemoveAt(I); }
	}
	return Sum;
}

float FBattleEffects::GetSkillRateBonus(FPersonHandle Person, FName SkillId, bool bStrategy) const
{
	static const FName Tag(TEXT("SkillRate"));
	float Sum = 0.0f;
	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person || E.SourceSkill != SkillId || !E.Tags.Contains(Tag)) { continue; }
		if (E.Filter == EDamageFilter::Strategy && !bStrategy) { continue; }
		if (E.Filter == EDamageFilter::Physical && bStrategy) { continue; }
		Sum += E.Magnitude * FMath::Max(1, E.StackCount);
	}
	return Sum;
}

bool FBattleEffects::ConsumeEvade(FXWWorld& World, FPersonHandle Person)
{
	static const FName Evade(TEXT("Dodge"));
	for (int32 I = 0; I < Effects.Num(); ++I)
	{
		FEffectInstance& E = Effects[I];
		if (E.Owner != Person || !E.Tags.Contains(Evade)) { continue; }
		// 只在攻击距离大于某值时有效（雪刃近身；c6）
		if (const float* Above = E.Snapshot.Find(TEXT("RangeAbove")); Above && XWEffectHost::GetAttackRange(World, Person) <= (int32)*Above) { continue; }
		// 每下几率（c6）
		if (E.Probability < 1.0f)
		{
			const float Roll = World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : World.GetRandom(EXWRandom::Effects).GetFraction();
			if (Roll >= E.Probability) { return false; }
		}
		if (E.Snapshot.Contains(TEXT("Unlimited"))) { return true; }   // 不限次数（c6）
		E.RemainingEffects = (E.RemainingEffects > 0 ? E.RemainingEffects : 1) - 1;
		if (E.RemainingEffects <= 0) { Effects.RemoveAt(I); }
		return true;
	}
	return false;
}

void FBattleEffects::ConsumeCountedModifiers(FPersonHandle Person, EEffectDirection Direction, EDamageFilter Kind, EDamageFilter Source)
{
	for (int32 I = Effects.Num() - 1; I >= 0; --I)
	{
		FEffectInstance& E = Effects[I];
		if (E.Owner != Person || E.Category != EEffectCategory::DamageModifier || E.RemainingEffects <= 0) { continue; }
		if (!DamageFilterMatches(E.Filter, Kind, Source)) { continue; }
		if (!DirectionMatches(E, Direction)) { continue; }
		if (--E.RemainingEffects == 0) { Effects.RemoveAt(I); }
	}
}

void FBattleEffects::DecayOnHit(FPersonHandle Person, EDamageFilter Kind, EDamageFilter Source)
{
	static const FName Decay(TEXT("Decay"));
	for (int32 I = Effects.Num() - 1; I >= 0; --I)
	{
		FEffectInstance& E = Effects[I];
		const float* Step = E.Snapshot.Find(Decay);
		if (!Step || E.Owner != Person || E.Category != EEffectCategory::DamageModifier) { continue; }
		if (!DamageFilterMatches(E.Filter, Kind, Source)) { continue; }
		if (!DirectionMatches(E, EEffectDirection::Taken)) { continue; }
		const float Next = FMath::Abs(E.Magnitude) - *Step;
		if (Next <= 0.0001f) { Effects.RemoveAt(I); continue; }
		E.Magnitude = FMath::Sign(E.Magnitude) * Next;
	}
}

float FBattleEffects::GetModifierMultiplier(FPersonHandle Person,
	EEffectCategory Category, EEffectDirection Direction,
	EDamageFilter Filter, EDamageFilter AlsoFilter, FName FromSkill) const
{
	// ⭐⭐ 三层分开算 —— ⚠️⚠️ 参照 §2-7：`1+20%+30% = 1.50` 而
	//    `(1.2)(1.3) = 1.56`，⭐ 差 6%，**没有默认答案**，所以不能混。
	float Additive = 0.0f;        // 同层相加
	float Multiplicative = 1.0f;  // 逐条连乘
	float Strongest = 0.0f;       // 同组只留最强
	bool bHasStrongest = false;

	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person || E.Category != Category) { continue; }
		// 一下伤害有两种类型（攻击 / 策略 + 普攻 / 反击 / 主动 / 追击 / 持续，ER-6-11g c3a）：写了其中任一种的修正都算，「全部」只算一次
		if (!DamageFilterMatches(E.Filter, Filter, AlsoFilter)) { continue; }
		if (!DirectionMatches(E, Direction)) { continue; }
		if (E.Snapshot.Contains(TEXT("SameSkill")) && E.SourceSkill != FromSkill) { continue; }   // 只认同一条术式打出的（第 4 步 4e-2b1）
		if (E.Snapshot.Contains(TEXT("ForSkill")) && (FromSkill.IsNone() || !E.Tags.Contains(FromSkill) || E.Snapshot.Contains(TEXT("Spent")))) { continue; }   // 指定术式（千门洞开处；4e-2b2）

		const float V = E.Magnitude * FMath::Max(1, E.StackCount);

		switch (E.Layer)
		{
		case EModifierLayer::Multiplicative:
			Multiplicative *= (1.0f + V);
			break;
		case EModifierLayer::KeepStrongest:
			if (!bHasStrongest || FMath::Abs(V) > FMath::Abs(Strongest))
			{
				Strongest = V;
				bHasStrongest = true;
			}
			break;
		default:
			Additive += V;
			break;
		}
	}

	float Result = (1.0f + Additive) * Multiplicative;
	if (bHasStrongest) { Result *= (1.0f + Strongest); }

	// ⚠️⚠️ **不在这里截断到 0** —— ⭐ 参照 §2-7 点名：
	//    「也不要把效果数值统一截断到 100%」，官方有超过 100% 的减伤值。
	//    ⭐⭐ 「效果值」与「最终伤害保护规则」是两件事，后者在伤害公式里。
	return Result;
}

void FBattleEffects::GetAttributeBonus(FPersonHandle Person, EAttribute Attribute,
	float& OutFlat, float& OutPercent) const
{
	OutFlat = 0.0f;
	OutPercent = 0.0f;

	const FName Wanted = FName(GetAttributeId(Attribute));

	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person) { continue; }
		if (E.Category != EEffectCategory::AttributeModifier) { continue; }

		// ⭐ 「四维」= 四项一起；⚠️ 否则要对上具体那一项
		const bool bAll = E.Tags.Contains(FName(TEXT("AllAttributes")));
		if (!bAll && !E.Tags.Contains(Wanted)) { continue; }

		const float V = E.Magnitude * FMath::Max(1, E.StackCount);

		// ⚠️ 百分比与点数**分开返回** —— ⭐ 它们不在同一个乘区
		//    （参照 §2-7 把「增加攻击属性」与「提高造成的伤害」列为两件事）
		// ER-6-11d d2-d：一律按点数（D 级的 −1.5 / +2.4 / −3.9 都是点数；百分比类在 `ResolveMagnitude` 里已换成点数）。
		//   原来「绝对值 < 3 当百分比」的猜法会把这些全读成百分比。
		OutFlat += V;
	}
}

float FBattleEffects::GetIgnoreAttributeRatio(FPersonHandle Person,
	EAttribute Attribute, EDamageFilter Filter) const
{
	// ⚠️ 多条**取最大**不叠加 —— ⭐ 两个「无视 10%」不该变成无视 20%，
	//    那会让「无视防御」很快堆到 100%。
	float Best = 0.0f;
	const FName Wanted = FName(GetAttributeId(Attribute));

	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person) { continue; }
		if (E.Category != EEffectCategory::DamageModifier) { continue; }
		if (!E.Tags.Contains(FName(TEXT("IgnoreAttribute")))) { continue; }
		if (!E.Tags.Contains(Wanted)) { continue; }
		if (!FilterMatches(E.Filter, Filter)) { continue; }

		Best = FMath::Max(Best, E.Magnitude);
	}

	return FMath::Clamp(Best, 0.0f, 0.9f);
}

int32 FBattleEffects::GetRangeBonus(FPersonHandle Person, FName Which) const
{
	int32 Delta = 0;
	bool bSet = false;
	int32 SetTo = 0;

	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person) { continue; }
		if (E.Category != EEffectCategory::RuleOverride) { continue; }
		if (!E.Tags.Contains(Which)) { continue; }

		// ⭐ 「视为」是赋值不是增减 —— ⚠️ 赋值优先，取最大的那一个
		if (E.Tags.Contains(FName(TEXT("SetInsteadOfAdd"))))
		{
			SetTo = bSet ? FMath::Max(SetTo, (int32)E.Magnitude) : (int32)E.Magnitude;
			bSet = true;
		}
		else
		{
			Delta += (int32)E.Magnitude * FMath::Max(1, E.StackCount);   // 叠层（雪刃近身每回合 −1；c6）
		}
	}

	// ⚠️ 有赋值时**忽略增减** —— ⭐ 「距离视为全场」就该是绝对的
	return bSet ? SetTo : Delta;
}

int32 FBattleEffects::GetStatusDurationBonus(FPersonHandle Person, bool bPursuit) const
{
	int32 Bonus = 0;
	for (const FEffectInstance& E : Effects)
	{
		if (E.Owner != Person) { continue; }
		if (E.Category != EEffectCategory::RuleOverride) { continue; }
		if (!E.Tags.Contains(FName(TEXT("StatusDuration")))) { continue; }
		if (E.Filter == EDamageFilter::PursuitSkill && !bPursuit) { continue; }
		Bonus += (int32)E.Magnitude;
	}
	return Bonus;
}

float FBattleEffects::DetonateRemaining(FPersonHandle Person, FName Tag, FPersonHandle OnlySource, FName OnlySkill)
{
	float Total = 0.0f;

	for (int32 Index = Effects.Num() - 1; Index >= 0; --Index)
	{
		const FEffectInstance& E = Effects[Index];
		if (E.Owner != Person || E.Category != EEffectCategory::Periodic) { continue; }
		if (!E.Tags.Contains(Tag)) { continue; }
		if (OnlySource.IsSet() && E.Source != OnlySource) { continue; }   // 只引爆本术式的那份（ER-6-11g c2）
		if (!OnlySkill.IsNone() && E.SourceSkill != OnlySkill) { continue; }

		// ⭐ 剩几回合就还剩几份 —— ⚠️ `-1`（持续至战斗结束）当 1 份算，
		//    否则「引爆一条无限燃烧」会是无穷大。
		const int32 Left = (E.RemainingRounds > 0) ? E.RemainingRounds : 1;
		Total += E.Magnitude * Left * FMath::Max(1, E.StackCount);

		Effects.RemoveAt(Index);
	}

	return Total;
}
