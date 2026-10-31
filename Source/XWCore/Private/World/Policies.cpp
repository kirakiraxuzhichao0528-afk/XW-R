// Copyright Epic Games, Inc. All Rights Reserved.

// 国策（第一版落地 L3d-2；规则见 Policies.h）

#include "World/Policies.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Regime.h"
#include "World/Territory.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

const TCHAR* GetPolicyResultId(EPolicyResult Result)
{
	switch (Result)
	{
	case EPolicyResult::Ok:          return TEXT("Ok");
	case EPolicyResult::Unknown:     return TEXT("Unknown");
	case EPolicyResult::Locked:      return TEXT("Locked");
	case EPolicyResult::WrongRegime: return TEXT("WrongRegime");
	case EPolicyResult::Enacted:     return TEXT("Enacted");
	case EPolicyResult::GroupTaken:  return TEXT("GroupTaken");
	case EPolicyResult::SlotsFull:   return TEXT("SlotsFull");
	case EPolicyResult::Pushing:     return TEXT("Pushing");
	case EPolicyResult::NotEnacted:  return TEXT("NotEnacted");
	case EPolicyResult::TooSoon:     return TEXT("TooSoon");
	default:                         return TEXT("?");
	}
}

const TCHAR* GetPolicyResultName(EPolicyResult Result)
{
	switch (Result)
	{
	case EPolicyResult::Ok:          return XWText::Ptr(TEXT("Enum.EPolicyResult.Ok"));
	case EPolicyResult::Unknown:     return XWText::Ptr(TEXT("Enum.EPolicyResult.Unknown"));
	case EPolicyResult::Locked:      return XWText::Ptr(TEXT("Enum.EPolicyResult.Locked"));
	case EPolicyResult::WrongRegime: return XWText::Ptr(TEXT("Enum.EPolicyResult.WrongRegime"));
	case EPolicyResult::Enacted:     return XWText::Ptr(TEXT("Enum.EPolicyResult.Enacted"));
	case EPolicyResult::GroupTaken:  return XWText::Ptr(TEXT("Enum.EPolicyResult.GroupTaken"));
	case EPolicyResult::SlotsFull:   return XWText::Ptr(TEXT("Enum.EPolicyResult.SlotsFull"));
	case EPolicyResult::Pushing:     return XWText::Ptr(TEXT("Enum.EPolicyResult.Pushing"));
	case EPolicyResult::NotEnacted:  return XWText::Ptr(TEXT("Enum.EPolicyResult.NotEnacted"));
	case EPolicyResult::TooSoon:     return XWText::Ptr(TEXT("Enum.EPolicyResult.TooSoon"));
	default:                         return TEXT("?");
	}
}

namespace XWPolicies
{
namespace
{
	const TCHAR* PolicyFile = TEXT("Policies.csv");
	/** 分阶段推：过几格成、被挡几次失败 */
	constexpr int32 PushStages = 3;
	constexpr int32 PushBlocks = 3;

	TArray<FPolicyDef>& Rows() { static TArray<FPolicyDef> T; return T; }
	/** 方针那几条的倾向（给 `XWAIRules::GetDirections`，表序） */
	TArray<XWAIRules::FDirectionDef>& DirectionRows() { static TArray<XWAIRules::FDirectionDef> T; return T; }
	bool& Loaded() { static bool b = false; return b; }

