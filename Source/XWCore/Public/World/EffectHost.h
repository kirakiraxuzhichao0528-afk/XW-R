// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SkillOpTypes.h"

class FXWWorld;
struct FNeutralSkillDef;

/**
 * 效果的宿主（解耦 J7，`C1-08`「效果是独立系统」）：效果指令要打人、要知道攻击距离、要借别人的术式时，
 * 不回头调战斗和术式，而是走这里。战斗用 `FXWEffectCombatHostRegistrar`、术式用 `FXWEffectSkillLookupRegistrar`
 * 在各自的 cpp 里登记，模块加载时就登记好；只登记一份，后登记的覆盖先登记的。
 * 下面的函数签名与默认参数和战斗那边原样一致，调用方只换了前缀。
 */
namespace XWEffectHost
{
	struct FCombatHost
	{
		int32 (*GetAttackRange)(const FXWWorld& World, FPersonHandle Person) = nullptr;
		float (*ComputeHit)(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, float FixedRoll,
			EDamageFilter Source, bool bIgnoreDefense, FName FromSkill) = nullptr;
		float (*PreviewHit)(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, EDamageFilter Source) = nullptr;
		bool (*ApplyHit)(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Damage,
			bool bStrategy, EDamageFilter Source, bool bIgnoreEvade, float* OutDealt) = nullptr;
		float (*PerformBasicAttack)(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target) = nullptr;
		int32 (*CastSkillAs)(FXWWorld& World, FPersonHandle Caster, FName SkillId, FPersonHandle Forced) = nullptr;
		int32 (*RecastScaled)(FXWWorld& World, FPersonHandle Caster, FName SkillId, float Scale) = nullptr;
		bool (*TickNow)(FXWWorld& World, int32 EffectId) = nullptr;
	};

	XWCORE_API void SetCombatHost(const FCombatHost& Host);

	using FSkillLookup = const FNeutralSkillDef* (*)(FName Id);
	XWCORE_API void SetSkillLookup(FSkillLookup Lookup);

	// --- 效果里用的入口（转给登记的宿主；没登记时返回 0 / false / nullptr）---

	/** 攻击距离（武器 + 效果加成） */
	XWCORE_API int32 GetAttackRange(const FXWWorld& World, FPersonHandle Person);
	/** 算一下伤害（不落地） */
	XWCORE_API float ComputeHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, float FixedRoll = -1.0f,
		EDamageFilter Source = EDamageFilter::BasicAttack, bool bIgnoreDefense = false, FName FromSkill = NAME_None);
	/** 按掷值中值预估伤害（持续伤害比强弱用） */
	XWCORE_API float PreviewHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy,
		EDamageFilter Source = EDamageFilter::DamageOverTime);
	/** 伤害落地 */
	XWCORE_API bool ApplyHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Damage,
		bool bStrategy = false, EDamageFilter Source = EDamageFilter::BasicAttack, bool bIgnoreEvade = false, float* OutDealt = nullptr);
	/** 打一下普攻 */
	XWCORE_API float PerformBasicAttack(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target);
	/** 以施法者身份发动一条术式（借术、指定发动） */
	XWCORE_API int32 CastSkillAs(FXWWorld& World, FPersonHandle Caster, FName SkillId, FPersonHandle Forced);
	/** 以施法者身份把一条术式再发动一次，数值 × Scale（回响万门廊；第 4 步 4e-2b2） */
	XWCORE_API int32 RecastScaled(FXWWorld& World, FPersonHandle Caster, FName SkillId, float Scale);
	/** 某条持续伤害当场多跳一次（劫火燎原野；4e-2b2）；不是持续伤害返回 false */
	XWCORE_API bool TickNow(FXWWorld& World, int32 EffectId);

	/** 查术式（类型、名字）；找不到返回 nullptr */
	XWCORE_API const FNeutralSkillDef* FindSkill(FName Id);
}

/** 在 .cpp 里用：`static FXWEffectCombatHostRegistrar GHost(MakeHost());` */
struct XWCORE_API FXWEffectCombatHostRegistrar
{
	explicit FXWEffectCombatHostRegistrar(const XWEffectHost::FCombatHost& Host) { XWEffectHost::SetCombatHost(Host); }
};

/** 在 .cpp 里用：`static FXWEffectSkillLookupRegistrar GLookup(&FindSkill);` */
struct XWCORE_API FXWEffectSkillLookupRegistrar
{
	explicit FXWEffectSkillLookupRegistrar(XWEffectHost::FSkillLookup Lookup) { XWEffectHost::SetSkillLookup(Lookup); }
};
