// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EffectRules.h"
#include "Core/XWText.h"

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
