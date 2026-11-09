// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Regime.h"
#include "Core/XWDiag.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/AIRules.h"
#include "World/Institutions.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "Entity/BuildingTypes.h"
#include "World/Territory.h"
#include "World/XWWorld.h"

const TCHAR* GetRegimeKindId(ERegimeKind Kind)
{
	switch (Kind)
	{
	case ERegimeKind::Polity: return TEXT("Polity");
	default:                  return TEXT("?");
	}
}

const TCHAR* GetRegimeKindName(ERegimeKind Kind)
{
	switch (Kind)
	{
	case ERegimeKind::Polity: return XWText::Ptr(TEXT("Enum.ERegimeKind.Polity"));
	default:                  return TEXT("?");
	}
}

const TCHAR* GetSuccessionRuleId(ESuccessionRule Rule)
{
	switch (Rule)
	{
	case ESuccessionRule::HighestIntellectPlusStrength: return TEXT("HighestIntellectPlusStrength");
	default:                                            return TEXT("?");
	}
}

namespace XWRegime
{

namespace
{
	const TCHAR* RegimeFile = TEXT("Regimes.csv");

	/** 关系种类：组织 → 文明「隶属」（体制的组织属于哪个文明，5b） */
	const TCHAR* OrganOfKind = TEXT("OrganOf");

	TArray<FRegimeDef>& RegimeRows() { static TArray<FRegimeDef> T; return T; }
	bool& RegimeLoaded() { static bool b = false; return b; }

	/** 体制表的整体效果（5d-1）：效果骨架条目，给本文明，不能是世界的效果 */
	void ParseRegimeEntries(const FXWCsvTable& T, int32 Row, const TCHAR* Column, TArray<FModifierEntry>& Out, TArray<FString>& OutErrors)
	{
		const FString Text = T.Get(Row, T.FindColumn(Column));
		FString Error;
		if (!Text.IsEmpty() && !XWModifiers::ParseEntries(Text, Out, Error)) { OutErrors.Add(T.Where(Row, Column) + TEXT(" ") + Error); return; }
		for (const FModifierEntry& E : Out)
		{
			const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
			if (Effect && Effect->Scope == EModifierScope::World) { OutErrors.Add(T.Where(Row, Column) + TEXT(" world effects cannot come from a civilization: ") + E.Effect.ToString()); }
		}
	}

	void RegimeFillTexts()
	{
		for (FRegimeDef& D : RegimeRows())
		{
			D.DisplayName = XWData::Text(TEXT("Regimes"), D.Id.ToString(), TEXT("Name"));
			D.Summary = XWData::Text(TEXT("Regimes"), D.Id.ToString(), TEXT("Summary"));
		}
	}