	void FillTexts()
	{
		for (FPolicyDef& D : Rows())
		{
			D.DisplayName = XWData::Text(TEXT("Policies"), D.Id.ToString(), TEXT("Name"));
			D.Description = XWData::Text(TEXT("Policies"), D.Id.ToString(), TEXT("Description"));
			D.Leans.Name = D.DisplayName;
		}
		DirectionRows().Reset();
		for (const FPolicyDef& D : Rows()) { if (D.bDirection) { DirectionRows().Add(D.Leans); } }
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Group"), TEXT("Regime"), TEXT("Territory"), TEXT("Direction"), TEXT("AIWeight"), TEXT("MinYears"), TEXT("Effects"), TEXT("Leans"), TEXT("Note") };
		FXWCsvTable T;
		TArray<FPolicyDef> Out;
		XWData::LoadCsv(PolicyFile, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FPolicyDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Group = XWData::ParseIdCell(T, Row, TEXT("Group"));
			D.Regime = XWData::ParseIdCell(T, Row, TEXT("Regime"));
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Territory")), D.bTerritory, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Direction")), D.bDirection, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("AIWeight")), D.AIWeight, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("MinYears")), D.MinYears, OutErrors);
			FString Error;
			const FString Effects = T.Get(Row, T.FindColumn(TEXT("Effects")));
			if (!Effects.IsEmpty() && !XWModifiers::ParseEntries(Effects, D.Effects, Error)) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" ") + Error); }
			for (const FModifierEntry& E : D.Effects)   // 给本国的：格、城、文明、人，世界不行
			{
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (Effect && Effect->Scope == EModifierScope::World) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" world effects cannot come from a policy: ") + E.Effect.ToString()); }
			}
			D.Leans.Id = D.Id;
			D.Leans.Note = T.Get(Row, T.FindColumn(TEXT("Note")));
			const FString Leans = T.Get(Row, T.FindColumn(TEXT("Leans")));
			if (!Leans.IsEmpty() && !XWAIRules::ParseAdjustList(Leans, D.Leans.Adjusts, Error)) { OutErrors.Add(T.Where(Row, TEXT("Leans")) + TEXT(" ") + Error); }
			TArray<FString> Items;
			XWData::SplitList(Leans, Items);
			D.Leans.AdjustText = FString::Join(Items, *XWText::Str(TEXT("Common.ListSep")));
			if (!D.Regime.IsNone() && !XWRegime::Find(D.Regime)) { OutErrors.Add(T.Where(Row, TEXT("Regime")) + TEXT(" not in Regimes.csv")); }
			if (D.bDirection && (!D.Regime.IsNone() || D.AIWeight > 0.0f || D.bTerritory)) { OutErrors.Add(T.Where(Row, TEXT("Direction")) + TEXT(" directions are common, AIWeight 0, not for territories")); }
			if (D.Id.IsNone() || Out.ContainsByPredicate([&D](const FPolicyDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); }
			if (OutErrors.Num() == Before) { Out.Add(MoveTemp(D)); }
		}
		Rows() = MoveTemp(Out);
		FillTexts();
		Loaded() = true;
	}

	FXWDataTableRegistrar GPolicyTable(TEXT("Policies"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GPolicyText([]() { if (Loaded()) { FillTexts(); } });

	void Ensure()
	{
		if (Loaded()) { return; }
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Policies"), Errors);
	}

	// 星位图的跨表校验：星上写的国策都在表里
	bool PolicyExists(FName Id) { return Find(Id) != nullptr; }
	FXWUnlockTargetRegistrar GUnlockTarget(EUnlockType::Policy, &PolicyExists);

	/** 这条在这个政体下还算不算（政体专属的换了政体就作废） */
	bool FitsRegime(const FCivilization& C, const FPolicyDef& D) { return D.Regime.IsNone() || C.Regimes.Get(ERegimeKind::Polity) == D.Regime; }

	// 规则兜底的倾向（`XWAIRules` 不回头调这里）：立着的那几条
	void LeansOf(const FCivilization& C, TArray<const XWAIRules::FDirectionDef*>& Out)
	{
		for (const FPolicyHold& H : C.Regimes.Policies)
		{
			const FPolicyDef* D = Find(H.Id);
			if (D && FitsRegime(C, *D) && D->Leans.Adjusts.Num() > 0) { Out.Add(&D->Leans); }
		}
	}
	const TArray<XWAIRules::FDirectionDef>& AllDirections() { Ensure(); return DirectionRows(); }
	struct FLeanSourceRegistrar { FLeanSourceRegistrar() { XWAIRules::SetPolicySources(&LeansOf, &AllDirections); } } GLeanSource;

	FCivilization* CivOf(FXWWorld& World, FCivilizationHandle Civ) { return World.GetEntities().FindCivilization(Civ); }
	const FCivilization* CivOf(const FXWWorld& World, FCivilizationHandle Civ) { return World.GetEntities().FindCivilization(Civ); }

	void Note(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FName Id, int32 Count = 0, float Amount = 0.0f)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Civ = Civ;
		E.Id = Id;
		E.Count = Count;
		E.Amount = Amount;
		XWEvents::Note(World, MoveTemp(E));
	}

	void Put(FXWWorld& World, FCivilizationHandle Civ, FName Id)
	{
		FCivilization* C = CivOf(World, Civ);
		if (!C) { return; }
		FPolicyHold& H = C->Regimes.Policies.AddDefaulted_GetRef();
		H.Id = Id;
		H.Turn = World.GetCurrentTurn();
		Note(World, EWorldEventKind::PolicyEnacted, Civ, Id);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s enacts policy %s"), *C->Name, *Id.ToString());
	}

	FPushReview& PushReview() { static FPushReview R = nullptr; return R; }

	/** 推国策的那一票（敕令登记的）；没登记就当没人审、过了 */
	bool ReviewPush(const FXWWorld& World, FCivilizationHandle Civ, bool& bOutAnyReviewer)
	{
		bOutAnyReviewer = false;
		return PushReview() ? PushReview()(World, Civ, bOutAnyReviewer) : true;
	}

	/** 交出一份国策 Id 列表里作用对象对得上的条目 */
	void Emit(const FCivilization& C, const TArray<FName>& Ids, EModifierScope Scope, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		for (FName Id : Ids)   // 立的先后序：确定
		{
			const FPolicyDef* D = Find(Id);
			if (!D || !FitsRegime(C, *D)) { continue; }
			for (const FModifierEntry& E : D->Effects)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (!Effect || Effect->Scope != Scope) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("Policy");
				Hit.SourceId = D->Id;
				if (Query.bNames) { Hit.SourceName = D->DisplayName; }
				Hit.Entry = E;
			}
		}
	}

	/** 效果骨架的提供方：本国立着的国策；世袭贵族的领地再加家主立的 */
	void Provide(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Policies");   // 性能取样（L9c 加成提速）
		FCivilizationHandle Civ;
		FCityHandle Here;
		switch (Target.Scope)
		{
		case EModifierScope::Tile: Here = World.GetCities().GetTileOwner(Target.Tile); break;
		case EModifierScope::City: Here = Target.City; break;
		case EModifierScope::Civ: Civ = Target.Civ; break;
		case EModifierScope::Person:
			if (const FPerson* P = World.GetEntities().FindPerson(Target.Person); P && !P->IsMonster()) { Civ = P->Civilization; Here = World.GetCities().GetCityOf(Target.Person); }
			break;
		default: break;
		}
		if (const FCity* City = World.GetCities().Find(Here); City && !Civ.IsSet()) { Civ = City->Civilization; }
		const FCivilization* C = CivOf(World, Civ);
		if (!C) { return; }
		TArray<FName> Ids;
		for (const FPolicyHold& H : C->Regimes.Policies) { Ids.Add(H.Id); }
		Emit(*C, Ids, Target.Scope, Query, Out);
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		if (!Polity || !Polity->bCityMethods || !Here.IsSet() || Target.Scope == EModifierScope::Civ) { return; }
		TArray<FCityHandle> Land;   // 这座城和同一片领地（家族的城）
		XWTerritory::GetSharedTerritory(World, Here, Land);
		Land.AddUnique(Here);
		Land.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定性
		for (FCityHandle H : Land) { if (const FCity* City = World.GetCities().Find(H); City && City->Civilization == Civ) { Emit(*C, City->Methods, Target.Scope, Query, Out); } }
	}

	FXWModifierProviderRegistrar GProvider(&Provide);
}

