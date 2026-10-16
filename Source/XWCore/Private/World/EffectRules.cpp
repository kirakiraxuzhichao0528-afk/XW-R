// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EffectRules.h"
#include "Core/XWText.h"

const TCHAR* GetExpireReasonName(EExpireReason Reason)
{
	switch (Reason)
	{
	case EExpireReason::NaturalExpiry:     return XWText::Ptr(TEXT("Enum.EExpireReason.NaturalExpiry"));
	case EExpireReason::UsesExhausted:     return XWText::Ptr(TEXT("Enum.EExpireReason.UsesExhausted"));
	case EExpireReason::Dispelled:         return XWText::Ptr(TEXT("Enum.EExpireReason.Dispelled"));
	case EExpireReason::Overwritten:       return XWText::Ptr(TEXT("Enum.EExpireReason.Overwritten"));
	case EExpireReason::SourceInvalidated: return XWText::Ptr(TEXT("Enum.EExpireReason.SourceInvalidated"));
	case EExpireReason::TargetWounded:     return XWText::Ptr(TEXT("Enum.EExpireReason.TargetWounded"));
	case EExpireReason::BattleEnd:         return XWText::Ptr(TEXT("Enum.EExpireReason.BattleEnd"));
	default:                               return XWText::Ptr(TEXT("Enum.EExpireReason.Default"));
	}
}

bool CountsAsRemoved(EExpireReason Reason)
{
	// ⭐⭐ 参照 §3-四：「若存在**效果被移除后触发**的机制，
	//    **自然到期是否属于"被移除"必须单独定义**」。
	//
	// ⭐ 本作定：**不算**。
	//    ⚠️ 自然到期与次数用尽是**这个效果自己走完了**，不是被人拿掉的；
	//    ⚠️ 战斗结束更不是 —— 那时候什么都没了，触发「被移除后」毫无意义。
	return Reason == EExpireReason::Dispelled
		|| Reason == EExpireReason::Overwritten;
}

const TCHAR* GetApplyResultName(EApplyResult Result)
{
	switch (Result)
	{
	case EApplyResult::Applied:            return XWText::Ptr(TEXT("Enum.EApplyResult.Applied"));
	case EApplyResult::Refreshed:          return XWText::Ptr(TEXT("Enum.EApplyResult.Refreshed"));
	case EApplyResult::Stacked:            return XWText::Ptr(TEXT("Enum.EApplyResult.Stacked"));
	case EApplyResult::Replaced:           return XWText::Ptr(TEXT("Enum.EApplyResult.Replaced"));
	case EApplyResult::Suppressed:         return XWText::Ptr(TEXT("Enum.EApplyResult.Suppressed"));
	case EApplyResult::RejectedByImmunity: return XWText::Ptr(TEXT("Enum.EApplyResult.RejectedByImmunity"));
	case EApplyResult::RejectedByConflict: return XWText::Ptr(TEXT("Enum.EApplyResult.RejectedByConflict"));
	case EApplyResult::FailedProbability:  return XWText::Ptr(TEXT("Enum.EApplyResult.FailedProbability"));
	case EApplyResult::IllegalTarget:      return XWText::Ptr(TEXT("Enum.EApplyResult.IllegalTarget"));
	default:                               return XWText::Ptr(TEXT("Enum.EApplyResult.Default"));
	}
}


namespace XWEffectRules
{

namespace
{
	/** ⭐ 造一个「什么都不限」的选择器 */
	FEffectSelector Any()
	{
		FEffectSelector S;
		S.bAnyCategory = true;
		return S;
	}

	FEffectSelector OfCategory(EEffectCategory C)
	{
		FEffectSelector S;
		S.bAnyCategory = false;
		S.Category = C;
		return S;
	}

	bool Matches(const FEffectSelector& Sel, const FEffectInstance& E,
		const FEffectInstance& Other)
	{
		if (!Sel.bAnyCategory && Sel.Category != E.Category) { return false; }

		if (!Sel.StackGroup.IsNone() && Sel.StackGroup != E.StackGroup) { return false; }

		switch (Sel.SourceRelation)
		{
		case ESourceRelation::SameSource:
			if (E.Source != Other.Source) { return false; }
			break;
		case ESourceRelation::DifferentOnly:
			if (E.Source == Other.Source) { return false; }
			break;
		default:
			break;
		}

		// ⏳ `SourceSkillType` / `Direction` / `Filter` 现在没法比 ——
		//    ⚠️ `FEffectInstance` 上还没有这三个字段（🔗 旧 H-65）。
		//    ⭐ 写在这儿而不是悄悄跳过：**选择器有三项是哑的**。

		return true;
	}
}

const TArray<FConflictRule>& GetConflictRules()
{
	// =======================================================================
	// ⚠️⚠️ 参照 §3-五 那句是这张表存在的理由：
	//
	//   > **「同类效果冲突」不能实现成一句全局规则。**
	//
	//   ⭐ 所以这里是**一张有顺序的规则表**，不是一个 if。
	//   ⚠️ 按声明顺序匹配，第一条命中的说了算 —— ⭐ 表尾必须有兜底。
	// =======================================================================
	static const TArray<FConflictRule> Rules = []()
	{
		TArray<FConflictRule> R;

		// --- ① 同一个人给的、同一组的属性修正 → 刷新，不叠 -----------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::AttributeModifier);
			Rule.Existing = OfCategory(EEffectCategory::AttributeModifier);
			Rule.Incoming.SourceRelation = ESourceRelation::SameSource;
			Rule.Resolution = EStackPolicy::RefreshDuration;
			Rule.DurationResolution = EDurationResolution::KeepIncoming;
			Rule.Why = TEXT("The same person recasting the same domain renews it instead of stacking the multiplier; stacking would let a domain wipe out enemy attributes in eight turns");
		}

		// --- ② **不同人**给的同组属性修正 → 各自并存 -----------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::AttributeModifier);
			Rule.Existing = OfCategory(EEffectCategory::AttributeModifier);
			Rule.Incoming.SourceRelation = ESourceRelation::DifferentOnly;
			Rule.Resolution = EStackPolicy::Independent;
			Rule.Why = TEXT("Two angels each opening a domain should both count; merging would make the second angel useless");
		}

