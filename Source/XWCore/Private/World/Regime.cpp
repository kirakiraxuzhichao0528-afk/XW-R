// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Regime.h"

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

const TCHAR* GetMethodKindId(EMethodKind Kind)
{
	switch (Kind)
	{
	case EMethodKind::Policy:  return TEXT("Policy");
	case EMethodKind::Precept: return TEXT("Precept");
	default:                   return TEXT("?");
	}
}

const TCHAR* GetMethodKindName(EMethodKind Kind)
{
	switch (Kind)
	{
	case EMethodKind::Policy:  return XWText::Ptr(TEXT("Enum.EMethodKind.Policy"));
	case EMethodKind::Precept: return XWText::Ptr(TEXT("Enum.EMethodKind.Precept"));
	default:                   return TEXT("?");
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

const TCHAR* GetRegimeMethodResultId(ERegimeMethodResult Result)
{
	switch (Result)
	{
	case ERegimeMethodResult::Ok:            return TEXT("Ok");
	case ERegimeMethodResult::Unknown:       return TEXT("Unknown");
	case ERegimeMethodResult::NoRegime:      return TEXT("NoRegime");
	case ERegimeMethodResult::NoChurch:      return TEXT("NoChurch");
	case ERegimeMethodResult::WrongRegime:   return TEXT("WrongRegime");
	case ERegimeMethodResult::WrongGod:      return TEXT("WrongGod");
	case ERegimeMethodResult::EraNotReached: return TEXT("EraNotReached");
	case ERegimeMethodResult::Chosen:        return TEXT("Chosen");
	default:                                 return TEXT("?");
	}
}

const TCHAR* GetRegimeMethodResultName(ERegimeMethodResult Result)
{
	switch (Result)
	{
	case ERegimeMethodResult::Ok:            return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.Ok"));
	case ERegimeMethodResult::Unknown:       return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.Unknown"));
	case ERegimeMethodResult::NoRegime:      return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.NoRegime"));
	case ERegimeMethodResult::NoChurch:      return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.NoChurch"));
	case ERegimeMethodResult::WrongRegime:   return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.WrongRegime"));
	case ERegimeMethodResult::WrongGod:      return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.WrongGod"));
	case ERegimeMethodResult::EraNotReached: return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.EraNotReached"));
	case ERegimeMethodResult::Chosen:        return XWText::Ptr(TEXT("Enum.ERegimeMethodResult.Chosen"));
	default:                                 return TEXT("?");
	}
}

namespace XWRegime
{

namespace
{
	const TCHAR* RegimeFile = TEXT("Regimes.csv");
	const TCHAR* RegimeOfficeFile = TEXT("RegimeOffices.csv");
	const TCHAR* RegimeMethodFile = TEXT("RegimeMethods.csv");

	/** 关系种类：组织 → 文明「隶属」（体制的组织属于哪个文明，5b） */
	const TCHAR* OrganOfKind = TEXT("OrganOf");

	/** AI 打分的权重类别（`AIRules.csv`，键「体制 Id.因素」，因素是四维或八维的英文 Id） */
	const TCHAR* LeanKind = TEXT("RegimeLean");

	TArray<FRegimeDef>& RegimeRows() { static TArray<FRegimeDef> T; return T; }
	TArray<FRegimeOfficeDef>& RegimeOfficeRows() { static TArray<FRegimeOfficeDef> T; return T; }
	TArray<FRegimeMethodDef>& RegimeMethodRows() { static TArray<FRegimeMethodDef> T; return T; }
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
		for (FRegimeMethodDef& M : RegimeMethodRows())
		{
			M.DisplayName = XWData::Text(TEXT("RegimeMethods"), M.Id.ToString(), TEXT("Name"));
			M.Description = XWData::Text(TEXT("RegimeMethods"), M.Id.ToString(), TEXT("Description"));
		}
	}

	void RegimeLoad(TArray<FString>& OutErrors)
	{
		TArray<FRegimeDef> Defs;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Era"), TEXT("Line"), TEXT("Entry"), TEXT("Organization"),
				TEXT("Succession"), TEXT("Effects"), TEXT("NewCityBuilding"), TEXT("NoNewCity"), TEXT("CityMethods"),
				TEXT("DefectGovernorShare"), TEXT("DefectFaithWeight"), TEXT("DefectTerritory"), TEXT("Review") };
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
			static const TArray<FString> Required = { TEXT("Regime"), TEXT("Office"), TEXT("Tier"), TEXT("Under"), TEXT("PerSuperior"), TEXT("Governs"), TEXT("Effects"), TEXT("Pick") };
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

		TArray<FRegimeMethodDef> MethodRows;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Era"), TEXT("Group"), TEXT("Regime"), TEXT("Pathway"), TEXT("AIWeight"), TEXT("Effects") };
			FXWCsvTable T;
			XWData::LoadCsv(RegimeMethodFile, Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const int32 Before = OutErrors.Num();
				FRegimeMethodDef M;
				M.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))));
				XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetMethodKindId, M.Kind, OutErrors);
				XWData::ParseEnumCell(T, Row, TEXT("Era"), &GetEraId, M.Era, OutErrors);
				M.Group = FName(*T.Get(Row, T.FindColumn(TEXT("Group"))));
				const FString Regime = T.Get(Row, T.FindColumn(TEXT("Regime")));
				M.Regime = Regime.IsEmpty() ? NAME_None : FName(*Regime);
				const FString Pathway = T.Get(Row, T.FindColumn(TEXT("Pathway")));
				M.Pathway = Pathway.IsEmpty() ? NAME_None : FName(*Pathway);
				XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("AIWeight")), M.AIWeight, OutErrors);
				FString Error;
				const FString Effects = T.Get(Row, T.FindColumn(TEXT("Effects")));
				if (!Effects.IsEmpty() && !XWModifiers::ParseEntries(Effects, M.Effects, Error)) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" ") + Error); }
				for (const FModifierEntry& E : M.Effects)   // 给本文明的：格、城、文明、人都行，世界不行
				{
					const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
					if (Effect && Effect->Scope == EModifierScope::World) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" world effects cannot come from a civilization: ") + E.Effect.ToString()); }
				}
				if (!M.Pathway.IsNone() && !XWPantheonContent::FindPathway(M.Pathway)) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" is not a pathway in the pathway table")); }
				if (!M.Regime.IsNone() && !HasRegime(M.Regime)) { OutErrors.Add(T.Where(Row, TEXT("Regime")) + TEXT(" not in ") + RegimeFile); }
				if (M.Id.IsNone() || M.Group.IsNone() || MethodRows.ContainsByPredicate([&M](const FRegimeMethodDef& X) { return X.Id == M.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" Id / Group empty, or Id duplicate")); }
				if (OutErrors.Num() == Before) { MethodRows.Add(MoveTemp(M)); }
			}
		}

		RegimeRows() = MoveTemp(Defs);
		RegimeOfficeRows() = MoveTemp(OfficeRows);
		RegimeMethodRows() = MoveTemp(MethodRows);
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

	/** 方略按城记的政体（世袭贵族制）：现在是不是 */
	bool CityMethodsOn(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FRegimeDef* P = GetCurrent(World, Civ, ERegimeKind::Polity);
		return P && P->bCityMethods;
	}

	/** 这一条记在哪：按城记的政体下，方略记在首都那份（王 = 首席贵族自己选的）；其余记在文明上 */
	const TArray<FName>* MethodList(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeMethodDef& M)
	{
		if (M.Kind == EMethodKind::Policy && CityMethodsOn(World, Civ))
		{
			const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
			return Capital ? &Capital->Methods : nullptr;
		}
		const FCivilization* C = RegimeCivOf(World, Civ);
		return C ? &C->Regimes.Methods : nullptr;
	}

	/** 交出一份方略列表里作用对象对得上的条目 */
	void EmitMethods(const TArray<FName>& List, EModifierScope Scope, TArray<FModifierHit>& Out)
	{
		for (FName Id : List)   // 选的先后序：确定性
		{
			const FRegimeMethodDef* M = FindMethod(Id);
			if (!M) { continue; }
			for (const FModifierEntry& E : M->Effects)
			{
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (!Effect || Effect->Scope != Scope) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("RegimeMethod");
				Hit.SourceId = M->Id;
				Hit.SourceName = M->DisplayName;
				Hit.Entry = E;
			}
		}
	}

	/** 加成骨架的提供方（5c）：读一格、一座城、一个文明、一个人时，交出它所属文明选了的方略与教义里作用对象对得上的条目 */
	void ProvideRegimeMethods(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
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
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (!Effect || Effect->Scope != Target.Scope) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("Regime");
				Hit.SourceId = Def->Id;
				Hit.SourceName = Def->DisplayName;
				Hit.Entry = E;
			}
		}
		EmitMethods(C->Regimes.Methods, Target.Scope, Out);
		if (CityMethodsOn(World, Civ))   // 世袭贵族制：这座城和同一片领地（家族的城）各家主选的方略（5i）
		{
			FCityHandle Here;
			if (Target.Scope == EModifierScope::City) { Here = Target.City; }
			else if (Target.Scope == EModifierScope::Tile) { Here = World.GetCities().GetTileOwner(Target.Tile); }
			else if (Target.Scope == EModifierScope::Person) { Here = World.GetCities().GetCityOf(Target.Person); }
			if (!Here.IsSet()) { return; }
			TArray<FCityHandle> Land;
			XWTerritory::GetSharedTerritory(World, Here, Land);
			Land.AddUnique(Here);
			Land.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定性
			for (FCityHandle H : Land) { if (const FCity* City = World.GetCities().Find(H); City && City->Civilization == Civ) { EmitMethods(City->Methods, Target.Scope, Out); } }
		}
	}

	FXWModifierProviderRegistrar GRegimeMethodProvider(&ProvideRegimeMethods);

	// 教义的事件类作用（5c）：效果骨架只给数，这里在事件发生时照数去做

	/** 本国有人晋升：全国每座城加信仰（群星归位之时），晋升的人加绝望（代价） */
	void OnMethodEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Promoted) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Event.Person);
		FCivilization* C = P && !P->IsMonster() ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;
		if (!C) { return; }
		const FModifierTarget Target = FModifierTarget::OfCiv(P->Civilization);
		if (const float Faith = XWModifiers::Apply(World, Target, TEXT("PromotionFaith"), 0.0f); Faith > 0.0f)
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(P->Civilization, Cities);
			XWHoldings::Earn(World, FHolder::Treasury(P->Civilization), EYieldType::Faith, Faith * Cities.Num(), TEXT("PromotionFaith"));
		}
		if (const float Despair = XWModifiers::Apply(World, Target, TEXT("PromotionDespair"), 0.0f); Despair > 0.0f)
		{
			FRelationWriteOptions Options;
			Options.Reason = TEXT("Doctrine");
			XWNetwork::Add(World, FNetNode::Of(Event.Person), TEXT("Despair"), FNetNode::MakeSelf(), Despair, Options);
		}
	}

	/** 外国人杀了本国人：死者所在城（在城外死的算最后出的那座城）的本国人记恨凶手（蛇父之咒，C0-13 走关系网络） */
	void OnMethodDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName)
	{
		const FPerson* D = World.GetEntities().FindPerson(Dead);
		const FPerson* K = World.GetEntities().FindPerson(Slayer);
		if (!D || !K || D->IsMonster() || K->IsMonster() || !D->Civilization.IsSet() || K->Civilization == D->Civilization) { return; }
		const float Hatred = XWModifiers::Apply(World, FModifierTarget::OfCiv(D->Civilization), TEXT("SlayerHatred"), 0.0f);
		const FCityHandle In = World.GetCities().GetCityOf(Dead);
		const FCity* City = World.GetCities().Find(In.IsSet() ? In : D->FromCity);   // 在城外死的，算他最后出的那座城
		if (Hatred <= 0.0f || !City || City->Civilization != D->Civilization) { return; }
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Doctrine");
		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)   // 城里名单序：确定
		{
			const FPerson* Q = World.GetEntities().FindPerson(H);
			if (H == Dead || !Q || Q->IsMonster() || Q->Civilization != D->Civilization) { continue; }
			XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(Slayer), Hatred, Options);
		}
	}

	FXWEventListenerRegistrar GMethodListener(&OnMethodEvent, nullptr, &OnMethodDeath);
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