const TArray<FPolicyDef>& GetAll()
{
	Ensure();
	return Rows();
}

const FPolicyDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FPolicyDef& D) { return D.Id == Id; });
}

bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FPolicyDef& Def)
{
	const FCivilization* C = CivOf(World, Civ);
	if (!C) { return false; }
	if (!Def.Regime.IsNone()) { return C->Regimes.Get(ERegimeKind::Polity) == Def.Regime; }   // 政体专属的跟着政体
	return XWProgress::IsUnlocked(EUnlockType::Policy, Def.Id, C->Progress, World.GetTrees());
}

void GetEnacted(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FPolicyDef*>& Out)
{
	const FCivilization* C = CivOf(World, Civ);
	for (const FPolicyHold& H : C ? C->Regimes.Policies : TArray<FPolicyHold>())
	{
		const FPolicyDef* D = Find(H.Id);
		if (D && FitsRegime(*C, *D)) { Out.Add(D); }
	}
}

int32 CountUsed(const FXWWorld& World, FCivilizationHandle Civ)
{
	TArray<const FPolicyDef*> Enacted;
	GetEnacted(World, Civ, Enacted);
	const FCivilization* C = CivOf(World, Civ);
	return Enacted.Num() + (C && !C->Regimes.PushPolicy.IsNone() ? 1 : 0);
}