	void RegimeLoad(TArray<FString>& OutErrors)
	{
		TArray<FRegimeDef> Defs;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Era"), TEXT("Organization"),
				TEXT("Succession"), TEXT("Effects"), TEXT("CityMethods"),
				TEXT("DefectGovernorShare"), TEXT("DefectFaithWeight"), TEXT("DefectTerritory"), TEXT("Review"),
				TEXT("PolicySlots"), TEXT("Schemes"), TEXT("Centralization"), TEXT("PromiseWill") };
			FXWCsvTable T;
			XWData::LoadCsv(RegimeFile, Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const int32 Before = OutErrors.Num();
				FRegimeDef D;
				D.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))));
				XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetRegimeKindId, D.Kind, OutErrors);
				XWData::ParseEnumCell(T, Row, TEXT("Era"), &GetEraId, D.Era, OutErrors);
				const FString Org = T.Get(Row, T.FindColumn(TEXT("Organization")));
				D.Organization = Org.IsEmpty() ? NAME_None : FName(*Org);
				if (D.Kind == ERegimeKind::Polity) { XWData::ParseEnumCell(T, Row, TEXT("Succession"), &GetSuccessionRuleId, D.Succession, OutErrors); }
				else if (!T.Get(Row, T.FindColumn(TEXT("Succession"))).IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Succession")) + TEXT(" only a Polity has a succession rule")); }
				ParseRegimeEntries(T, Row, TEXT("Effects"), D.Effects, OutErrors);
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("CityMethods")), D.bCityMethods, OutErrors);
				if (!T.Get(Row, T.FindColumn(TEXT("DefectGovernorShare"))).IsEmpty()) { XWData::ParseFloat(T, Row, T.FindColumn(TEXT("DefectGovernorShare")), D.DefectGovernorShare, OutErrors); }
				if (!T.Get(Row, T.FindColumn(TEXT("DefectFaithWeight"))).IsEmpty()) { XWData::ParseFloat(T, Row, T.FindColumn(TEXT("DefectFaithWeight")), D.DefectFaithWeight, OutErrors); }
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("DefectTerritory")), D.bDefectTerritory, OutErrors);
				D.Review = XWData::ParseIdCell(T, Row, TEXT("Review"));
				if (!D.Review.IsNone() && D.Review != TEXT("Council") && D.Review != TEXT("Vote") && D.Review != TEXT("ChurchVeto")) { OutErrors.Add(T.Where(Row, TEXT("Review")) + TEXT(" must be empty, Council, Vote or ChurchVeto")); }
				XWData::ParseInt(T, Row, T.FindColumn(TEXT("PolicySlots")), D.PolicySlots, OutErrors);
				XWData::ParseInt(T, Row, T.FindColumn(TEXT("Schemes")), D.Schemes, OutErrors);
				XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Centralization")), D.Centralization, OutErrors);
				if (!T.Get(Row, T.FindColumn(TEXT("PromiseWill"))).IsEmpty()) { XWData::ParseFloat(T, Row, T.FindColumn(TEXT("PromiseWill")), D.PromiseWill, OutErrors); }
				if (D.PolicySlots < 0 || D.Schemes < 0 || D.Centralization < 0.0f || D.Centralization > 1.0f) { OutErrors.Add(T.Where(Row, TEXT("PolicySlots")) + TEXT(" slots and schemes must be >= 0, centralization 0~1")); }
				if (D.DefectGovernorShare > 1.0f || D.DefectFaithWeight <= 0.0f) { OutErrors.Add(T.Where(Row, TEXT("DefectGovernorShare")) + TEXT(" governor share must be <= 1, faith weight > 0")); }
				if (D.Id.IsNone() || Defs.ContainsByPredicate([&D](const FRegimeDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); }
				if (OutErrors.Num() == Before) { Defs.Add(MoveTemp(D)); }
			}
			// 2.0 落地 D2-7：政体不能选、不能换，表里只留各国共用的那一套（B7 换成机构）
			if (Defs.Num() != 1) { OutErrors.Add(FString::Printf(TEXT("%s: exactly one polity row (the fixed set), got %d"), RegimeFile, Defs.Num())); }
		}
		RegimeRows() = MoveTemp(Defs);
		RegimeFillTexts();
		RegimeLoaded() = true;
	}

	FXWDataTableRegistrar GRegimeTable(TEXT("Regimes"), [](TArray<FString>& OutErrors) { RegimeLoad(OutErrors); });
	FXWTextRefreshRegistrar GRegimeText([]() { if (RegimeLoaded()) { RegimeFillTexts(); } });

	void RegimeEnsure()
	{
		if (RegimeLoaded()) { return; }
		TArray<FString> Errors;
		RegimeLoad(Errors);
		XWData::LogErrors(TEXT("Regimes"), Errors);
	}

	// 星位图的跨表校验（解耦 J5）
	bool RegimeExistsForProgress(FName Id) { return Find(Id) != nullptr; }
	FXWUnlockTargetRegistrar GRegimeUnlockTarget(EUnlockType::Regime, &RegimeExistsForProgress);

	const FCivilization* RegimeCivOf(const FXWWorld& World, FCivilizationHandle Civ) { return World.GetEntities().FindCivilization(Civ); }


	/** 加成骨架的提供方（5c）：读一格、一座城、一个文明、一个人时，交出它所属文明的体制整体效果里作用对象对得上的条目（圣训 2026-11-08 删，D2-1；国策由 `World/Policies` 提供） */
	void ProvideRegimeMethods(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: RegimeMethods");   // 性能取样（L9c 加成提速）
		FCivilizationHandle Civ;
		switch (Target.Scope)
		{
		case EModifierScope::Tile:
			if (const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Target.Tile))) { Civ = City->Civilization; }
			break;
		case EModifierScope::City:
			if (const FCity* City = World.GetCities().Find(Target.City)) { Civ = City->Civilization; }
			break;
		case EModifierScope::Civ: Civ = Target.Civ; break;
		case EModifierScope::Person:
			if (const FPerson* P = World.GetEntities().FindPerson(Target.Person); P && !P->IsMonster()) { Civ = P->Civilization; }
			break;
		default: break;
		}
		const FCivilization* C = RegimeCivOf(World, Civ);
		if (!C) { return; }
		for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K)   // 体制的整体效果（5d-1）
		{
			const FRegimeDef* Def = GetCurrent(World, Civ, (ERegimeKind)K);
			for (const FModifierEntry& E : Def ? Def->Effects : TArray<FModifierEntry>())
			{
				if (!Query.Wants(E.Effect)) { continue; }
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (!Effect || Effect->Scope != Target.Scope) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("Regime");
				Hit.SourceId = Def->Id;
				if (Query.bNames) { Hit.SourceName = Def->DisplayName; }
				Hit.Entry = E;
			}
		}
	}

	FXWModifierProviderRegistrar GRegimeMethodProvider(&ProvideRegimeMethods);

}

