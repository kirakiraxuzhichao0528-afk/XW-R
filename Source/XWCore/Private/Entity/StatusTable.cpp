// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/StatusTable.h"
#include "Core/XWText.h"

const TCHAR* GetStatusKindName(EStatusKind Kind)
{
	switch (Kind)
	{
	case EStatusKind::Control:      return XWText::Ptr(TEXT("Enum.EStatusKind.Control"));
	case EStatusKind::DamageState:  return XWText::Ptr(TEXT("Enum.EStatusKind.DamageState"));
	case EStatusKind::DamageTag:    return XWText::Ptr(TEXT("Enum.EStatusKind.DamageTag"));
	case EStatusKind::ActionOutput: return XWText::Ptr(TEXT("Enum.EStatusKind.ActionOutput"));
	case EStatusKind::Recovery:     return XWText::Ptr(TEXT("Enum.EStatusKind.Recovery"));
	case EStatusKind::Marker:       return XWText::Ptr(TEXT("Enum.EStatusKind.Marker"));
	case EStatusKind::Group:        return XWText::Ptr(TEXT("Enum.EStatusKind.Group"));
	default:                        return XWText::Ptr(TEXT("Enum.EStatusKind.Default"));
	}
}

namespace XWStatusTable
{

bool IsDamageOverTime(FName Tag, bool* bOutStrategy)
{
	static const FName Waver(TEXT("Waver")), Panic(TEXT("Panic")), Burn(TEXT("Burn")), Curse(TEXT("Hex"));
	const bool bStrategy = Tag == Panic || Tag == Burn || Tag == Curse;
	if (bOutStrategy) { *bOutStrategy = bStrategy; }
	return bStrategy || Tag == Waver;
}

namespace
{
	FStatusDef Make(const TCHAR* Id, EStatusKind Kind, const TCHAR* Behavior,
		const TCHAR* Where, bool bInUse)
	{
		FStatusDef S;
		S.Id = Id;
		S.Kind = Kind;
		S.Behavior = Behavior;
		S.WhereItActs = Where;
		S.bInUse = bInUse;
		return S;
	}
}

const TArray<FStatusDef>& GetAll()
{
	static const TArray<FStatusDef> Table = []()
	{
		TArray<FStatusDef> T;

		// =================================================================
		// ⭐ 一、控制与行动限制（参照 §4-一，6 个）
		// =================================================================
		//
		//   ⚠️⚠️ 参照开头专门纠正过一个常见混淆：
		//      ```
		//      混乱 = 无法行动
		//      暴走 = 无差别攻击
		//      恐慌 = 伤害状态        ⭐ 它不在这一组！
		//      ```
		//
		//   ⭐⭐ 这六个里**只有五个**被洞察免疫 —— ⚠️ 围困**不在**免疫集合里。
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Hesitate"), EStatusKind::Control,
				TEXT("cannot cast active skills"), TEXT("active skill eligibility check"), /*bInUse*/ true));
			S.RestrictedRight = TEXT("NoActive");
			S.bWardedByInsight = true;
			// ⚠️ 参照：不直接禁普攻；⏳ 准备中的术式怎么处理**需单独验证**
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Cowed"), EStatusKind::Control,
				TEXT("cannot make basic attacks"), TEXT("basic attack eligibility check"), true));
			S.RestrictedRight = TEXT("NoBasicAttack");
			S.bWardedByInsight = true;
			// ⭐ 普攻不发生 → **间接**阻断依赖普攻的追击
			//    ⚠️ 不是去禁用他的追击术式（参照 §3-八）
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Confusion"), EStatusKind::Control,
				TEXT("cannot act"), TEXT("action permission check"), true));
			S.RestrictedRight = TEXT("NoBasicAttack|NoActive");
			S.bWardedByInsight = true;
			// ⚠️⚠️ 参照：**不能因此删除**已建立的指挥、被动和持续效果
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Rampage"), EStatusKind::Control,
				TEXT("attacks indiscriminately, may hit allies"), TEXT("target selection"), false));
			S.RestrictedRight = TEXT("NoOwnTarget");
			S.bWardedByInsight = true;
			// ⚠️ 参照：**不等于必定攻击友军**
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Taunt"), EStatusKind::Control,
				TEXT("forces the target to attack the applier"), TEXT("basic attack target override"), false));
			S.RestrictedRight = TEXT("NoOwnTarget");
			S.bWardedByInsight = true;
			// ⚠️ 参照：与**援护不同**；⏳ 距离不足、多挑衅并存的规则需测试
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Siege"), EStatusKind::Control,
				TEXT("cannot recover troops (no healing)"), TEXT("recovery eligibility check"), false));
			S.RestrictedRight = TEXT("NoHealing");
			// ⚠️⚠️ **洞察挡不住它** —— ⭐ 参照点名：不能据洞察自动免疫围困
			S.bWardedByInsight = false;
			// ⚠️ 参照：不等于治疗降低，**也不删除恢复触发器**
		}

		// =================================================================
		// ⭐ 二、伤害状态（4 个）+ 伤害标签（1 个）
		// =================================================================
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Waver"), EStatusKind::DamageState,
				TEXT("causes desertion and troop loss"), TEXT("status damage"), false));
			(void)S;
			// ⚠️ 参照：可能按回合触发，**也可能绑定普攻等事件** ——
			//    ⭐ 所以触发节点写在 op 上，不在这儿。
		}
		T.Add(Make(TEXT("Panic"), EStatusKind::DamageState,
			TEXT("loses troops over time per skill rules"), TEXT("status damage"), true));
			// ⚠️⚠️ 参照：恐慌**不附带**禁止主动术式 —— ⭐ 它不是控制类

		T.Add(Make(TEXT("Burn"), EStatusKind::DamageState,
			TEXT("fire-related damage over time"), TEXT("status damage"), true));
			// ⭐ 保留「燃烧」标签供增伤 / 追加 / 联动（焦骨·炎势就读它）

		T.Add(Make(TEXT("Hex"), EStatusKind::DamageState,
			TEXT("curse-type damage over time"), TEXT("status damage"), true));
			// ⚠️⚠️ 参照点名：必须与**名叫「妖术」的术式**分开，别共享 ID

		T.Add(Make(TEXT("FireAttack"), EStatusKind::DamageTag,
			TEXT("fire-related attack / damage descriptor"), TEXT("damage tag, not a status"), false));
			// ⚠️⚠️ 参照：**不能自动等同于燃烧状态**
			//    ⭐ 「复誓业火」同时有「发动火攻」和「使目标燃烧」——两者不是一件事

		// =================================================================
		// ⭐ 三、行动、输出与防护（8 个）
		// =================================================================
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Initiative"), EStatusKind::ActionOutput,
				TEXT("acts first"), TEXT("action order tag"), false));
			S.bBeneficial = true;
			// ⚠️⚠️ 参照：**不应实现为直接加大量速度**
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Combo"), EStatusKind::ActionOutput,
				TEXT("extra basic attacks"), TEXT("extra basic attack chance"), false));
			S.bBeneficial = true;
			// ⭐ 每次普攻产生**独立的后续事件**（追击要分别判）
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Split"), EStatusKind::ActionOutput,
				TEXT("basic attacks also damage enemies near the target"), TEXT("basic attack splash damage"), false));
			S.bBeneficial = true;
			// ⚠️⚠️ 参照：**不是多一次普攻，也不是额外追击**
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Counter"), EStatusKind::ActionOutput,
				TEXT("strikes back after taking the given attacks"), TEXT("on-hit trigger"), false));
			S.bBeneficial = true;
			// ⚠️ 参照：触发范围读术式，**别默认「受到任何伤害」**
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Cover"), EStatusKind::ActionOutput,
				TEXT("takes the given attacks for allies"), TEXT("damage target redirect"), false));
			S.bBeneficial = true;
			// ⚠️ 参照：**不等于挑衅**；⭐ 要保留原目标与实际承伤者
			//    （`FDamageRouting` 那三个目标就是为它留的）
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Evade"), EStatusKind::ActionOutput,
				TEXT("negates one matching hit"), TEXT("charge-based damage block"), true));
			S.bBeneficial = true;
			// ⚠️⚠️ 参照：**不是百分比减伤**
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Insight"), EStatusKind::ActionOutput,
				TEXT("immune to the given control statuses"), TEXT("status immunity filter"), false));
			S.bBeneficial = true;
			// ⚠️⚠️ 参照：**不等于免疫所有负面效果** ——
			//    ⭐ 它挡的正好是本表里 `bWardedByInsight == true` 的那五个
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Sidestep"), EStatusKind::ActionOutput,
				TEXT("spends a charge to reduce one hit"), TEXT("charge-based damage reduction"), true));
			S.bBeneficial = true;
			// ⚠️⚠️ 参照：**与完全规避分开** —— 规避是免掉，避锐是减少
		}

		// =================================================================
		// ⭐ 四、恢复与清除（5 个）
		// =================================================================
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Rest"), EStatusKind::Recovery,
				TEXT("recovers troops on a schedule"), TEXT("periodic recovery"), false));
			S.bBeneficial = true;
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("FirstAid"), EStatusKind::Recovery,
				TEXT("recovers once when the condition holds"), TEXT("instant recovery"), false));
			S.bBeneficial = true;
			S.bInstant = true;
			// ⚠️ 参照：**不限定「受伤后回血」**，也可能直接发动
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("MindAssault"), EStatusKind::Recovery,
				TEXT("recovers troops by damage dealt"), TEXT("damage listener + recovery"), false));
			S.bBeneficial = true;
			// ⚠️⚠️ 参照点名：必须与**名叫「攻心」的追击术式**分开，别共享 ID
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Calm"), EStatusKind::Recovery,
				TEXT("removes matching harmful effects"), TEXT("instant cleanse"), false));
			S.bInstant = true;
			// ⚠️ 参照：不等于获得持续免疫，**也不保证清除所有负面**
			//    ⭐ 官方修过「忠克猛烈」的追加伤害被镇静错误移除 ——
			//       ⚠️⚠️ 可移除范围要**逐条**定义
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("SeeThrough"), EStatusKind::Recovery,
				TEXT("removes matching beneficial effects"), TEXT("instant cleanse"), false));
			S.bInstant = true;
		}

		// =================================================================
		// ⭐ 五、本作自己的专属标记（参照 §4-五：不能强行归入通用控制）
		// =================================================================
		//
		//   ⚠️ 这三条**不是数值也不是伤害，是规则改变** ——
		//      ⭐ 术式侧只贴一个标记，规则写在这儿。
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Mark.Exposed"), EStatusKind::Marker,
				TEXT("our first attack on it ignores evasion"),
				TEXT("damage rule marker (Golden Eye: Insight)"), true));
			(void)S;
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Mark.PursuitCertain"), EStatusKind::Marker,
				TEXT("own basic attacks always trigger pursuit"),
				TEXT("pursuit rate rule (Windwalker Form)"), true));
			S.bBeneficial = true;
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("Mark.SkipTurn"), EStatusKind::Marker,
				TEXT("does not act this round"),
				TEXT("action permission (Aeon Form)"), true));
			S.RestrictedRight = TEXT("NoBasicAttack|NoActive");
			// ⚠️ 它**不是**混乱 —— ⭐ 混乱可被洞察挡，这一条是神话形态强加的
			S.bWardedByInsight = false;
		}

		// =================================================================
		// ⭐ 六、状态组 —— ⚠️ 它不是状态，是一组状态的名字
		// =================================================================
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("ControlGroup.Any"), EStatusKind::Group,
				TEXT("any control status"),
				TEXT("condition check (Frost Shell / Third Eyelid: Murmur)"), true));
			S.Members = { TEXT("Hesitate"), TEXT("Cowed"), TEXT("Confusion"),
						  TEXT("Rampage"), TEXT("Taunt"), TEXT("Siege") };
		}
		{
			FStatusDef& S = T.Add_GetRef(Make(TEXT("ControlGroup.ConfusionRampageCowedHesitate"),
				EStatusKind::Group, TEXT("applies one of these four at random"),
				TEXT("drawn at random when applied (Slumber signature)"), true));
			S.Members = { TEXT("Confusion"), TEXT("Rampage"), TEXT("Cowed"), TEXT("Hesitate") };
			// ⚠️ 它**不含围困** —— ⭐ 原文就是这四个，别顺手补全
		}
		{
			// 乱世百厄（ER-6-11g c5a）：动摇 · 恐慌 · 燃烧 · 诅咒 · 混乱 · 封技 · 暴走 · 缴械 · 嘲讽 · 禁疗
			FStatusDef& S = T.Add_GetRef(Make(TEXT("NegativeGroup.Ten"),
				EStatusKind::Group, TEXT("applies one of these ten at random"),
				TEXT("drawn at random when applied (Hundred Woes)"), true));
			S.Members = { TEXT("Waver"), TEXT("Panic"), TEXT("Burn"), TEXT("Hex"), TEXT("Confusion"),
						  TEXT("Hesitate"), TEXT("Rampage"), TEXT("Cowed"), TEXT("Taunt"), TEXT("Siege") };
		}

		return T;
	}();

	return Table;
}

