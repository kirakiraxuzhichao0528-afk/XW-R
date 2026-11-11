// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BuildingModifiers.h"

#include "World/BuildingTiles.h"

#include "Core/XWData.h"
#include "Entity/PersonTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/CityRegistry.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

namespace XWBuildingModifiers
{

namespace
{
	const FName BuildingSourceKind(TEXT("Building"));

	/** 楼 Id → 解析好的条目（读表检查时重建；没经过统一读表时第一次用自己建） */
	TMap<FName, TArray<FModifierEntry>>& EntryCache() { static TMap<FName, TArray<FModifierEntry>> M; return M; }
	int32& CachedCount() { static int32 N = INDEX_NONE; return N; }
	/** 写了作用在国（Civ）的效果的楼（观星之塔的 OuterGodOmenYears）：读一国时只看这几栋（开局数据检查 2026-11-12） */
	TSet<FName>& CivEntryBuildings() { static TSet<FName> S; return S; }
	/** 这几栋写的国级效果名（读一国时先看问的是不是它们，不是就不翻城，省得每次读国都扫一遍楼） */
	TSet<FName>& CivEntryEffects() { static TSet<FName> S; return S; }

	void Rebuild(TArray<FString>* OutErrors)
	{
		TMap<FName, TArray<FModifierEntry>>& Cache = EntryCache();
		Cache.Reset();
		CivEntryBuildings().Reset();
		CivEntryEffects().Reset();
		const TArray<FBuildingDef>& All = XWBuilding::GetAll();
		for (const FBuildingDef& Def : All)
		{
			TArray<FModifierEntry> Entries;
			FString Error;
			if (!Def.Effects.IsEmpty() && !XWModifiers::ParseEntries(Def.Effects, Entries, Error))
			{
				if (OutErrors) { OutErrors->Add(FString::Printf(TEXT("Buildings.csv building \"%s\" Effects: %s"), *Def.Id.ToString(), *Error)); }
				Entries.Reset();
			}
			for (const FModifierEntry& E : Entries)   // 建筑给所在城，或从这座城出发的人（3d-7），或这座城所属的国（这国任一座城有就算）：效果的作用对象要是城、人或国
			{
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (Effect && Effect->Scope == EModifierScope::Civ) { CivEntryBuildings().Add(Def.Id); CivEntryEffects().Add(E.Effect); continue; }
				if (OutErrors && Effect && Effect->Scope != EModifierScope::City && Effect->Scope != EModifierScope::Person)
				{
					OutErrors->Add(FString::Printf(TEXT("Buildings.csv building \"%s\" Effects: \"%s\" is not a city, person or civ effect"), *Def.Id.ToString(), *E.Effect.ToString()));
				}
			}
			Cache.Add(Def.Id, MoveTemp(Entries));
		}
		CachedCount() = All.Num();
	}

	const TMap<FName, TArray<FModifierEntry>>& Entries()
	{
		if (CachedCount() != XWBuilding::GetAll().Num()) { Rebuild(nullptr); }
		return EntryCache();
	}

	struct FBuildingModifierCheck
	{
		FBuildingModifierCheck() { XWData::RegisterCheck(TEXT("Buildings effects"), [](TArray<FString>& OutErrors) { Rebuild(&OutErrors); }); }
	} GBuildingModifierCheck;