const TArray<FRegimeMethodDef>& GetMethods()
{
	RegimeEnsure();
	return RegimeMethodRows();
}

const FRegimeMethodDef* FindMethod(FName Id)
{
	return GetMethods().FindByPredicate([Id](const FRegimeMethodDef& M) { return M.Id == Id; });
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
	const FRegimeDef* Was = Find(C->Regimes.Current[K]);
	C->Regimes.Current[K] = Id;
	{   // 方略按城记的政体换进换出（世袭贵族制，5i）：换进时文明的方略挪到首都那份，换出时首都那份挪回文明、各城的清掉
		FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		const bool bWasCity = Was && Was->bCityMethods;
		if (Def->bCityMethods && !bWasCity && Capital)
		{
			for (FName M : C->Regimes.Methods) { const FRegimeMethodDef* MD = FindMethod(M); if (MD && MD->Kind == EMethodKind::Policy) { Capital->Methods.Add(M); } }
			C->Regimes.Methods.RemoveAll([](FName M) { const FRegimeMethodDef* MD = FindMethod(M); return MD && MD->Kind == EMethodKind::Policy; });
		}
		else if (!Def->bCityMethods && bWasCity)
		{
			if (Capital) { C->Regimes.Methods.Append(Capital->Methods); }
			TArray<FCityHandle> Mine;
			World.GetCities().GetCitiesOf(Civ, Mine);
			for (FCityHandle H : Mine) { if (FCity* City = World.GetCities().Find(H)) { City->Methods.Reset(); } }
		}
	}
	C->Regimes.Methods.RemoveAll([Def](FName Chosen)   // 换体制：旧体制专属的方略 / 教义作废，那一组空出来重选（5c 用户定 4甲，政体方略同）
	{
		const FRegimeMethodDef* Old = FindMethod(Chosen);
		return Old && Old->Kind == EMethodKind::Policy && !Old->Regime.IsNone() && Old->Regime != Def->Id;
	});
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
	World.RefreshAttributeBonuses();   // 整体效果里的四维加值（禅让制）当场生效
	return ERegimeChangeResult::Ok;
}

