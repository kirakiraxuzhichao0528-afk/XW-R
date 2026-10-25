// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/StatusTable.h"
#include "Core/XWText.h"
#include "Core/XWData.h"

namespace XWStatusTable
{

bool IsDamageOverTime(FName Tag, bool* bOutStrategy)
{
	const FStatusDef* S = Find(Tag);
	const uint8 Dot = S ? S->DamageOverTime : 0;
	if (bOutStrategy) { *bOutStrategy = Dot == 2; }
	return Dot != 0;
}

namespace
{
	const TCHAR* StatusFile = TEXT("Statuses.csv");

	TArray<FStatusDef>& Storage() { static TArray<FStatusDef> T; return T; }
	bool& Loaded() { static bool b = false; return b; }

	FString TextName(const FStatusDef& S, TArray<FString>* OutErrors)
	{
		const bool bNamed = S.Kind != EStatusKind::Marker && S.Kind != EStatusKind::Group;
		return bNamed ? XWData::Text(TEXT("Statuses"), S.Id.ToString(), TEXT("Name"), OutErrors) : FString();
	}

	/** 读 `Statuses.csv`（第 4 步 4a，2026-10-20：原来写死在这个文件里，靠 Git 兜底） */
	void LoadStatuses(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("RestrictedRight"), TEXT("DamageOverTime"),
			TEXT("WardedByControlImmune"), TEXT("Dispellable"), TEXT("Beneficial"), TEXT("Instant"), TEXT("InUse"),
			TEXT("Members"), TEXT("Behavior"), TEXT("WhereItActs") };
		static const TArray<FString> Kinds = { TEXT("Control"), TEXT("DamageState"), TEXT("ActionOutput"),
			TEXT("Recovery"), TEXT("Marker"), TEXT("Group") };
		static const TArray<FString> Dots = { TEXT(""), TEXT("Physical"), TEXT("Strategy") };
		static_assert((int32)EStatusKind::Num == 6, "status kind names must change together with the enum");

		FXWCsvTable T;
		XWData::LoadCsv(StatusFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FStatusDef> Out;
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FStatusDef S;
			S.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (S.Id.IsNone() || Ids.Contains(S.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *S.Id.ToString())); }
			int32 Kind = 0;
			if (XWData::ParseChoice(T, Row, C(TEXT("Kind")), Kinds, Kind, OutErrors)) { S.Kind = (EStatusKind)Kind; }
			S.RestrictedRight = T.Get(Row, C(TEXT("RestrictedRight"))).Replace(TEXT(" "), TEXT(""));
			const FString Dot = T.Get(Row, C(TEXT("DamageOverTime"))).TrimStartAndEnd();
			const int32 DotIndex = Dots.IndexOfByKey(Dot);
			if (DotIndex == INDEX_NONE) { OutErrors.Add(T.Where(Row, TEXT("DamageOverTime")) + TEXT(" must be empty / Physical / Strategy")); }
			else { S.DamageOverTime = (uint8)DotIndex; }
			XWData::ParseBoolCell(T, Row, C(TEXT("WardedByControlImmune")), S.bWardedByControlImmune, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Dispellable")), S.bDispellable, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Beneficial")), S.bBeneficial, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Instant")), S.bInstant, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("InUse")), S.bInUse, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("Members"), S.Members);
			if ((S.Kind == EStatusKind::Group) != (S.Members.Num() > 0)) { OutErrors.Add(T.Where(Row, TEXT("Members")) + TEXT(" only groups have members, and groups need some")); }
			S.Behavior = T.Get(Row, C(TEXT("Behavior")));
			S.WhereItActs = T.Get(Row, C(TEXT("WhereItActs")));
			S.DisplayName = TextName(S, &OutErrors);
			if (OutErrors.Num() == Before) { Ids.Add(S.Id); Out.Add(MoveTemp(S)); }
		}
		for (const FStatusDef& S : Out)   // 组员要是表里的状态
		{
			for (FName M : S.Members)
			{
				if (!Ids.Contains(M)) { OutErrors.Add(FString::Printf(TEXT("%s group \"%s\" member \"%s\" is not in the table"), StatusFile, *S.Id.ToString(), *M.ToString())); }
			}
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GStatusTable(TEXT("Statuses"), [](TArray<FString>& OutErrors) { LoadStatuses(OutErrors); });
	FXWTextRefreshRegistrar GStatusText([]() { for (FStatusDef& S : Storage()) { S.DisplayName = TextName(S, nullptr); } });   // 切语言时重填
}

const TArray<FStatusDef>& GetAll()
{
	if (!Loaded())   // 没经过统一读表（测试）时第一次用自己读
	{
		TArray<FString> Errors;
		LoadStatuses(Errors);
		XWData::LogErrors(TEXT("Statuses"), Errors);
	}
	return Storage();
}

const FStatusDef* Find(FName Tag)
{
	if (Tag.IsNone()) { return nullptr; }

	// ⭐⭐ 支持 `基名.来源` —— ⚠️ `燃烧.克图格亚` 与 `燃烧.星火` 查到同一条**定义**。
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

bool IsWardedByControlImmune(FName Tag)
{
	const FStatusDef* S = Find(Tag);
	return S && S->bWardedByControlImmune;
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
				TEXT(" (probably a made-up synonym; look up the real Id in Statuses.csv)"),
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
			 || C.Kind == EOpCondition::SelfHasStatus
			 || C.Kind == EOpCondition::StacksAtLeast || C.Kind == EOpCondition::SelfStacksAtLeast   // 至少 N 层（4e-2b2）
			 || C.Kind == EOpCondition::SourceHasStatus)   // 伤害来源身上有（L5e）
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
