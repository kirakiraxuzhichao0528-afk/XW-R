// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SkillOps.h"
#include "Core/XWText.h"

const TCHAR* GetDamageFilterName(EDamageFilter Filter)
{
	switch (Filter)
	{
	case EDamageFilter::All:            return XWText::Ptr(TEXT("Enum.EDamageFilter.All"));
	case EDamageFilter::BasicAttack:    return XWText::Ptr(TEXT("Enum.EDamageFilter.BasicAttack"));
	case EDamageFilter::ActiveSkill:    return XWText::Ptr(TEXT("Enum.EDamageFilter.ActiveSkill"));
	case EDamageFilter::PursuitSkill:   return XWText::Ptr(TEXT("Enum.EDamageFilter.PursuitSkill"));
	case EDamageFilter::Physical:       return XWText::Ptr(TEXT("Enum.EDamageFilter.Physical"));
	case EDamageFilter::Strategy:       return XWText::Ptr(TEXT("Enum.EDamageFilter.Strategy"));
	case EDamageFilter::DamageOverTime: return XWText::Ptr(TEXT("Enum.EDamageFilter.DamageOverTime"));
	case EDamageFilter::Counter:        return XWText::Ptr(TEXT("Enum.EDamageFilter.Counter"));
	case EDamageFilter::Bleed:          return XWText::Ptr(TEXT("Enum.EDamageFilter.Bleed"));
	case EDamageFilter::Burn:           return XWText::Ptr(TEXT("Enum.EDamageFilter.Burn"));
	default:                            return XWText::Ptr(TEXT("Enum.EDamageFilter.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetDamageFilterName */
const TCHAR* GetDamageFilterId(EDamageFilter Value)
{
	switch (Value)
	{
	case EDamageFilter::All: return TEXT("All");
	case EDamageFilter::BasicAttack: return TEXT("BasicAttack");
	case EDamageFilter::ActiveSkill: return TEXT("ActiveSkill");
	case EDamageFilter::PursuitSkill: return TEXT("PursuitSkill");
	case EDamageFilter::Physical: return TEXT("Physical");
	case EDamageFilter::Strategy: return TEXT("Strategy");
	case EDamageFilter::DamageOverTime: return TEXT("DamageOverTime");
	case EDamageFilter::Counter: return TEXT("Counter");
	case EDamageFilter::Bleed: return TEXT("Bleed");
	case EDamageFilter::Burn: return TEXT("Burn");
	default: return TEXT("?");
	}
}

const TCHAR* GetEffectVerbName(EEffectVerb Verb)
{
	switch (Verb)
	{
	case EEffectVerb::Damage:            return XWText::Ptr(TEXT("Enum.EEffectVerb.Damage"));
	case EEffectVerb::Heal:              return XWText::Ptr(TEXT("Enum.EEffectVerb.Heal"));
	case EEffectVerb::ApplyStatus:       return XWText::Ptr(TEXT("Enum.EEffectVerb.ApplyStatus"));
	case EEffectVerb::RemoveStatus:      return XWText::Ptr(TEXT("Enum.EEffectVerb.RemoveStatus"));
	case EEffectVerb::ConsumeStatus:     return XWText::Ptr(TEXT("Enum.EEffectVerb.ConsumeStatus"));
	case EEffectVerb::DetonateStatus:    return XWText::Ptr(TEXT("Enum.EEffectVerb.DetonateStatus"));
	case EEffectVerb::ModifyAttribute:   return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifyAttribute"));
	case EEffectVerb::ModifyDamageDealt: return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifyDamageDealt"));
	case EEffectVerb::ModifyDamageTaken: return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifyDamageTaken"));
	case EEffectVerb::ModifyHealingTaken:  return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifyHealingTaken"));
	case EEffectVerb::ModifyStatusDuration:return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifyStatusDuration"));
	case EEffectVerb::IgnoreAttribute:   return XWText::Ptr(TEXT("Enum.EEffectVerb.IgnoreAttribute"));
	case EEffectVerb::ModifyRange:       return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifyRange"));
	case EEffectVerb::ExtraAction:       return XWText::Ptr(TEXT("Enum.EEffectVerb.ExtraAction"));
	case EEffectVerb::Recast:            return XWText::Ptr(TEXT("Enum.EEffectVerb.Recast"));
	case EEffectVerb::AddTrigger:        return XWText::Ptr(TEXT("Enum.EEffectVerb.AddTrigger"));
	case EEffectVerb::Counter:           return XWText::Ptr(TEXT("Enum.EEffectVerb.Counter"));
	case EEffectVerb::BasicAttack:       return XWText::Ptr(TEXT("Enum.EEffectVerb.BasicAttack"));
	case EEffectVerb::PickRandom:        return XWText::Ptr(TEXT("Enum.EEffectVerb.PickRandom"));
	case EEffectVerb::ModifySkillChance: return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifySkillChance"));
	case EEffectVerb::ModifySkillRate:   return XWText::Ptr(TEXT("Enum.EEffectVerb.ModifySkillRate"));
	case EEffectVerb::AllyAttack:        return XWText::Ptr(TEXT("Enum.EEffectVerb.AllyAttack"));
	case EEffectVerb::CastSkill:         return XWText::Ptr(TEXT("Enum.EEffectVerb.CastSkill"));
	case EEffectVerb::Borrow:            return XWText::Ptr(TEXT("Enum.EEffectVerb.Borrow"));
	case EEffectVerb::TickStatus:        return XWText::Ptr(TEXT("Enum.EEffectVerb.TickStatus"));
	case EEffectVerb::RecastFired:       return XWText::Ptr(TEXT("Enum.EEffectVerb.RecastFired"));
	case EEffectVerb::PickAllySkills:    return XWText::Ptr(TEXT("Enum.EEffectVerb.PickAllySkills"));
	case EEffectVerb::ForEachInRange:    return XWText::Ptr(TEXT("Enum.EEffectVerb.ForEachInRange"));
	case EEffectVerb::BlockStatus:       return XWText::Ptr(TEXT("Enum.EEffectVerb.BlockStatus"));
	case EEffectVerb::PayTroops:         return XWText::Ptr(TEXT("Enum.EEffectVerb.PayTroops"));
	case EEffectVerb::EnemyDuel:         return XWText::Ptr(TEXT("Enum.EEffectVerb.EnemyDuel"));
	case EEffectVerb::AddTerror:         return XWText::Ptr(TEXT("Enum.EEffectVerb.AddTerror"));
	default:                             return XWText::Ptr(TEXT("Enum.EEffectVerb.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetEffectVerbName */
const TCHAR* GetEffectVerbId(EEffectVerb Value)
{
	switch (Value)
	{
	case EEffectVerb::None: return TEXT("None");
	case EEffectVerb::Damage: return TEXT("Damage");
	case EEffectVerb::Heal: return TEXT("Heal");
	case EEffectVerb::ApplyStatus: return TEXT("ApplyStatus");
	case EEffectVerb::RemoveStatus: return TEXT("RemoveStatus");
	case EEffectVerb::ConsumeStatus: return TEXT("ConsumeStatus");
	case EEffectVerb::DetonateStatus: return TEXT("DetonateStatus");
	case EEffectVerb::ModifyAttribute: return TEXT("ModifyAttribute");
	case EEffectVerb::ModifyDamageDealt: return TEXT("ModifyDamageDealt");
	case EEffectVerb::ModifyDamageTaken: return TEXT("ModifyDamageTaken");
	case EEffectVerb::ModifyHealingTaken: return TEXT("ModifyHealingTaken");
	case EEffectVerb::ModifyStatusDuration: return TEXT("ModifyStatusDuration");
	case EEffectVerb::IgnoreAttribute: return TEXT("IgnoreAttribute");
	case EEffectVerb::ModifyRange: return TEXT("ModifyRange");
	case EEffectVerb::ExtraAction: return TEXT("ExtraAction");
	case EEffectVerb::Recast: return TEXT("Recast");
	case EEffectVerb::AddTrigger: return TEXT("AddTrigger");
	case EEffectVerb::Counter: return TEXT("Counter");
	case EEffectVerb::BasicAttack: return TEXT("BasicAttack");
	case EEffectVerb::PickRandom: return TEXT("PickRandom");
	case EEffectVerb::ModifySkillChance: return TEXT("ModifySkillChance");
	case EEffectVerb::ModifySkillRate: return TEXT("ModifySkillRate");
	case EEffectVerb::AllyAttack: return TEXT("AllyAttack");
	case EEffectVerb::CastSkill: return TEXT("CastSkill");
	case EEffectVerb::Borrow: return TEXT("Borrow");
	case EEffectVerb::TickStatus: return TEXT("TickStatus");
	case EEffectVerb::RecastFired: return TEXT("RecastFired");
	case EEffectVerb::PickAllySkills: return TEXT("PickAllySkills");
	case EEffectVerb::ForEachInRange: return TEXT("ForEachInRange");
	case EEffectVerb::BlockStatus: return TEXT("BlockStatus");
	case EEffectVerb::PayTroops: return TEXT("PayTroops");
	case EEffectVerb::EnemyDuel: return TEXT("EnemyDuel");
	case EEffectVerb::AddTerror: return TEXT("AddTerror");
	default: return TEXT("?");
	}
}

const TCHAR* GetOpTargetName(EOpTarget Target)
{
	switch (Target)
	{
	case EOpTarget::Self:             return XWText::Ptr(TEXT("Enum.EOpTarget.Self"));
	case EOpTarget::AllySingle:       return XWText::Ptr(TEXT("Enum.EOpTarget.AllySingle"));
	case EOpTarget::AllyGroup:        return XWText::Ptr(TEXT("Enum.EOpTarget.AllyGroup"));
	case EOpTarget::EnemySingle:      return XWText::Ptr(TEXT("Enum.EOpTarget.EnemySingle"));
	case EOpTarget::EnemyGroup:       return XWText::Ptr(TEXT("Enum.EOpTarget.EnemyGroup"));
	case EOpTarget::AttackTarget:     return XWText::Ptr(TEXT("Enum.EOpTarget.AttackTarget"));
	case EOpTarget::Adjacent:         return XWText::Ptr(TEXT("Enum.EOpTarget.Adjacent"));
	case EOpTarget::HighestAttribute: return XWText::Ptr(TEXT("Enum.EOpTarget.HighestAttribute"));
	case EOpTarget::LowestTroops:     return XWText::Ptr(TEXT("Enum.EOpTarget.LowestTroops"));
	case EOpTarget::TriggerSource:    return XWText::Ptr(TEXT("Enum.EOpTarget.TriggerSource"));
	case EOpTarget::TriggerTarget:    return XWText::Ptr(TEXT("Enum.EOpTarget.TriggerTarget"));
	case EOpTarget::EnemyFront:       return XWText::Ptr(TEXT("Enum.EOpTarget.EnemyFront"));
	case EOpTarget::EnemyMiddle:      return XWText::Ptr(TEXT("Enum.EOpTarget.EnemyMiddle"));
	case EOpTarget::EnemyBack:        return XWText::Ptr(TEXT("Enum.EOpTarget.EnemyBack"));
	case EOpTarget::AnyOther:         return XWText::Ptr(TEXT("Enum.EOpTarget.AnyOther"));
	case EOpTarget::FarthestEnemy:    return XWText::Ptr(TEXT("Enum.EOpTarget.FarthestEnemy"));
	case EOpTarget::BeyondAttackRange:return XWText::Ptr(TEXT("Enum.EOpTarget.BeyondAttackRange"));
	case EOpTarget::HighestTroops:    return XWText::Ptr(TEXT("Enum.EOpTarget.HighestTroops"));
	case EOpTarget::LowestTroopsRatio:return XWText::Ptr(TEXT("Enum.EOpTarget.LowestTroopsRatio"));
	case EOpTarget::NearestEnemy:     return XWText::Ptr(TEXT("Enum.EOpTarget.NearestEnemy"));
	case EOpTarget::AllyHighestAttribute: return XWText::Ptr(TEXT("Enum.EOpTarget.AllyHighestAttribute"));
	case EOpTarget::LowestAttribute:  return XWText::Ptr(TEXT("Enum.EOpTarget.LowestAttribute"));
	default:                          return XWText::Ptr(TEXT("Enum.EOpTarget.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetOpTargetName */
const TCHAR* GetOpTargetId(EOpTarget Value)
{
	switch (Value)
	{
	case EOpTarget::Self: return TEXT("Self");
	case EOpTarget::AllySingle: return TEXT("AllySingle");
	case EOpTarget::AllyGroup: return TEXT("AllyGroup");
	case EOpTarget::EnemySingle: return TEXT("EnemySingle");
	case EOpTarget::EnemyGroup: return TEXT("EnemyGroup");
	case EOpTarget::AttackTarget: return TEXT("AttackTarget");
	case EOpTarget::Adjacent: return TEXT("Adjacent");
	case EOpTarget::HighestAttribute: return TEXT("HighestAttribute");
	case EOpTarget::LowestTroops: return TEXT("LowestTroops");
	case EOpTarget::TriggerSource: return TEXT("TriggerSource");
	case EOpTarget::TriggerTarget: return TEXT("TriggerTarget");
	case EOpTarget::EnemyFront: return TEXT("EnemyFront");
	case EOpTarget::EnemyMiddle: return TEXT("EnemyMiddle");
	case EOpTarget::EnemyBack: return TEXT("EnemyBack");
	case EOpTarget::AnyOther: return TEXT("AnyOther");
	case EOpTarget::FarthestEnemy: return TEXT("FarthestEnemy");
	case EOpTarget::BeyondAttackRange: return TEXT("BeyondAttackRange");
	case EOpTarget::HighestTroops: return TEXT("HighestTroops");
	case EOpTarget::LowestTroopsRatio: return TEXT("LowestTroopsRatio");
	case EOpTarget::NearestEnemy: return TEXT("NearestEnemy");
	case EOpTarget::AllyHighestAttribute: return TEXT("AllyHighestAttribute");
	case EOpTarget::LowestAttribute: return TEXT("LowestAttribute");
	default: return TEXT("?");
	}
}

// ---------------------------------------------------------------------------
// ⭐⭐ 校验
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 这个函数存在的理由是参照拆解 §十三 那一句：
 *
 * > **全局递归深度限制只能作为程序保护，不能代替战斗规则。**
 *
 * ⭐ 所以递归在**加载时**就挡掉，不等到打起来靠 `MaxDispatchDepth` 兜。
 */
bool ValidateEffectOps(const TArray<FEffectOp>& Ops, FString& OutWhy)
{
	for (int32 Index = 0; Index < Ops.Num(); ++Index)
	{
		const FEffectOp& Op = Ops[Index];

		if (!Op.IsValid())
		{
			OutWhy = FString::Printf(TEXT("op %d verb is None"), Index);
			return false;
		}

		// --- ⭐⭐ ① 能带 `SubOps` 的：挂触发器（触发后）、施加状态（持续伤害每跳之后）、
		//         造成伤害 / 引爆 / 恢复（成功之后）—— ER-6-11g c2 放宽；子指令不能再带子指令 ---
		if (Op.SubOps.Num() > 0 && Op.Verb != EEffectVerb::AddTrigger)
		{
			const bool bAllowed = Op.Verb == EEffectVerb::ApplyStatus || Op.Verb == EEffectVerb::Damage
				|| Op.Verb == EEffectVerb::DetonateStatus || Op.Verb == EEffectVerb::Heal
				|| Op.Verb == EEffectVerb::PickRandom   // 随机挑人：对挑中的人（c5a）
				|| Op.Verb == EEffectVerb::BasicAttack || Op.Verb == EEffectVerb::PickAllySkills || Op.Verb == EEffectVerb::ForEachInRange;   // 普攻之后、挑中的术式、范围内每个人（4e-2b2）
			if (!bAllowed)
			{
				OutWhy = FString::Printf(
					TEXT("op %d (%s) has SubOps; only AddTrigger, ApplyStatus, Damage, DetonateStatus, Heal may have them"),
					Index, GetEffectVerbName(Op.Verb));
				return false;
			}
			for (int32 Sub = 0; Sub < Op.SubOps.Num(); ++Sub)
			{
				if (Op.SubOps[Sub].Verb == EEffectVerb::AddTrigger || Op.SubOps[Sub].SubOps.Num() > 0)
				{
					OutWhy = FString::Printf(TEXT("op %d sub-op %d has its own sub-ops or a trigger; nesting is not allowed"), Index, Sub);
					return false;
				}
			}
			FString SubWhy;
			if (!ValidateEffectOps(Op.SubOps, SubWhy))
			{
				OutWhy = FString::Printf(TEXT("op %d sub-op: %s"), Index, *SubWhy);
				return false;
			}
		}
		if (Op.TickChance < 0.0f || Op.TickChance > 1.0f)
		{
			OutWhy = FString::Printf(TEXT("op %d tick chance is %.2f; must be in [0, 1]"), Index, Op.TickChance);
			return false;
		}

		if (Op.Verb == EEffectVerb::AddTrigger)
		{
			// --- ⚠️ ② 触发器必须说明监听哪个节点 ---
			if (Op.ListenEvent == 0xFF)
			{
				OutWhy = FString::Printf(
					TEXT("op %d is a trigger but does not say which event to listen to"), Index);
				return false;
			}

			if (Op.SubOps.Num() == 0)
			{
				OutWhy = FString::Printf(
					TEXT("op %d is a trigger but SubOps is empty; it does nothing"),
					Index);
				return false;
			}

			// --- ⭐⭐⭐ ③ **触发器里不许再挂触发器** ---
			//
			//   ⚠️⚠️ 这一条是**规则**不是优化：允许嵌套的话，
			//      「伤害 → 追加伤害 → 再次触发自身」会变成无限循环，
			//      ⭐ 而那时结果取决于「递归到第几层被切断」——
			//      ⭐⭐ 那不该是一条术式的行为。
			for (int32 Sub = 0; Sub < Op.SubOps.Num(); ++Sub)
			{
				if (Op.SubOps[Sub].Verb == EEffectVerb::AddTrigger)
				{
					OutWhy = FString::Printf(
						TEXT("op %d trigger sub-op %d is another trigger; nesting is not allowed"),
						Index, Sub);
					return false;
				}
			}

			// ⭐ 子指令自己也要过一遍（⚠️ 上面已挡掉嵌套，所以这里不会无限递归）
			FString SubWhy;
			if (!ValidateEffectOps(Op.SubOps, SubWhy))
			{
				OutWhy = FString::Printf(TEXT("op %d trigger body: %s"), Index, *SubWhy);
				return false;
			}
		}

		// --- ⚠️ ④ 概率条件必须在 [0, 1] ---
		//
		//   ⭐ 率土有发动率写 120% 的战法（`烈火焚舟`），
		//      ⚠️ 抄进来时要**在内容侧钳好**，不能指望执行器兜。
		for (const FOpCondition& C : Op.Cond)
		{
			if (C.Kind == EOpCondition::Chance && (C.Value < 0.0f || C.Value > 1.0f))
			{
				OutWhy = FString::Printf(
					TEXT("op %d chance is %.2f; must be in [0, 1]"), Index, C.Value);
				return false;
			}
		}

		// --- ⚠️ ⑤ 增长步长为 0 却声明了增长方式 ---
		//
		//   ⭐ 这多半是填漏了，⚠️ 而症状是「写着可叠加其实不叠」，**不报错**。
		if (Op.Growth != EValueGrowth::None && FMath::IsNearlyZero(Op.GrowthStep))
		{
			OutWhy = FString::Printf(
				TEXT("op %d declares growth but the step is 0; probably left out"), Index);
			return false;
		}
	}

	return true;
}