bool ForbidsNewCity(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetCurrent(World, Civ, ERegimeKind::Polity);
	return Polity && Polity->bNoNewCity;
}

FName GetNewCityBuilding(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FRegimeDef* Polity = GetActive(World, Civ, ERegimeKind::Polity);
	return Polity ? XWGodSpecials::ResolveBuilding(World, Civ, Polity->NewCityBuilding) : NAME_None;
}

FName GetGodPathwayOf(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = RegimeCivOf(World, Civ);
	const FGod* God = C ? World.GetGods().Find(C->PrimaryGod) : nullptr;
	return God ? God->Pathway : NAME_None;
}

const FRegimeMethodDef* GetChosenInGroup(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeMethodDef& Method)
{
	const TArray<FName>* List = MethodList(World, Civ, Method);
	for (FName Chosen : List ? *List : TArray<FName>())
	{
		const FRegimeMethodDef* Old = FindMethod(Chosen);
		if (Old && Old->Kind == Method.Kind && Old->Group == Method.Group && Old->Era == Method.Era) { return Old; }
	}
	return nullptr;
}

const FRegimeMethodDef* GetCityChosenInGroup(const FXWWorld& World, FCityHandle City, const FRegimeMethodDef& Method)
{
	const FCity* C = World.GetCities().Find(City);
	for (FName Chosen : C ? C->Methods : TArray<FName>())
	{
		const FRegimeMethodDef* Old = FindMethod(Chosen);
		if (Old && Old->Kind == Method.Kind && Old->Group == Method.Group && Old->Era == Method.Era) { return Old; }
	}
	return nullptr;
}

