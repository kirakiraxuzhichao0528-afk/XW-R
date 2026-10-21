// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Regime.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/AIRules.h"
#include "World/Network.h"
#include "World/XWWorld.h"

const TCHAR* GetRegimeKindId(ERegimeKind Kind)
{
	switch (Kind)
	{
	case ERegimeKind::Polity: return TEXT("Polity");
	case ERegimeKind::Faith:  return TEXT("Faith");
	default:                  return TEXT("?");
	}
}

const TCHAR* GetRegimeKindName(ERegimeKind Kind)
{
	switch (Kind)
	{
	case ERegimeKind::Polity: return XWText::Ptr(TEXT("Enum.ERegimeKind.Polity"));
	case ERegimeKind::Faith:  return XWText::Ptr(TEXT("Enum.ERegimeKind.Faith"));
	default:                  return TEXT("?");
	}
}

const TCHAR* GetLordEffectTypeId(ELordEffectType Type)
{
	switch (Type)
	{
	case ELordEffectType::None:         return TEXT("None");
	case ELordEffectType::CityYield:    return TEXT("CityYield");
	case ELordEffectType::CityIdentity: return TEXT("CityIdentity");
	default:                            return TEXT("?");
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

const TCHAR* GetRegimeSeatId(ERegimeSeat Seat)
{
	switch (Seat)
	{
	case ERegimeSeat::Monarch:  return TEXT("Monarch");
	case ERegimeSeat::Governor: return TEXT("Governor");
	case ERegimeSeat::Head:     return TEXT("Head");
	default:                    return TEXT("?");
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
	const TCHAR* RegimeMethodFile = TEXT("RegimeMethods.csv");

	/** 关系种类：组织 → 文明「隶属」（体制的组织属于哪个文明，5b） */
	const TCHAR* OrganOfKind = TEXT("OrganOf");

	/** AI 打分的权重类别（`AIRules.csv`，键「体制 Id.因素」，因素是四维或八维的英文 Id） */
	const TCHAR* LeanKind = TEXT("RegimeLean");

	TArray<FRegimeDef>& RegimeRows() { static TArray<FRegimeDef> T; return T; }
	TArray<FRegimeOfficeDef>& RegimeOfficeRows() { static TArray<FRegimeOfficeDef> T; return T; }
	TArray<FRegimeMethodDef>& RegimeMethodRows() { static TArray<FRegimeMethodDef> T; return T; }
	bool& RegimeLoaded() { static bool b = false; return b; }

	/** 「CityYield Production 1 Strength | CityIdentity 2 Strength」→ 几条加成 */
	void ParseLordEffects(const FXWCsvTable& T, int32 Row, const TCHAR* Column, TArray<FLordEffect>& Out, TArray<FString>& OutErrors)
	{
		TArray<FString> Items;
		XWData::SplitList(T.Get(Row, T.FindColumn(Column)), Items);
		for (const FString& Item : Items)
		{
			TArray<FString> Parts;
			Item.ParseIntoArrayWS(Parts);
			FLordEffect E;
			int32 Next = 0;
			if (Parts.Num() == 0 || !XWData::FindEnumByName(Parts[Next++], &GetLordEffectTypeId, E.Type) || E.Type == ELordEffectType::None)
			{
				OutErrors.Add(T.Where(Row, Column) + TEXT(" unknown effect type in \"") + Item + TEXT("\""));
				continue;
			}
			if (E.Type == ELordEffectType::CityYield && (!Parts.IsValidIndex(Next) || !XWData::FindEnumByName(Parts[Next++], &GetYieldId, E.Yield)))
			{
				OutErrors.Add(T.Where(Row, Column) + TEXT(" CityYield needs a yield Id in \"") + Item + TEXT("\""));
				continue;
			}
			if (!Parts.IsValidIndex(Next) || !Parts[Next].IsNumeric())
			{
				OutErrors.Add(T.Where(Row, Column) + TEXT(" needs a number in \"") + Item + TEXT("\""));
				continue;
			}
			E.Value = FCString::Atof(*Parts[Next++]);
			if (Parts.IsValidIndex(Next) && !XWData::FindEnumByName(Parts[Next++], &GetScalingAttributeId, E.ScaleBy))
			{
				OutErrors.Add(T.Where(Row, Column) + TEXT(" unknown attribute in \"") + Item + TEXT("\""));
				continue;
			}
			if (Parts.IsValidIndex(Next)) { OutErrors.Add(T.Where(Row, Column) + TEXT(" too many parts in \"") + Item + TEXT("\"")); continue; }
			Out.Add(E);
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
		for (FRegimeMethodDef& M : RegimeMethodRows()) { M.DisplayName = XWData::Text(TEXT("RegimeMethods"), M.Id.ToString(), TEXT("Name")); }
	}

	void RegimeLoad(TArray<FString>& OutErrors)
	{
		TArray<FRegimeDef> Defs;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Era"), TEXT("Line"), TEXT("Entry"), TEXT("Organization"),
				TEXT("Succession"), TEXT("MonarchEffects"), TEXT("GovernorEffects") };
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
				ParseLordEffects(T, Row, TEXT("MonarchEffects"), D.MonarchEffects, OutErrors);
				ParseLordEffects(T, Row, TEXT("GovernorEffects"), D.GovernorEffects, OutErrors);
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
			static const TArray<FString> Required = { TEXT("Regime"), TEXT("Seat"), TEXT("Tier"), TEXT("Office") };
			FXWCsvTable T;
			XWData::LoadCsv(RegimeOfficeFile, Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const int32 Before = OutErrors.Num();
				FRegimeOfficeDef O;
				O.Regime = FName(*T.Get(Row, T.FindColumn(TEXT("Regime"))));
				XWData::ParseEnumCell(T, Row, TEXT("Seat"), &GetRegimeSeatId, O.Seat, OutErrors);
				XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier")), O.Tier, OutErrors);
				O.Office = FName(*T.Get(Row, T.FindColumn(TEXT("Office"))));
				if (!HasRegime(O.Regime)) { OutErrors.Add(T.Where(Row, TEXT("Regime")) + TEXT(" not in ") + RegimeFile); }
				if (O.Office.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Office")) + TEXT(" is empty")); }
				if (OutErrors.Num() == Before) { OfficeRows.Add(MoveTemp(O)); }
			}
		}

		TArray<FRegimeMethodDef> MethodRows;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Era"), TEXT("Group"), TEXT("Regime"), TEXT("AIWeight") };
			FXWCsvTable T;
			XWData::LoadCsv(RegimeMethodFile, Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const int32 Before = OutErrors.Num();
				FRegimeMethodDef M;
				M.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))));
				XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetRegimeKindId, M.Kind, OutErrors);
				XWData::ParseEnumCell(T, Row, TEXT("Era"), &GetEraId, M.Era, OutErrors);
				M.Group = FName(*T.Get(Row, T.FindColumn(TEXT("Group"))));
				const FString Regime = T.Get(Row, T.FindColumn(TEXT("Regime")));
				M.Regime = Regime.IsEmpty() ? NAME_None : FName(*Regime);
				XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("AIWeight")), M.AIWeight, OutErrors);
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

	// 星位图的跨表校验与「远古之后的没有节点就按时代开放」（临时 3d-6，星位图重做时删）
	bool RegimeExistsForProgress(FName Id) { return Find(Id) != nullptr; }
	bool RegimeIsLater(FName Id) { const FRegimeDef* D = Find(Id); return D && D->Era > EEra::Ancient; }
	FXWUnlockTargetRegistrar GRegimeUnlockTarget(EUnlockType::Regime, &RegimeExistsForProgress);
	FXWLaterTierRegistrar GRegimeLaterTier(EUnlockType::Regime, &RegimeIsLater);

	const FCivilization* RegimeCivOf(const FXWWorld& World, FCivilizationHandle Civ) { return World.GetEntities().FindCivilization(Civ); }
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