const TArray<FRegimeDef>& GetAll()
{
	RegimeEnsure();
	return RegimeRows();
}

const FRegimeDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FRegimeDef& D) { return D.Id == Id; });
}


const FRegimeDef* GetCurrent(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind)
{
	// 2.0 落地 D2-7：各国都是表里那唯一一套，看不到、换不了（B7 换成机构 12 阶）
	return RegimeCivOf(World, Civ) && GetAll().Num() > 0 ? &GetAll()[0] : nullptr;
}

int32 GetOrganization(const FXWWorld& World, FCivilizationHandle Civ, FName OrganizationKind)
{
	if (OrganizationKind.IsNone()) { return INDEX_NONE; }
	const FNetNode State = FNetNode::Of(Civ);
	for (const FNetOrganization& Org : World.Network.Organizations)   // 组织 Id 序：确定
	{
		if (Org.Kind == OrganizationKind && !Org.bEnded && XWNetwork::HasLabel(World, FNetNode::OfOrganization(Org.Id), OrganOfKind, State)) { return Org.Id; }
	}
	return INDEX_NONE;
}

void EnsureOrganization(FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Def = GetCurrent(World, Civ, ERegimeKind::Polity);
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!Def || !C || Def->Organization.IsNone() || GetOrganization(World, Civ, Def->Organization) != INDEX_NONE) { return; }
	const FString OrgName = XWText::Fmt(TEXT("Regime.OrganizationName"), TEXT("Civ"), FText::FromString(C->Name),
		TEXT("Organization"), FText::FromString(XWData::Text(TEXT("RegimeOrganizations"), Def->Organization.ToString(), TEXT("Name"))));
	const FNetNode Org = XWNetwork::CreateOrganization(World, Def->Organization, OrgName, World.GetRulerOf(Civ));
	XWNetwork::SetLabel(World, Org, OrganOfKind, FNetNode::Of(Civ), true, TEXT("RegimeAdopted"));
}

int32 GetPolicySlots(const FXWWorld& World, FCivilizationHandle Civ)
{
	// 2.0 落地 B7：开局几条（Params）+ 立过的机构各加的（Institutions.csv，D7-2c）
	const int32 Base = World.RegimeParams.PolicyBaseSlots + XWInstitutions::GetExtraPolicySlots(World, Civ);
	return FMath::Max(0, Base + FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("PolicySlots"), 0.0f)));
}

int32 GetSchemeSlots(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetCurrent(World, Civ, ERegimeKind::Polity);
	const int32 Base = Polity ? Polity->Schemes : 0;
	return FMath::Max(0, Base + FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("SchemeSlots"), 0.0f)));
}

float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ)
{
	return XWInstitutions::GetCentralization(World, Civ);   // 2.0 落地 B7：按立过的机构涨（D7-1 提议，占位）
}

} // namespace XWRegime
