// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/GodDistricts.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

namespace XWGodDistricts
{

namespace
{
	const TCHAR* File = TEXT("GodDistricts.csv");

	TArray<FGodDistrictDef>& Storage() { static TArray<FGodDistrictDef> Rows; return Rows; }
	bool& Loaded() { static bool b = false; return b; }

	/** 读 `GodDistricts.csv`：一位神一行（神的专属区域，2026-11-01） */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Pathway"), TEXT("Replaces"), TEXT("CostPct"), TEXT("Effects") };
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		TArray<FGodDistrictDef> Out;
		TSet<FName> Ids, Pathways;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FGodDistrictDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" is empty or duplicated")); }
			if (D.Pathway.IsNone() || Pathways.Contains(D.Pathway)) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" is empty or has a second district")); }
			XWData::ParseEnumCell(T, Row, TEXT("Replaces"), &GetDistrictTypeId, D.Replaces, OutErrors);
			if (D.Replaces == EDistrictType::CityCenter) { OutErrors.Add(T.Where(Row, TEXT("Replaces")) + TEXT(" cannot be the city center")); }
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("CostPct")), D.CostPct, OutErrors);
			FString Error;
			const FString Effects = T.Get(Row, T.FindColumn(TEXT("Effects"))).TrimStartAndEnd();
			if (!Effects.IsEmpty() && !XWModifiers::ParseEntries(Effects, D.Entries, Error)) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" ") + Error); }
			// 城、人的条目交给效果骨架；格的（`KillGaze`）与只按区域结算的（`VenomAura` 这类）由神的特色读 `GetOwnValue`
			XWData::ParseYieldsCell(T, Row, T.FindColumn(TEXT("SpecialistYields")), D.SpecialistYields, OutErrors);
			D.DisplayName = XWData::Text(TEXT("GodDistricts"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			Ids.Add(D.Id);
			Pathways.Add(D.Pathway);
			Out.Add(MoveTemp(D));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("GodDistricts"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	FXWTextRefreshRegistrar GText([]() { for (FGodDistrictDef& D : Storage()) { D.DisplayName = XWData::Text(TEXT("GodDistricts"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填

	/** 跨表：途径要是途径表里的 */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("God districts"), [](TArray<FString>& OutErrors)
			{
				for (const FGodDistrictDef& D : GetAll())
				{
					if (!XWPantheonContent::FindPathway(D.Pathway))
					{
						OutErrors.Add(FString::Printf(TEXT("GodDistricts.csv district \"%s\" Pathway \"%s\" is not a pathway"), *D.Id.ToString(), *D.Pathway.ToString()));
					}
				}
			});
		}
	} GCheck;

	/** 读人时算哪座城：在城里 = 所在的城；在地图上 = 出发城；那座城要还是本国的（同楼） */
	FCityHandle CityForPerson(const FXWWorld& World, FPersonHandle Handle)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return FCityHandle(); }
		const FCityHandle City = Person->IsOnMap() ? Person->FromCity : World.GetCities().GetCityOf(Handle);
		const FCity* Found = World.GetCities().Find(City);
		return Found && Found->Civilization == Person->Civilization ? City : FCityHandle();
	}

	/** 提供方：读一座城时，这座城的专属区域给城的条目；读一个人时，他那座城的专属区域给人的条目（按区域顺序，确定性） */
	void Provide(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: God districts");
		if (Storage().Num() == 0) { return; }
		const bool bPerson = Target.Scope == EModifierScope::Person;
		const FCityHandle City = bPerson ? CityForPerson(World, Target.Person) : (Target.Scope == EModifierScope::City ? Target.City : FCityHandle());
		if (!City.IsSet()) { return; }
		static const FName SourceKind(TEXT("GodDistrict"));
		const EModifierScope Want = bPerson ? EModifierScope::Person : EModifierScope::City;
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			const FGodDistrictDef* Def = District ? FindFor(*District) : nullptr;
			if (!Def) { continue; }
			for (const FModifierEntry& E : Def->Entries)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (Effect && Effect->Scope != Want) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = SourceKind;
				Hit.SourceId = Def->Id;
				if (Query.bNames) { Hit.SourceName = Def->DisplayName; }
				Hit.Entry = E;
			}
		}
	}

	FXWModifierProviderRegistrar GProvider(&Provide);
}

const TArray<FGodDistrictDef>& GetAll()
{
	if (!Loaded())   // 没经过统一读表（测试）时第一次用自己读
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("GodDistricts"), Errors);
	}
	return Storage();
}

const FGodDistrictDef* FindByPathway(FName Pathway)
{
	if (Pathway.IsNone()) { return nullptr; }
	return GetAll().FindByPredicate([Pathway](const FGodDistrictDef& D) { return D.Pathway == Pathway; });
}

const FGodDistrictDef* FindFor(const FDistrict& District)
{
	const FGodDistrictDef* Def = FindByPathway(District.Pathway);
	return Def && Def->Replaces == District.Type ? Def : nullptr;
}

float GetOwnValue(const FDistrict& District, FName Effect)
{
	const FGodDistrictDef* Def = FindFor(District);
	if (!Def) { return 0.0f; }
	float Total = 0.0f;
	for (const FModifierEntry& E : Def->Entries)
	{
		if (E.Effect == Effect && E.Conditions.Num() == 0) { Total += E.Value; }
	}
	return Total;
}

} // namespace XWGodDistricts
