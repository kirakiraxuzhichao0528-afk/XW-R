// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SkillOps.h"

// ---------------------------------------------------------------------------
// ⭐ 构造器 —— ⚠️ 让内容表里一条 op 占**一行**
// ---------------------------------------------------------------------------
/**
 * ⚠️ 不加这一组的话，`GodContent.cpp` 里每条 op 要写六七行赋值 ——
 *    ⭐⭐ 而那会让「术式原文」与「翻译结果」**没法并排看**，
 *    而并排看正是 `FSignatureSkillDef::Effect` 原文保留下来的全部理由。
 */
namespace XWOps
{

inline FEffectOp Damage(EOpTarget Target, float Rate, int32 Count = 1,
	EOpFlags Flags = EOpFlags::None)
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
	int32 Rounds = 1, EOpFlags Flags = EOpFlags::None)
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
inline FEffectOp Flag(FEffectOp Op, EOpFlags Flags)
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
