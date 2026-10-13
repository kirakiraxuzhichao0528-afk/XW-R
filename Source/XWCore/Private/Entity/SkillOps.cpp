// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SkillOps.h"

const TCHAR* GetSkillTypeName(ESkillType Type)
{
	switch (Type)
	{
	case ESkillType::Command: return TEXT("指挥");   // ⭐ 本作叫「领域」
	case ESkillType::Active:  return TEXT("主动");
	case ESkillType::Passive: return TEXT("被动");
	case ESkillType::Pursuit: return TEXT("追击");
	default:                  return TEXT("未知");
	}
}

const TCHAR* GetTargetGroupName(ETargetGroup Group)
{
	switch (Group)
	{
	case ETargetGroup::Self:         return TEXT("自己");
	case ETargetGroup::AllySingle:   return TEXT("我军单体");
	case ETargetGroup::AllyGroup:    return TEXT("我军群体");
	case ETargetGroup::EnemySingle:  return TEXT("敌军单体");
	case ETargetGroup::EnemyGroup:   return TEXT("敌军群体");
	case ETargetGroup::AttackTarget: return TEXT("攻击目标");
	default:                         return TEXT("未知");
	}
}

const TCHAR* GetDamageFilterName(EDamageFilter Filter)
{
	switch (Filter)
	{
	case EDamageFilter::All:            return TEXT("全部");
	case EDamageFilter::BasicAttack:    return TEXT("普攻");
	case EDamageFilter::ActiveSkill:    return TEXT("主动术式");
	case EDamageFilter::PursuitSkill:   return TEXT("追击术式");
	case EDamageFilter::Physical:       return TEXT("攻击");
	case EDamageFilter::Strategy:       return TEXT("策略");
	case EDamageFilter::DamageOverTime: return TEXT("持续伤害");
	case EDamageFilter::Counter:        return TEXT("反击");
	default:                            return TEXT("未知");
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
	default: return TEXT("?");
	}
}

const TCHAR* GetEffectVerbName(EEffectVerb Verb)
{
	switch (Verb)
	{
	case EEffectVerb::Damage:            return TEXT("造成伤害");
	case EEffectVerb::Heal:              return TEXT("恢复兵力");
	case EEffectVerb::ApplyStatus:       return TEXT("施加状态");
	case EEffectVerb::RemoveStatus:      return TEXT("移除效果");
	case EEffectVerb::ConsumeStatus:     return TEXT("消耗状态");
	case EEffectVerb::DetonateStatus:    return TEXT("引爆状态");
	case EEffectVerb::ModifyAttribute:   return TEXT("修改属性");
	case EEffectVerb::ModifyDamageDealt: return TEXT("修改造成的伤害");
	case EEffectVerb::ModifyDamageTaken: return TEXT("修改受到的伤害");
	case EEffectVerb::ModifyHealingTaken:  return TEXT("修改受到的恢复");
	case EEffectVerb::ModifyStatusDuration:return TEXT("修改状态持续");
	case EEffectVerb::IgnoreAttribute:   return TEXT("无视目标属性");
	case EEffectVerb::ModifyRange:       return TEXT("修改距离");
	case EEffectVerb::ExtraAction:       return TEXT("额外行动");
	case EEffectVerb::Recast:            return TEXT("再次发动");
	case EEffectVerb::AddTrigger:        return TEXT("挂触发器");
	case EEffectVerb::Counter:           return TEXT("反击");
	case EEffectVerb::BasicAttack:       return TEXT("普攻");
	case EEffectVerb::PickRandom:        return TEXT("随机挑人");
	case EEffectVerb::ModifySkillChance: return TEXT("修改发动率");
	case EEffectVerb::ModifySkillRate:   return TEXT("修改伤害率");
	case EEffectVerb::AllyAttack:        return TEXT("让友方出手");
	case EEffectVerb::CastSkill:         return TEXT("发动术式");
	case EEffectVerb::Borrow:            return TEXT("借术");
	default:                             return TEXT("无");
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
	default: return TEXT("?");
	}
}

const TCHAR* GetOpTargetName(EOpTarget Target)
{
	switch (Target)
	{
	case EOpTarget::Self:             return TEXT("自己");
	case EOpTarget::AllySingle:       return TEXT("我军单体");
	case EOpTarget::AllyGroup:        return TEXT("我军群体");
	case EOpTarget::EnemySingle:      return TEXT("敌军单体");
	case EOpTarget::EnemyGroup:       return TEXT("敌军群体");
	case EOpTarget::AttackTarget:     return TEXT("攻击目标");
	case EOpTarget::Adjacent:         return TEXT("相邻");
	case EOpTarget::HighestAttribute: return TEXT("属性最高者");
	case EOpTarget::LowestTroops:     return TEXT("兵力最低者");
	case EOpTarget::TriggerSource:    return TEXT("伤害来源");
	case EOpTarget::TriggerTarget:    return TEXT("被伤害者");
	case EOpTarget::EnemyFront:       return TEXT("敌方前军");
	case EOpTarget::EnemyMiddle:      return TEXT("敌方中军");
	case EOpTarget::EnemyBack:        return TEXT("敌方后军");
	case EOpTarget::AnyOther:         return TEXT("任意一人");
	case EOpTarget::FarthestEnemy:    return TEXT("最远的敌人");
	case EOpTarget::BeyondAttackRange:return TEXT("攻击距离外的敌人");
	default:                          return TEXT("未知目标");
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
	default: return TEXT("?");
	}
}

const TCHAR* GetOpConditionName(EOpCondition Cond)
{
	switch (Cond)
	{
	case EOpCondition::None:             return TEXT("无条件");
	case EOpCondition::Chance:           return TEXT("概率");
	case EOpCondition::RoundAtLeast:     return TEXT("第N回合起");
	case EOpCondition::RoundAtMost:      return TEXT("前N回合");
	case EOpCondition::TargetHasStatus:  return TEXT("目标有状态");
	case EOpCondition::SelfHasStatus:    return TEXT("自身有状态");
	case EOpCondition::AttributeHighest: return TEXT("属性场上最高");
	case EOpCondition::TroopsBelowRatio: return TEXT("兵力低于比例");
	case EOpCondition::CumulativeCount:  return TEXT("累计次数");
	case EOpCondition::TargetHasActed:   return TEXT("目标本回合已行动");
	case EOpCondition::TriggerDamageIs:  return TEXT("触发伤害是");
	case EOpCondition::RepeatIs:         return TEXT("第几下");
	case EOpCondition::TargetIsEnemy:    return TEXT("目标是敌人");
	case EOpCondition::EveryNth:         return TEXT("每第几次");
	case EOpCondition::SourceWithin:     return TEXT("伤害来源距离不超过");
	case EOpCondition::HitThisCastAtLeast:return TEXT("本次被打中至少");
	case EOpCondition::BranchIs:         return TEXT("分支");
	case EOpCondition::AttackRangeAbove: return TEXT("攻击距离大于");
	case EOpCondition::ChosenIntLower:   return TEXT("连环目标智力低于自己");
	case EOpCondition::ChosenHasStatus:  return TEXT("连环目标处于");
	default:                             return TEXT("未知条件");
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
				|| Op.Verb == EEffectVerb::PickRandom;   // 随机挑人：对挑中的人（c5a）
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
