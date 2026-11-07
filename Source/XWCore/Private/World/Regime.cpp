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
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "Entity/BuildingTypes.h"
#include "World/GodSpecials.h"
#include "World/Church.h"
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

const TCHAR* GetOfficeGovernsId(EOfficeGoverns Governs)
{
	switch (Governs)
	{
	case EOfficeGoverns::None:    return TEXT("None");
	case EOfficeGoverns::Capital: return TEXT("Capital");
	case EOfficeGoverns::City:    return TEXT("City");
	default:                      return TEXT("?");
	}
}

const TCHAR* GetOfficePickId(EOfficePick Pick)
{
	switch (Pick)
	{
	case EOfficePick::Legacy:     return TEXT("Legacy");
	case EOfficePick::Capital:    return TEXT("Capital");
	case EOfficePick::Election:   return TEXT("Election");
	case EOfficePick::Abdication: return TEXT("Abdication");
	case EOfficePick::Monarch:    return TEXT("Monarch");
	case EOfficePick::Superior:   return TEXT("Superior");
	case EOfficePick::Hereditary: return TEXT("Hereditary");
	case EOfficePick::Enfeoff:    return TEXT("Enfeoff");
	case EOfficePick::Church:     return TEXT("Church");
	case EOfficePick::ConsulElection: return TEXT("ConsulElection");
	case EOfficePick::Lineage:    return TEXT("Lineage");
	case EOfficePick::King:       return TEXT("King");
	default:                      return TEXT("?");
	}
}

const TCHAR* GetRegimeChangeResultId(ERegimeChangeResult Result)
{
	switch (Result)
	{
	case ERegimeChangeResult::Ok:        return TEXT("Ok");
	case ERegimeChangeResult::Unknown:   return TEXT("Unknown");
	case ERegimeChangeResult::Locked:    return TEXT("Locked");
	case ERegimeChangeResult::Same:      return TEXT("Same");
	case ERegimeChangeResult::Cooldown:  return TEXT("Cooldown");
	case ERegimeChangeResult::NeedEntry: return TEXT("NeedEntry");
	default:                             return TEXT("?");
	}
}

const TCHAR* GetRegimeChangeResultName(ERegimeChangeResult Result)
{
	switch (Result)
	{
	case ERegimeChangeResult::Ok:        return XWText::Ptr(TEXT("Enum.ERegimeChangeResult.Ok"));
	case ERegimeChangeResult::Unknown:   return XWText::Ptr(TEXT("Enum.ERegimeChangeResult.Unknown"));
	case ERegimeChangeResult::Locked:    return XWText::Ptr(TEXT("Enum.ERegimeChangeResult.Locked"));
	case ERegimeChangeResult::Same:      return XWText::Ptr(TEXT("Enum.ERegimeChangeResult.Same"));
	case ERegimeChangeResult::Cooldown:  return XWText::Ptr(TEXT("Enum.ERegimeChangeResult.Cooldown"));
	case ERegimeChangeResult::NeedEntry: return XWText::Ptr(TEXT("Enum.ERegimeChangeResult.NeedEntry"));
	default:                             return TEXT("?");
	}
}

namespace XWRegime
{

namespace
{
	const TCHAR* RegimeFile = TEXT("Regimes.csv");
	const TCHAR* RegimeOfficeFile = TEXT("RegimeOffices.csv");

	/** 关系种类：组织 → 文明「隶属」（体制的组织属于哪个文明，5b） */
	const TCHAR* OrganOfKind = TEXT("OrganOf");

	/** AI 打分的权重类别（`AIRules.csv`，键「体制 Id.因素」，因素是四维或八维的英文 Id） */
	const TCHAR* LeanKind = TEXT("RegimeLean");

	TArray<FRegimeDef>& RegimeRows() { static TArray<FRegimeDef> T; return T; }
	TArray<FRegimeOfficeDef>& RegimeOfficeRows() { static TArray<FRegimeOfficeDef> T; return T; }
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
		for (FRegimeOfficeDef& O : RegimeOfficeRows()) { O.DisplayName = XWData::Text(TEXT("Offices"), O.Office.ToString(), TEXT("Name")); }
	}