const FRegimeOfficeDef* FindOffice(FName Regime, ERegimeSeat Seat, int32 Tier)
{
	RegimeEnsure();
	return RegimeOfficeRows().FindByPredicate([Regime, Seat, Tier](const FRegimeOfficeDef& O) { return O.Regime == Regime && O.Seat == Seat && O.Tier == Tier; });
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
	return C && XWEra::GetEra(World) >= Def.Era && XWProgress::IsUnlocked(EUnlockType::Regime, Def.Id, C->Progress, World.GetTrees());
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
	C->Regimes.Current[K] = Id;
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
	return ERegimeChangeResult::Ok;
}

bool CanChooseMethod(const FXWWorld& World, FCivilizationHandle Civ, FName Method)
{
	const FRegimeMethodDef* M = FindMethod(Method);
	const FCivilization* C = RegimeCivOf(World, Civ);
	if (!M || !C || C->Regimes.Methods.Contains(Method) || XWEra::GetEra(World) < M->Era) { return false; }
	if (!M->Regime.IsNone() && C->Regimes.Get(M->Kind) != M->Regime) { return false; }
	for (FName Chosen : C->Regimes.Methods)   // 同组选过的那条要是更早时代的才能改
	{
		const FRegimeMethodDef* Old = FindMethod(Chosen);
		if (Old && Old->Kind == M->Kind && Old->Group == M->Group && Old->Era == M->Era && Old->Era >= XWEra::GetEra(World)) { return false; }
	}
	return true;
}

bool ChooseMethod(FXWWorld& World, FCivilizationHandle Civ, FName Method)
{
	if (!CanChooseMethod(World, Civ, Method)) { return false; }
	const FRegimeMethodDef* M = FindMethod(Method);
	FCivilization* C = World.GetEntities().FindCivilization(Civ);
	C->Regimes.Methods.RemoveAll([M](FName Chosen)
	{
		const FRegimeMethodDef* Old = FindMethod(Chosen);
		return Old && Old->Kind == M->Kind && Old->Group == M->Group && Old->Era == M->Era;
	});
	C->Regimes.Methods.Add(Method);
	return true;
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
	if (!bPlayer)   // 方略与教义：空着的组按 AIWeight 填（保留：5c / 5d 填内容后才有可选的）
	{
		for (const FRegimeMethodDef& M : GetMethods())
		{
			if (!CanChooseMethod(World, Civ, M.Id)) { continue; }
			const bool bBetter = GetMethods().ContainsByPredicate([&](const FRegimeMethodDef& X)
			{
				return X.Id != M.Id && X.Kind == M.Kind && X.Era == M.Era && X.Group == M.Group && X.AIWeight > M.AIWeight && CanChooseMethod(World, Civ, X.Id);
			});
			const FCivilization* Now = RegimeCivOf(World, Civ);
			const bool bGroupTaken = Now->Regimes.Methods.ContainsByPredicate([&M](FName Chosen)
			{
				const FRegimeMethodDef* Old = FindMethod(Chosen);
				return Old && Old->Kind == M.Kind && Old->Group == M.Group && Old->Era == M.Era;
			});
			if (!bBetter && !bGroupTaken) { ChooseMethod(World, Civ, M.Id); }
		}
	}
	return Changed;
}

} // namespace XWRegime