FName GetPushing(const FXWWorld& World, FCivilizationHandle Civ, int32* OutStage, int32* OutBlocked)
{
	const FCivilization* C = CivOf(World, Civ);
	if (!C) { return NAME_None; }
	if (OutStage) { *OutStage = C->Regimes.PushStage; }
	if (OutBlocked) { *OutBlocked = C->Regimes.PushBlocked; }
	return C->Regimes.PushPolicy;
}

void GetDirections(const FXWWorld& World, FCivilizationHandle Civ, TArray<FName>& Out)
{
	TArray<const FPolicyDef*> Enacted;
	GetEnacted(World, Civ, Enacted);
	for (const FPolicyDef* D : Enacted) { if (D->bDirection) { Out.Add(D->Id); } }
}

EPolicyResult CanEnact(const FXWWorld& World, FCivilizationHandle Civ, FName Id)
{
	const FPolicyDef* Def = Find(Id);
	const FCivilization* C = CivOf(World, Civ);
	if (!Def || !C) { return EPolicyResult::Unknown; }
	if (!Def->Regime.IsNone() && C->Regimes.Get(ERegimeKind::Polity) != Def->Regime) { return EPolicyResult::WrongRegime; }
	if (!IsUnlocked(World, Civ, *Def)) { return EPolicyResult::Locked; }
	if (C->Regimes.PushPolicy == Id) { return EPolicyResult::Enacted; }
	TArray<const FPolicyDef*> Enacted;
	GetEnacted(World, Civ, Enacted);
	if (Enacted.Contains(Def)) { return EPolicyResult::Enacted; }
	const FPolicyDef* Pushing = Find(C->Regimes.PushPolicy);
	if (!Def->Group.IsNone() && (Enacted.ContainsByPredicate([Def](const FPolicyDef* X) { return X->Group == Def->Group; }) || (Pushing && Pushing->Group == Def->Group))) { return EPolicyResult::GroupTaken; }
	if (CountUsed(World, Civ) >= XWRegime::GetPolicySlots(World, Civ)) { return EPolicyResult::SlotsFull; }
	return EPolicyResult::Ok;
}

EPolicyResult Enact(FXWWorld& World, FCivilizationHandle Civ, FName Id, bool bStaged)
{
	const EPolicyResult R = CanEnact(World, Civ, Id);
	if (R != EPolicyResult::Ok) { return R; }
	FCivilization* C = CivOf(World, Civ);
	if (bStaged && !C->Regimes.PushPolicy.IsNone()) { return EPolicyResult::Pushing; }   // 一次只推一条
	bool bAnyReviewer = false;
	if (bStaged) { ReviewPush(World, Civ, bAnyReviewer); }
	if (bStaged && bAnyReviewer)   // 有人审：分阶段推
	{
		C->Regimes.PushPolicy = Id;
		C->Regimes.PushStage = 0;
		C->Regimes.PushBlocked = 0;
		return R;
	}
	Put(World, Civ, Id);
	return R;
}

EPolicyResult CanRevoke(const FXWWorld& World, FCivilizationHandle Civ, FName Id)
{
	const FCivilization* C = CivOf(World, Civ);
	if (!C || !Find(Id)) { return EPolicyResult::Unknown; }
	if (C->Regimes.PushPolicy == Id) { return EPolicyResult::Ok; }   // 不推了
	const FPolicyHold* H = C->Regimes.Policies.FindByPredicate([Id](const FPolicyHold& X) { return X.Id == Id; });
	if (!H) { return EPolicyResult::NotEnacted; }
	const int32 TurnsPerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
	if (World.GetCurrentTurn() - H->Turn < FMath::CeilToInt(Find(Id)->MinYears * TurnsPerYear)) { return EPolicyResult::TooSoon; }
	return EPolicyResult::Ok;
}