	void RegimeLoad(TArray<FString>& OutErrors)
	{
		TArray<FRegimeDef> Defs;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Era"), TEXT("Line"), TEXT("Entry"), TEXT("Organization"),
				TEXT("Succession"), TEXT("Effects"), TEXT("NewCityBuilding"), TEXT("NoNewCity"), TEXT("CityMethods"),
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
				D.Line = FName(*T.Get(Row, T.FindColumn(TEXT("Line"))));
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Entry")), D.bEntry, OutErrors);
				const FString Org = T.Get(Row, T.FindColumn(TEXT("Organization")));
				D.Organization = Org.IsEmpty() ? NAME_None : FName(*Org);
				if (D.Kind == ERegimeKind::Polity) { XWData::ParseEnumCell(T, Row, TEXT("Succession"), &GetSuccessionRuleId, D.Succession, OutErrors); }
				else if (!T.Get(Row, T.FindColumn(TEXT("Succession"))).IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Succession")) + TEXT(" only a Polity has a succession rule")); }
				ParseRegimeEntries(T, Row, TEXT("Effects"), D.Effects, OutErrors);
				const FString NewCity = T.Get(Row, T.FindColumn(TEXT("NewCityBuilding")));
				D.NewCityBuilding = NewCity.IsEmpty() ? NAME_None : FName(*NewCity);
				if (!D.NewCityBuilding.IsNone() && !XWBuilding::Find(D.NewCityBuilding)) { OutErrors.Add(T.Where(Row, TEXT("NewCityBuilding")) + TEXT(" is not a building in Buildings.csv")); }
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("NoNewCity")), D.bNoNewCity, OutErrors);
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
				if (D.Line.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Line")) + TEXT(" is empty")); }
				if (OutErrors.Num() == Before) { Defs.Add(MoveTemp(D)); }
			}
			// 每一脉在它出现的每个时代都要有入口
			for (const FRegimeDef& D : Defs)
			{
				if (!Defs.ContainsByPredicate([&D](const FRegimeDef& X) { return X.Kind == D.Kind && X.Line == D.Line && X.Era == D.Era && X.bEntry; }))
				{
					OutErrors.Add(FString::Printf(TEXT("%s: line %s has no entry in era %s"), RegimeFile, *D.Line.ToString(), GetEraId(D.Era)));
				}
			}
		}
		auto HasRegime = [&Defs](FName Id) { return Defs.ContainsByPredicate([Id](const FRegimeDef& X) { return X.Id == Id; }); };

		TArray<FRegimeOfficeDef> OfficeRows;
		{
			static const TArray<FString> Required = { TEXT("Regime"), TEXT("Office"), TEXT("Tier"), TEXT("Under"), TEXT("PerSuperior"), TEXT("Governs"), TEXT("Effects"), TEXT("Pick"), TEXT("Functions"), TEXT("Max"), TEXT("Unlock") };
			static const TArray<FName> KnownFunctions = { TEXT("Governor"), TEXT("General"), TEXT("Envoy"), TEXT("Intimate"), TEXT("Censor"), TEXT("Advisor"), TEXT("Council") };
			FXWCsvTable T;
			XWData::LoadCsv(RegimeOfficeFile, Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const int32 Before = OutErrors.Num();
				FRegimeOfficeDef O;
				O.Regime = FName(*T.Get(Row, T.FindColumn(TEXT("Regime"))));
				O.Office = FName(*T.Get(Row, T.FindColumn(TEXT("Office"))));
				XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier")), O.Tier, OutErrors);
				TArray<FString> Under;
				XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Under"))), Under);
				for (const FString& U : Under) { O.Under.Add(FName(*U)); }
				if (!T.Get(Row, T.FindColumn(TEXT("PerSuperior"))).IsEmpty()) { XWData::ParseInt(T, Row, T.FindColumn(TEXT("PerSuperior")), O.PerSuperior, OutErrors); }
				XWData::ParseEnumCell(T, Row, TEXT("Governs"), &GetOfficeGovernsId, O.Governs, OutErrors);
				XWData::ParseEnumCell(T, Row, TEXT("Pick"), &GetOfficePickId, O.Pick, OutErrors);
				TArray<FString> Functions;
				XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Functions"))), Functions);
				for (const FString& F : Functions)
				{
					if (!KnownFunctions.Contains(FName(*F))) { OutErrors.Add(T.Where(Row, TEXT("Functions")) + TEXT(" unknown function: ") + F); continue; }
					O.Functions.AddUnique(FName(*F));
				}
				if (!T.Get(Row, T.FindColumn(TEXT("Max"))).IsEmpty()) { XWData::ParseInt(T, Row, T.FindColumn(TEXT("Max")), O.Max, OutErrors); }
				O.Unlock = XWData::ParseIdCell(T, Row, TEXT("Unlock"));
				if (O.Pick == EOfficePick::King && (O.Tier != 2 || O.Governs != EOfficeGoverns::None)) { OutErrors.Add(T.Where(Row, TEXT("Pick")) + TEXT(" King-picked offices are tier 2 and govern no city")); }
				FString Error;
				const FString Effects = T.Get(Row, T.FindColumn(TEXT("Effects")));
				if (!Effects.IsEmpty() && !XWModifiers::ParseEntries(Effects, O.Effects, Error, /*bAllowScale*/ true)) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" ") + Error); }
				for (const FModifierEntry& E : O.Effects)   // 城的条目给他办事的城，人的条目给他自己
				{
					const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
					if (Effect && Effect->Scope != EModifierScope::City && Effect->Scope != EModifierScope::Person) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" office effects must be city or person effects: ") + E.Effect.ToString()); }
				}
				if (!HasRegime(O.Regime)) { OutErrors.Add(T.Where(Row, TEXT("Regime")) + TEXT(" not in ") + RegimeFile); }
				if (O.Office.IsNone() || OfficeRows.ContainsByPredicate([&O](const FRegimeOfficeDef& X) { return X.Regime == O.Regime && X.Office == O.Office; })) { OutErrors.Add(T.Where(Row, TEXT("Office")) + TEXT(" empty or duplicate in this regime")); }
				if (O.Tier < 1 || O.Tier > 3) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" must be 1~3")); }
				if ((O.Tier == 3) != (O.Under.Num() > 0)) { OutErrors.Add(T.Where(Row, TEXT("Under")) + TEXT(" tier-3 offices (and only they) name their superiors")); }
				if ((O.Tier == 1) != (O.Governs == EOfficeGoverns::Capital)) { OutErrors.Add(T.Where(Row, TEXT("Governs")) + TEXT(" the tier-1 office (and only it) governs the capital")); }
				if (OutErrors.Num() == Before) { OfficeRows.Add(MoveTemp(O)); }
			}
			for (const FRegimeOfficeDef& O : OfficeRows)   // 三级的上级要是同一体制的一级或二级
			{
				for (FName U : O.Under)
				{
					if (!OfficeRows.ContainsByPredicate([&O, U](const FRegimeOfficeDef& X) { return X.Regime == O.Regime && X.Office == U && X.Tier < 3; })) { OutErrors.Add(FString::Printf(TEXT("%s: %s superior %s is not a tier-1/2 office of %s"), RegimeOfficeFile, *O.Office.ToString(), *U.ToString(), *O.Regime.ToString())); }
				}
			}
			for (const FRegimeDef& D : Defs)   // 每个体制恰好一个一级
			{
				int32 Tier1 = 0;
				for (const FRegimeOfficeDef& O : OfficeRows) { Tier1 += O.Regime == D.Id && O.Tier == 1; }
				if (Tier1 != 1) { OutErrors.Add(FString::Printf(TEXT("%s: %s needs exactly one tier-1 office (has %d)"), RegimeOfficeFile, *D.Id.ToString(), Tier1)); }
			}
		}


		RegimeRows() = MoveTemp(Defs);
		RegimeOfficeRows() = MoveTemp(OfficeRows);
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

	/** 跨表校验：AIRules 的 RegimeLean 键是「体制 Id.因素」 */
	bool IsRegimeLeanFactor(const FString& Factor)
	{
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { if (Factor == GetAttributeId((EAttribute)A)) { return true; } }
		for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F) { if (Factor == GetCognitiveFunctionId((ECognitiveFunction)F)) { return true; } }
		return false;
	}

	struct FLeanCheckRegistrar
	{
		FLeanCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("AIRules RegimeLean"), [](TArray<FString>& OutErrors)
			{
				TArray<FName> Keys;
				XWAIRules::GetKeys(LeanKind, Keys);
				for (FName Key : Keys)
				{
					FString Regime, Factor;
					if (!Key.ToString().Split(TEXT("."), &Regime, &Factor, ESearchCase::CaseSensitive, ESearchDir::FromEnd) || !Find(FName(*Regime)) || !IsRegimeLeanFactor(Factor))
					{
						OutErrors.Add(FString::Printf(TEXT("AIRules.csv RegimeLean %s: write <regime Id>.<attribute or cognitive function Id>"), *Key.ToString()));
					}
				}
			});
		}
	};
	FLeanCheckRegistrar GLeanCheck;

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
		for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K)   // 体制的整体效果（5d-1）：冷却里不给
		{
			const FRegimeDef* Def = GetActive(World, Civ, (ERegimeKind)K);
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

const FRegimeOfficeDef* FindOffice(FName Regime, FName Office)
{
	RegimeEnsure();
	return RegimeOfficeRows().FindByPredicate([Regime, Office](const FRegimeOfficeDef& O) { return O.Regime == Regime && O.Office == Office; });
}

void GetOffices(FName Regime, TArray<const FRegimeOfficeDef*>& Out)
{
	RegimeEnsure();
	for (const FRegimeOfficeDef& O : RegimeOfficeRows()) { if (O.Regime == Regime) { Out.Add(&O); } }   // 表序
}


const FRegimeDef* GetCurrent(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind)
{
	const FCivilization* C = RegimeCivOf(World, Civ);
	return C ? Find(C->Regimes.Get(Kind)) : nullptr;
}

int32 GetCooldownLeft(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind)
{
	const FCivilization* C = RegimeCivOf(World, Civ);
	const int32 Switched = C ? C->Regimes.SwitchedTurn[(int32)Kind] : INDEX_NONE;
	if (Switched == INDEX_NONE) { return 0; }
	return FMath::Max(0, Switched + World.RegimeParams.SwitchCooldownTurns - World.GetCurrentTurn());
}

const FRegimeDef* GetActive(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind)
{
	return GetCooldownLeft(World, Civ, Kind) > 0 ? nullptr : GetCurrent(World, Civ, Kind);
}

bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Def)
{
	const FCivilization* C = RegimeCivOf(World, Civ);
	return C && XWProgress::IsUnlocked(EUnlockType::Regime, Def.Id, C->Progress, World.GetTrees());   // 只看星（L2a 起不看世界时代）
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

ERegimeChangeResult CanAdopt(const FXWWorld& World, FCivilizationHandle Civ, FName Id)
{
	const FRegimeDef* Def = Find(Id);
	if (!Def || !RegimeCivOf(World, Civ)) { return ERegimeChangeResult::Unknown; }
	if (!IsUnlocked(World, Civ, *Def)) { return ERegimeChangeResult::Locked; }
	const FRegimeDef* Now = GetCurrent(World, Civ, Def->Kind);
	if (!Now) { return ERegimeChangeResult::Ok; }   // 初次采用：哪一脉都行
	if (Now->Id == Id) { return ERegimeChangeResult::Same; }
	if (GetCooldownLeft(World, Civ, Def->Kind) > 0) { return ERegimeChangeResult::Cooldown; }
	if (Now->Line != Def->Line && !Def->bEntry) { return ERegimeChangeResult::NeedEntry; }
	return ERegimeChangeResult::Ok;
}

ERegimeChangeResult Adopt(FXWWorld& World, FCivilizationHandle Civ, FName Id)
{
	const ERegimeChangeResult Result = CanAdopt(World, Civ, Id);
	if (Result != ERegimeChangeResult::Ok) { return Result; }
	const FRegimeDef* Def = Find(Id);
	FCivilization* C = World.GetEntities().FindCivilization(Civ);
	const int32 K = (int32)Def->Kind;
	if (!C->Regimes.Current[K].IsNone()) { C->Regimes.SwitchedTurn[K] = World.GetCurrentTurn(); }
	C->Regimes.Current[K] = Id;   // 旧政体专属的国策在国策的回合结算里作废（L3d-2）
	const FString CivName = C->Name;

	// 体制的组织：同种的一国一个，换体制时延续（政体卡、宗教体制卡「组织延续」）
	if (!Def->Organization.IsNone() && GetOrganization(World, Civ, Def->Organization) == INDEX_NONE)
	{
		const FString OrgName = XWText::Fmt(TEXT("Regime.OrganizationName"), TEXT("Civ"), FText::FromString(CivName),
			TEXT("Organization"), FText::FromString(XWData::Text(TEXT("RegimeOrganizations"), Def->Organization.ToString(), TEXT("Name"))));
		const FNetNode Org = XWNetwork::CreateOrganization(World, Def->Organization, OrgName, World.GetRulerOf(Civ));
		XWNetwork::SetLabel(World, Org, OrganOfKind, FNetNode::Of(Civ), true, TEXT("RegimeAdopted"));
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s adopts %s %s"), *CivName, GetRegimeKindId(Def->Kind), *Id.ToString());
	XWDiag::Count(TEXT("RegimeAdopted"), Id, Civ.Index);   // 长跑的覆盖表（L8c1-4）
	World.RefreshAttributeBonuses();   // 整体效果里的四维加值（禅让制）当场生效
	return ERegimeChangeResult::Ok;
}

int32 GetPolicySlots(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetCurrent(World, Civ, ERegimeKind::Polity);
	const int32 Base = Polity ? Polity->PolicySlots : World.RegimeParams.NoPolityPolicySlots;
	return FMath::Max(0, Base + FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("PolicySlots"), 0.0f)));
}