	/** 读人时算哪座城（3d-7）：在城里 = 所在的城；在地图上 = 出发城（`FromCity`）；那座城要还是本国的 */
	FCityHandle CityForPerson(const FXWWorld& World, FPersonHandle Handle)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return FCityHandle(); }
		const FCityHandle City = Person->IsOnMap() ? Person->FromCity : World.GetCities().GetCityOf(Handle);
		const FCity* Found = World.GetCities().Find(City);
		return Found && Found->Civilization == Person->Civilization ? City : FCityHandle();
	}

	/** 提供方：读一座城时，这座城每栋楼的条目；读一个人时，他那座城的楼给人的条目（按区域、楼的顺序，确定性） */
	void ProvideBuildings(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Buildings");   // 性能取样（L9c 加成提速）
		if (Target.Scope == EModifierScope::Civ)   // 读一国：只看写了国级效果的那几栋，这国哪座城有就给（取 Max 的不叠加；开局数据检查 2026-11-12）
		{
			Entries();   // 确保缓存与名单建过
			if (CivEntryBuildings().Num() == 0 || !Target.Civ.IsSet()) { return; }
			bool bAsked = false;
			for (FName Effect : CivEntryEffects()) { if (Query.Wants(Effect)) { bAsked = true; break; } }
			if (!bAsked) { return; }
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Target.Civ, Cities);
			for (FCityHandle CityHandle : Cities)
			{
				TArray<FName, TInlineAllocator<24>> Ids;
				const FCity* CityData = World.GetCities().Find(CityHandle);
				if (CityData && CityData->bIsCapital) { Ids.Add(XWBuildingTiles::GetPalaceId()); }
				TArray<FDistrictHandle> Handles;
				World.GetDistricts().GetDistrictsOf(CityHandle, Handles);
				for (FDistrictHandle Handle : Handles)
				{
					if (const FDistrict* District = World.GetDistricts().Find(Handle)) { Ids.Add(District->Building); }
				}
				for (FName Id : Ids)
				{
					if (!CivEntryBuildings().Contains(Id)) { continue; }
					const FBuildingDef* Def = XWBuilding::Find(Id);
					for (const FModifierEntry& E : Entries()[Id])
					{
						if (!Query.Wants(E.Effect)) { continue; }
						const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
						if (!Effect || Effect->Scope != EModifierScope::Civ) { continue; }
						FModifierHit& Hit = Out.AddDefaulted_GetRef();
						Hit.SourceKind = BuildingSourceKind;
						Hit.SourceId = Id;
						if (Query.bNames && Def) { Hit.SourceName = Def->DisplayName; }
						Hit.Entry = E;
					}
				}
			}
			return;
		}
		const bool bPerson = Target.Scope == EModifierScope::Person;
		const FCityHandle City = bPerson ? CityForPerson(World, Target.Person) : (Target.Scope == EModifierScope::City ? Target.City : FCityHandle());
		if (!City.IsSet()) { return; }
		const EModifierScope Want = bPerson ? EModifierScope::Person : EModifierScope::City;
		// 每格只算现在这一级（升级整行换，不和低级相加）；王座给首都（2.0 落地 B5：王座不占格）
		TArray<FName, TInlineAllocator<24>> Ids;
		const FCity* CityData = World.GetCities().Find(City);
		if (CityData && CityData->bIsCapital) { Ids.Add(XWBuildingTiles::GetPalaceId()); }
		const FDistrictRegistry& Districts = World.GetDistricts();
		TArray<FDistrictHandle> Handles;
		Districts.GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			if (const FDistrict* District = Districts.Find(Handle)) { Ids.Add(District->Building); }
		}
		for (FName Id : Ids)
		{
			const TArray<FModifierEntry>* List = Entries().Find(Id);
			if (!List) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(Id);
			for (const FModifierEntry& E : *List)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (Effect && Effect->Scope != Want) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = BuildingSourceKind;
				Hit.SourceId = Id;
				if (Query.bNames && Def) { Hit.SourceName = Def->DisplayName; }
				Hit.Entry = E;
			}
		}
	}

	FXWModifierProviderRegistrar GBuildingProvider(&ProvideBuildings);
}

const TArray<FModifierEntry>& GetEntries(FName BuildingId)
{
	static const TArray<FModifierEntry> Empty;
	const TArray<FModifierEntry>* List = Entries().Find(BuildingId);
	return List ? *List : Empty;
}

float GetOwnValue(FName BuildingId, FName Effect)
{
	float Total = 0.0f;
	for (const FModifierEntry& E : GetEntries(BuildingId))
	{
		if (E.Effect == Effect && E.Conditions.Num() == 0) { Total += E.Value; }
	}
	return Total;
}

FYields GetOwnYields(FName BuildingId)
{
	FYields Out;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
	{
		Out.Values[Y] = GetOwnValue(BuildingId, FName(*(FString(TEXT("Yield.")) + GetYieldId((EYieldType)Y))));
	}
	return Out;
}

} // namespace XWBuildingModifiers