EPolicyResult Revoke(FXWWorld& World, FCivilizationHandle Civ, FName Id)
{
	const EPolicyResult R = CanRevoke(World, Civ, Id);
	if (R != EPolicyResult::Ok) { return R; }
	FCivilization* C = CivOf(World, Civ);
	if (C->Regimes.PushPolicy == Id) { C->Regimes.PushPolicy = NAME_None; C->Regimes.PushStage = 0; C->Regimes.PushBlocked = 0; return R; }
	C->Regimes.Policies.RemoveAll([Id](const FPolicyHold& X) { return X.Id == Id; });
	Note(World, EWorldEventKind::PolicyRevoked, Civ, Id);
	return R;
}

EPolicyResult CanSetDirections(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FName>& Ids)
{
	const FCivilization* C = CivOf(World, Civ);
	if (!C) { return EPolicyResult::Unknown; }
	for (int32 I = 0; I < Ids.Num(); ++I)
	{
		const FPolicyDef* D = Find(Ids[I]);
		if (!D || !D->bDirection) { return EPolicyResult::Unknown; }
		if (!IsUnlocked(World, Civ, *D)) { return EPolicyResult::Locked; }
		for (int32 J = 0; J < I; ++J) { if (Ids[J] == Ids[I]) { return EPolicyResult::Enacted; } }
	}
	TArray<FName> Now;
	GetDirections(World, Civ, Now);
	if (CountUsed(World, Civ) - Now.Num() + Ids.Num() > XWRegime::GetPolicySlots(World, Civ)) { return EPolicyResult::SlotsFull; }
	return EPolicyResult::Ok;
}

void SetDirections(FXWWorld& World, FCivilizationHandle Civ, const TArray<FName>& Ids)
{
	FCivilization* C = CivOf(World, Civ);
	if (!C || CanSetDirections(World, Civ, Ids) != EPolicyResult::Ok) { return; }
	TArray<FName> Now;
	GetDirections(World, Civ, Now);
	for (FName Id : Now)   // 换掉的方针不看最短年限
	{
		if (Ids.Contains(Id)) { continue; }
		C->Regimes.Policies.RemoveAll([Id](const FPolicyHold& X) { return X.Id == Id; });
		Note(World, EWorldEventKind::PolicyRevoked, Civ, Id);
	}
	for (FName Id : Ids) { if (!Now.Contains(Id)) { Put(World, Civ, Id); } }
}

void TickTurn(FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		FCivilization* C = CivOf(World, Civ);
		if (!C) { continue; }
		// 换了政体：专属的作废；槽变少了从最后立的撤
		C->Regimes.Policies.RemoveAll([C](const FPolicyHold& H) { const FPolicyDef* D = Find(H.Id); return !D || !FitsRegime(*C, *D); });
		if (const FPolicyDef* P = Find(C->Regimes.PushPolicy); !P || !FitsRegime(*C, *P)) { C->Regimes.PushPolicy = NAME_None; }
		const int32 Slots = XWRegime::GetPolicySlots(World, Civ);
		while (C->Regimes.Policies.Num() > 0 && CountUsed(World, Civ) > Slots)
		{
			const FName Last = C->Regimes.Policies.Last().Id;
			C->Regimes.Policies.Pop();
			Note(World, EWorldEventKind::PolicyRevoked, Civ, Last);
		}
		if (C->Regimes.PushPolicy.IsNone()) { continue; }
		// 分阶段推：每回合重算票，过了进一格、三格成；被挡三次失败
		const FName Id = C->Regimes.PushPolicy;
		bool bAnyReviewer = false;
		if (ReviewPush(World, Civ, bAnyReviewer)) { ++C->Regimes.PushStage; }
		else
		{
			++C->Regimes.PushBlocked;
			Note(World, EWorldEventKind::PolicyBlocked, Civ, Id, C->Regimes.PushBlocked, C->Regimes.PushBlocked >= PushBlocks ? 1.0f : 0.0f);
		}
		if (C->Regimes.PushStage >= PushStages || C->Regimes.PushBlocked >= PushBlocks)
		{
			const bool bDone = C->Regimes.PushStage >= PushStages;
			C->Regimes.PushPolicy = NAME_None;
			C->Regimes.PushStage = 0;
			C->Regimes.PushBlocked = 0;
			if (bDone) { Put(World, Civ, Id); }
		}
	}
}

void SetPushReview(FPushReview Review)
{
	PushReview() = Review;
}

} // namespace XWPolicies