int32 GetSchemeSlots(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetCurrent(World, Civ, ERegimeKind::Polity);
	const int32 Base = Polity ? Polity->Schemes : World.RegimeParams.NoPolitySchemes;
	return FMath::Max(0, Base + FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("SchemeSlots"), 0.0f)));
}

float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetCurrent(World, Civ, ERegimeKind::Polity);
	return Polity ? Polity->Centralization : World.RegimeParams.NoPolityCentralization;
}

bool ForbidsNewCity(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetCurrent(World, Civ, ERegimeKind::Polity);
	return Polity && Polity->bNoNewCity;
}

FName GetNewCityBuilding(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetActive(World, Civ, ERegimeKind::Polity);
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return Polity ? XWBuilding::ResolveFor(C ? C->Pathway : FName(), Polity->NewCityBuilding) : NAME_None;   // 主神有替换的楼就建替换的
}


namespace { FAIScoreAdjust& AIScoreAdjust() { static FAIScoreAdjust F = nullptr; return F; } }

float ScoreForAI(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Def)
{
	const FPerson* Ruler = World.GetEntities().FindPerson(World.GetRulerOf(Civ));
	if (!Ruler) { return 0.0f; }
	const FCivilization* C = RegimeCivOf(World, Civ);
	const FString Prefix = Def.Id.ToString() + TEXT(".");
	float Score = 0.0f;
	// 四维以 12 为 1、八维以 50 为 1，两类放在同一把尺上
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		const float W = XWAIRules::GetWeight(LeanKind, FName(*(Prefix + GetAttributeId((EAttribute)A))), 0.0f, C);
		if (W != 0.0f) { Score += W * Ruler->GetEffectiveAttribute((EAttribute)A) / 12.0f; }
	}
	for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F)
	{
		const float W = XWAIRules::GetWeight(LeanKind, FName(*(Prefix + GetCognitiveFunctionId((ECognitiveFunction)F))), 0.0f, C);
		if (W != 0.0f) { Score += W * Ruler->Personality.GetFunction((ECognitiveFunction)F) / 50.0f; }
	}
	if (AIScoreAdjust()) { Score += AIScoreAdjust()(World, Civ, Def); }   // 规则兜底登记的加减分（不能新建城的政体，B1，第一版落地 L8c5）
	return Score;
}