ERegimeMethodResult ChooseCityMethod(FXWWorld& World, FCityHandle CityHandle, FName Method)
{
	const FRegimeMethodDef* M = FindMethod(Method);
	FCity* City = World.GetCities().Find(CityHandle);
	if (!M || !City || M->Kind != EMethodKind::Policy) { return ERegimeMethodResult::Unknown; }
	const FRegimeDef* Polity = GetCurrent(World, City->Civilization, ERegimeKind::Polity);
	if (!Polity || !Polity->bCityMethods) { return ERegimeMethodResult::NoRegime; }
	if (!M->Regime.IsNone() && Polity->Id != M->Regime) { return ERegimeMethodResult::WrongRegime; }
	if (XWEra::GetEra(World) < M->Era) { return ERegimeMethodResult::EraNotReached; }
	if (const FRegimeMethodDef* Old = GetCityChosenInGroup(World, CityHandle, *M); Old && (Old == M || Old->Era >= XWEra::GetEra(World))) { return ERegimeMethodResult::Chosen; }
	City->Methods.RemoveAll([M](FName Chosen) { const FRegimeMethodDef* Old = FindMethod(Chosen); return Old && Old->Kind == M->Kind && Old->Group == M->Group && Old->Era == M->Era; });
	City->Methods.Add(Method);
	return ERegimeMethodResult::Ok;
}

