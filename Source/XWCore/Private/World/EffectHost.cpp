// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EffectHost.h"

namespace XWEffectHost
{

namespace
{
	FCombatHost& EffectCombatHost() { static FCombatHost Host; return Host; }
	FSkillLookup& EffectSkillLookup() { static FSkillLookup Lookup = nullptr; return Lookup; }
}

void SetCombatHost(const FCombatHost& Host)
{
	EffectCombatHost() = Host;
}

void SetSkillLookup(FSkillLookup Lookup)
{
	EffectSkillLookup() = Lookup;
}

int32 GetAttackRange(const FXWWorld& World, FPersonHandle Person)
{
	return EffectCombatHost().GetAttackRange ? EffectCombatHost().GetAttackRange(World, Person) : 0;
}

float ComputeHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, float FixedRoll,
	EDamageFilter Source, bool bIgnoreDefense, FName FromSkill)
{
	return EffectCombatHost().ComputeHit ? EffectCombatHost().ComputeHit(World, A, B, Rate, bStrategy, FixedRoll, Source, bIgnoreDefense, FromSkill) : 0.0f;
}

float PreviewHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, EDamageFilter Source)
{
	return EffectCombatHost().PreviewHit ? EffectCombatHost().PreviewHit(World, A, B, Rate, bStrategy, Source) : 0.0f;
}

bool ApplyHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Damage,
	bool bStrategy, EDamageFilter Source, bool bIgnoreEvade, float* OutDealt)
{
	return EffectCombatHost().ApplyHit ? EffectCombatHost().ApplyHit(World, A, B, Damage, bStrategy, Source, bIgnoreEvade, OutDealt) : false;
}

float PerformBasicAttack(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target)
{
	return EffectCombatHost().PerformBasicAttack ? EffectCombatHost().PerformBasicAttack(World, Attacker, Target) : 0.0f;
}

int32 CastSkillAs(FXWWorld& World, FPersonHandle Caster, FName SkillId, FPersonHandle Forced)
{
	return EffectCombatHost().CastSkillAs ? EffectCombatHost().CastSkillAs(World, Caster, SkillId, Forced) : 0;
}

int32 RecastScaled(FXWWorld& World, FPersonHandle Caster, FName SkillId, float Scale)
{
	return EffectCombatHost().RecastScaled ? EffectCombatHost().RecastScaled(World, Caster, SkillId, Scale) : 0;
}

bool TickNow(FXWWorld& World, int32 EffectId)
{
	return EffectCombatHost().TickNow ? EffectCombatHost().TickNow(World, EffectId) : false;
}

const FNeutralSkillDef* FindSkill(FName Id)
{
	return EffectSkillLookup() ? EffectSkillLookup()(Id) : nullptr;
}

} // namespace XWEffectHost
