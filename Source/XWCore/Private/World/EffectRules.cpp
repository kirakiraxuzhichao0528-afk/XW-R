// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EffectRules.h"

const TCHAR* GetExpireReasonName(EExpireReason Reason)
{
	switch (Reason)
	{
	case EExpireReason::NaturalExpiry:     return TEXT("自然到期");
	case EExpireReason::UsesExhausted:     return TEXT("次数用尽");
	case EExpireReason::Dispelled:         return TEXT("被移除");
	case EExpireReason::Overwritten:       return TEXT("被覆盖");
	case EExpireReason::SourceInvalidated: return TEXT("来源失效");
	case EExpireReason::TargetWounded:     return TEXT("目标重伤");
	case EExpireReason::BattleEnd:         return TEXT("战斗结束");
	default:                               return TEXT("未知原因");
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
	case EApplyResult::Applied:            return TEXT("已施加");
	case EApplyResult::Refreshed:          return TEXT("已刷新");
	case EApplyResult::Stacked:            return TEXT("已叠加");
	case EApplyResult::Replaced:           return TEXT("已替换");
	case EApplyResult::Suppressed:         return TEXT("被压制");
	case EApplyResult::RejectedByImmunity: return TEXT("被免疫拒绝");
	case EApplyResult::RejectedByConflict: return TEXT("被冲突拒绝");
	case EApplyResult::FailedProbability:  return TEXT("概率未通过");
	case EApplyResult::IllegalTarget:      return TEXT("目标不合法");
	default:                               return TEXT("未知结果");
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
		//    ⚠️ `FEffectInstance` 上还没有这三个字段（🔗 H-65）。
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
			Rule.Why = TEXT("⭐ 同一个人反复放同一条领域，应该是续期不是叠倍率 —— "
				"⚠️ 叠的话「万门之庭」开八回合就能把敌人四维削没");
		}

		// --- ② **不同人**给的同组属性修正 → 各自并存 -----------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::AttributeModifier);
			Rule.Existing = OfCategory(EEffectCategory::AttributeModifier);
			Rule.Incoming.SourceRelation = ESourceRelation::DifferentOnly;
			Rule.Resolution = EStackPolicy::Independent;
			Rule.Why = TEXT("⭐ 两个天使各开各的领域，两份都该算 —— "
				"⚠️ 合并的话第二个天使等于白上");
		}

		// --- ③ 控制类：同名不叠，取**持续更长**的那个 ----------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::ActionRestriction);
			Rule.Existing = OfCategory(EEffectCategory::ActionRestriction);
			Rule.Resolution = EStackPolicy::KeepStronger;
			Rule.ComparisonBasis = EComparisonBasis::RemainingDuration;
			Rule.DurationResolution = EDurationResolution::KeepLonger;
			Rule.Why = TEXT("⚠️⚠️ 控制**不能叠时长** —— ⭐ 两条 2 回合的混乱叠成 4 回合，"
				"意味着控制链一旦起手就再也断不了");
		}

		// --- ④ 次数型拦截（规避 / 避锐）→ 叠层，⚠️ 但**上限由战法给** -------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Interceptor);
			Rule.Existing = OfCategory(EEffectCategory::Interceptor);
			Rule.Resolution = EStackPolicy::StackCount;
			Rule.Why = TEXT("⭐ 「避锐」每回合叠 2 层就是靠它。"
				"⚠️ 参照把「有上限叠加」单列为一种策略，⭐ 本作用 "
				"`StackCount` + `FEffectOp::MaxStacks` 表达，不另开一个枚举值");
		}

		// --- ⑤ 持续伤害（燃烧 / 恐慌 / 妖术）→ 不同来源各烧各的 -------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Periodic);
			Rule.Existing = OfCategory(EEffectCategory::Periodic);
			Rule.Incoming.SourceRelation = ESourceRelation::DifferentOnly;
			Rule.Resolution = EStackPolicy::Independent;
			Rule.Why = TEXT("⭐⭐ 这一条是「余烬主技能」能成立的前提：它要判"
				"「目标已处于**本战法的**燃烧」—— ⚠️ 合并之后就分不出是谁点的火了。"
				"⭐ 参照 §3-三：**不能只按状态名称保存一份数据**");
		}

		// --- ⑥ 同来源的持续伤害 → 刷新，⚠️ 不叠 ----------------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Periodic);
			Rule.Existing = OfCategory(EEffectCategory::Periodic);
			Rule.Incoming.SourceRelation = ESourceRelation::SameSource;
			Rule.Resolution = EStackPolicy::RefreshDuration;
			Rule.DurationResolution = EDurationResolution::KeepIncoming;
			Rule.Why = TEXT("⭐ 自己重复点火 = 续烧，不是烧两倍");
		}

		// --- ⑦ 免疫：同类只留一个 ------------------------------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = OfCategory(EEffectCategory::Immunity);
			Rule.Existing = OfCategory(EEffectCategory::Immunity);
			Rule.Resolution = EStackPolicy::KeepStronger;
			Rule.ComparisonBasis = EComparisonBasis::RemainingDuration;
			Rule.DurationResolution = EDurationResolution::KeepLonger;
			Rule.Why = TEXT("⭐ 两个洞察没有意义，留久的那个");
		}

		// --- ⑧ 兜底 --------------------------------------------------------
		{
			FConflictRule& Rule = R.AddDefaulted_GetRef();
			Rule.Incoming = Any();
			Rule.Existing = Any();
			Rule.Resolution = EStackPolicy::Independent;
			Rule.Why = TEXT("⚠️⚠️ 兜底：**没匹配上的一律并存**。"
				"⭐ 选「并存」不选「拒绝」，是因为并存的错**看得见**（数字变大了），"
				"而拒绝的错**看不见**（那条效果悄悄没生效）");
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
	checkf(Rules.Num() > 0, TEXT("冲突规则表是空的 —— ⚠️ 至少要有兜底那条"));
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
	//    ⭐ 而 `FEffectInstance` 上也还没有「被谁压制」那个字段（🔗 H-65）。
	//    ⭐⭐ 函数先立在这儿，是为了**压制不会被顺手写进免疫里** ——
	//       参照点名这三个不能共用一个函数。
	(void)Effect;
	(void)All;
	return false;
}

} // namespace XWEffectRules