ERegimeMethodResult CanChooseMethod(const FXWWorld& World, FCivilizationHandle Civ, FName Method)
{
	const FRegimeMethodDef* M = FindMethod(Method);
	const FCivilization* C = RegimeCivOf(World, Civ);
	if (!M || !C) { return ERegimeMethodResult::Unknown; }
	if (M->Kind == EMethodKind::Policy && C->Regimes.Get(ERegimeKind::Polity).IsNone()) { return ERegimeMethodResult::NoRegime; }   // 方略要先有政体
	if (M->Kind == EMethodKind::Precept && XWChurch::GetStateChurch(World, Civ) == INDEX_NONE) { return ERegimeMethodResult::NoChurch; }   // 圣训要先立了国教（5e 用户定甲）
	if (!M->Regime.IsNone() && C->Regimes.Get(ERegimeKind::Polity) != M->Regime) { return ERegimeMethodResult::WrongRegime; }
	if (!M->Pathway.IsNone() && GetGodPathwayOf(World, Civ) != M->Pathway) { return ERegimeMethodResult::WrongGod; }
	if (XWEra::GetEra(World) < M->Era) { return ERegimeMethodResult::EraNotReached; }
	if (const FRegimeMethodDef* Old = GetChosenInGroup(World, Civ, *M); Old && (Old == M || Old->Era >= XWEra::GetEra(World)))   // 选过的那条到下一个时代才能改
	{
		return ERegimeMethodResult::Chosen;
	}
	return ERegimeMethodResult::Ok;
}

ERegimeMethodResult ChooseMethod(FXWWorld& World, FCivilizationHandle Civ, FName Method)
{
	const ERegimeMethodResult Result = CanChooseMethod(World, Civ, Method);
	if (Result != ERegimeMethodResult::Ok) { return Result; }
	const FRegimeMethodDef* M = FindMethod(Method);
	FCivilization* C = World.GetEntities().FindCivilization(Civ);
	TArray<FName>* List = const_cast<TArray<FName>*>(MethodList(World, Civ, *M));   // 世袭贵族制的方略记在首都那份
	if (!List) { return ERegimeMethodResult::Unknown; }
	List->RemoveAll([M](FName Chosen)
	{
		const FRegimeMethodDef* Old = FindMethod(Chosen);
		return Old && Old->Kind == M->Kind && Old->Group == M->Group && Old->Era == M->Era;
	});
	List->Add(Method);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s chose %s %s"), *C->Name, GetMethodKindId(M->Kind), *Method.ToString());
	return Result;
}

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
	return Score;
}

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