		// --- ③ 控制类：同名不叠，取**持续更长**的那个 ----------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::ActionRestriction);
			Rule.Existing = OfCategory(EEffectCategory::ActionRestriction);
			Rule.Resolution = EStackPolicy::KeepStronger;
			Rule.ComparisonBasis = EComparisonBasis::RemainingDuration;
			Rule.DurationResolution = EDurationResolution::KeepLonger;
			Rule.Why = TEXT("Crowd control must not stack duration: two 2-turn confusions becoming 4 turns would make a control chain unbreakable once started");
		}

		// --- ④ 次数型拦截（规避 / 避锐）→ 叠层，⚠️ 但**上限由术式给** -------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Interceptor);
			Rule.Existing = OfCategory(EEffectCategory::Interceptor);
			Rule.Resolution = EStackPolicy::StackCount;
			Rule.Why = TEXT("Stacking 2 layers per turn relies on this. The reference treats capped stacking as its own policy; here it is StackCount + FEffectOp::MaxStacks, no extra enum value");
		}

		// --- ⑤ 持续伤害（燃烧 / 恐慌 / 妖术）→ 不同来源各烧各的 -------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Periodic);
			Rule.Existing = OfCategory(EEffectCategory::Periodic);
			Rule.Incoming.SourceRelation = ESourceRelation::DifferentOnly;
			Rule.Resolution = EStackPolicy::Independent;
			Rule.Why = TEXT("The Ember main skill depends on this: it checks whether the target burns from this very skill; merging would lose who lit the fire. Reference 3-3: never keep one record per status name only");
		}

		// --- ⑥ 同来源的持续伤害 → 刷新，⚠️ 不叠 ----------------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Periodic);
			Rule.Existing = OfCategory(EEffectCategory::Periodic);
			Rule.Incoming.SourceRelation = ESourceRelation::SameSource;
			Rule.Resolution = EStackPolicy::RefreshDuration;
			Rule.DurationResolution = EDurationResolution::KeepIncoming;
			Rule.Why = TEXT("The same caster igniting again renews the burn instead of burning twice");
		}

		// --- ⑦ 免疫：同类只留一个 ------------------------------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Immunity);
			Rule.Existing = OfCategory(EEffectCategory::Immunity);
			Rule.Resolution = EStackPolicy::KeepStronger;
			Rule.ComparisonBasis = EComparisonBasis::RemainingDuration;
			Rule.DurationResolution = EDurationResolution::KeepLonger;
			Rule.Why = TEXT("Two insights mean nothing; keep the longer one");
		}

		// --- ⑧ 兜底 --------------------------------------------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = Any();
			Rule.Existing = Any();
			Rule.Resolution = EStackPolicy::Independent;
			Rule.Why = TEXT("Fallback: anything unmatched coexists. Coexist rather than reject, because a coexist bug is visible (numbers grow) while a reject bug is invisible (the effect silently does nothing)");
		}

		return R;
	}();

	return Rules;
}

const FConflictRule& ResolveConflict(const FEffectInstance& Incoming,
	const FEffectInstance& Existing)
{
	const TArray<FConflictRule>& Rules = GetConflictRules();

	for (const FConflictRule& Rule : Rules)
	{
		if (Matches(Rule.Incoming, Incoming, Existing)
		 && Matches(Rule.Existing, Existing, Incoming))
		{
			return Rule;
		}
	}

	// ⭐ 表尾一定是兜底，所以走不到这儿 —— ⚠️ 真走到了说明表被改坏了
	checkf(Rules.Num() > 0, TEXT("the conflict rule table is empty; it needs at least the fallback rule"));
	return Rules.Last();
}

bool IsEffectSuppressed(const FEffectInstance& Effect, const FBattleEffects& All)
{
	// ⭐⭐ 参照 §3-十二 要的第三个函数。
	//
	//   ⚠️⚠️ 它与免疫、净化是**三件事**：
	//      免疫 —— 阻止施加，⭐ 不清除已有
	//      净化 —— 删除已有，⭐ 不阻止再施加
	//      压制 —— ⭐ **存在但不参与结算**
	//
	// ⏳ 现在恒为 false —— ⚠️ 因为 `EStackPolicy::Suppress` 还没有内容在用，
	//    ⭐ 而 `FEffectInstance` 上也还没有「被谁压制」那个字段（🔗 旧 H-65）。
	//    ⭐⭐ 函数先立在这儿，是为了**压制不会被顺手写进免疫里** ——
	//       参照点名这三个不能共用一个函数。
	(void)Effect;
	(void)All;
	return false;
}

} // namespace XWEffectRules