void SetAIScoreAdjust(FAIScoreAdjust Adjust) { AIScoreAdjust() = Adjust; }

int32 TickChoices(FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = RegimeCivOf(World, Civ);
	if (!C) { return 0; }
	const bool bPlayer = World.IsPlayerControlled(Civ);
	int32 Changed = 0;
	for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K)
	{
		const FRegimeDef* Now = GetCurrent(World, Civ, (ERegimeKind)K);
		if (bPlayer && Now) { continue; }   // 玩家：只替他换上第一个，以后自己换
		// AI 只往更晚的时代换（同一时代里不来回换，免得一直停着加成）
		const FRegimeDef* Best = nullptr;
		float BestScore = 0.0f;
		for (const FRegimeDef& Def : GetAll())   // 表序：同分取先列的
		{
			if (Def.Kind != (ERegimeKind)K || (Now && Def.Era <= Now->Era)) { continue; }
			if (CanAdopt(World, Civ, Def.Id) != ERegimeChangeResult::Ok) { continue; }
			const float Score = ScoreForAI(World, Civ, Def);
			if (!Best || Def.Era > Best->Era || (Def.Era == Best->Era && Score > BestScore)) { Best = &Def; BestScore = Score; }
		}
		if (Best && Adopt(World, Civ, Best->Id) == ERegimeChangeResult::Ok) { ++Changed; }
	}
	return Changed;
}

} // namespace XWRegime
