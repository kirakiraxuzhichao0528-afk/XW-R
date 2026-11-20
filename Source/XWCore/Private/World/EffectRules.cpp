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

} // namespace XWEffectRules