const FStatusDef* Find(FName Tag)
{
	if (Tag.IsNone()) { return nullptr; }

	// ⭐⭐ 支持 `基名.来源` —— ⚠️ `燃烧.余烬` 与 `燃烧.星火` 查到同一条**定义**。
	//    ⭐ 而它们的**实例**是分开的（参照 §3-三：不能只按状态名保存一份数据）。
	//    ⚠️ 「标记.」与「控制组.」本身就带点，所以先按全名找，找不到再切。
	const TArray<FStatusDef>& All = GetAll();

	for (const FStatusDef& S : All)
	{
		if (S.Id == Tag) { return &S; }
	}

	const FString Full = Tag.ToString();
	int32 Dot = INDEX_NONE;
	if (Full.FindChar(TEXT('.'), Dot))
	{
		const FName Base(*Full.Left(Dot));
		for (const FStatusDef& S : All)
		{
			if (S.Id == Base) { return &S; }
		}
	}

	return nullptr;
}

bool IsWardedByInsight(FName Tag)
{
	const FStatusDef* S = Find(Tag);
	return S && S->bWardedByInsight;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 校验：术式里用到的状态名**必须在表里**
// ---------------------------------------------------------------------------
namespace
{
	/** ⚠️ 这些 `Tag` 不是状态名 —— ⭐ 它们是过滤器 / 属性名 / 池名 */
	bool IsNotAStatusTag(FName Tag)
	{
		static const TSet<FName> NonStatus = {
			// 移除过滤器
			TEXT("Harmful"), TEXT("Beneficial"),
			// 属性名
			TEXT("Strength"), TEXT("Endurance"), TEXT("Intelligence"), TEXT("Agility"), TEXT("AllAttributes"),
			// 距离种类
			TEXT("AttackRange"), TEXT("SkillRange"),
			// 额外行动种类
			TEXT("BasicAttack"), TEXT("FullTurn"),
			// Recast 池名
			TEXT("Self"), TEXT("RandomActiveOnField"),
		};
		return NonStatus.Contains(Tag);
	}

	bool CheckOne(const FEffectOp& Op, int32 Index, FString& OutWhy)
	{
		auto Verify = [&](FName Tag, const TCHAR* Where) -> bool
		{
			if (Tag.IsNone() || IsNotAStatusTag(Tag)) { return true; }
			if (Find(Tag) != nullptr) { return true; }

			OutWhy = FString::Printf(
				TEXT("op %d %s uses status \"%s\", which is not in the status table")
				TEXT(" (probably a made-up synonym; look up the real Id in StatusTable.cpp)"),
				Index, Where, *Tag.ToString());
			return false;
		};

		// ⭐ 只有这几个动词的 `Tag` 是状态名
		switch (Op.Verb)
		{
		case EEffectVerb::ApplyStatus:
		case EEffectVerb::RemoveStatus:
		case EEffectVerb::ConsumeStatus:
		case EEffectVerb::DetonateStatus:
		case EEffectVerb::ModifyStatusDuration:
			if (!Verify(Op.Tag, TEXT("target status"))) { return false; }
			break;
		default:
			break;
		}

		// ⭐ 条件里的状态名
		for (const FOpCondition& C : Op.Cond)
		{
			if (C.Kind == EOpCondition::TargetHasStatus
			 || C.Kind == EOpCondition::SelfHasStatus)
			{
				if (!Verify(C.Tag, TEXT("condition"))) { return false; }
			}
		}

		for (int32 S = 0; S < Op.SubOps.Num(); ++S)
		{
			if (!CheckOne(Op.SubOps[S], Index, OutWhy)) { return false; }
		}

		return true;
	}
}

bool ValidateStatusTags(const TArray<FEffectOp>& Ops, FString& OutWhy)
{
	for (int32 Index = 0; Index < Ops.Num(); ++Index)
	{
		if (!CheckOne(Ops[Index], Index, OutWhy)) { return false; }
	}
	return true;
}

} // namespace XWStatusTable
