// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BuildingModifiers.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "World/XWWorld.h"

namespace XWBuildingModifiers
{

namespace
{
	const FName BuildingSourceKind(TEXT("Building"));

	/** 楼 Id → 解析好的条目（读表检查时重建；没经过统一读表时第一次用自己建） */
	TMap<FName, TArray<FModifierEntry>>& EntryCache() { static TMap<FName, TArray<FModifierEntry>> M; return M; }
	int32& CachedCount() { static int32 N = INDEX_NONE; return N; }

	void Rebuild(TArray<FString>* OutErrors)
	{
		TMap<FName, TArray<FModifierEntry>>& Cache = EntryCache();
		Cache.Reset();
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
			for (const FModifierEntry& E : Entries)   // 建筑现在只给所在城：效果的作用对象要是城
			{
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (OutErrors && Effect && Effect->Scope != EModifierScope::City)
				{
					OutErrors->Add(FString::Printf(TEXT("Buildings.csv building \"%s\" Effects: \"%s\" is not a city effect"), *Def.Id.ToString(), *E.Effect.ToString()));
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

	/** 提供方：读一座城时，这座城每栋楼的条目（按区域、楼的顺序，确定性） */
	void ProvideBuildings(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		if (Target.Scope != EModifierScope::City || !Target.City.IsSet()) { return; }
		const FDistrictRegistry& Districts = World.GetDistricts();
		TArray<FDistrictHandle> Handles;
		Districts.GetDistrictsOf(Target.City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = Districts.Find(Handle);
			if (!District) { continue; }
			for (const FDistrictBuilding& Building : District->Buildings)
			{
				const TArray<FModifierEntry>* List = Entries().Find(Building.Id);
				if (!List) { continue; }
				const FBuildingDef* Def = XWBuilding::Find(Building.Id);
				for (const FModifierEntry& E : *List)
				{
					FModifierHit& Hit = Out.AddDefaulted_GetRef();
					Hit.SourceKind = BuildingSourceKind;
					Hit.SourceId = Building.Id;
					Hit.SourceName = Def ? Def->DisplayName : FString();
					Hit.Entry = E;
				}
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
