// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Placement.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"

namespace XWPlacement
{

bool Parse(const FString& Text, FPlacementGroups& Out, FString& OutError, const TArray<FString>& ExtraKinds)
{
	static const TArray<FString> Plain = { TEXT("NearCenter"), TEXT("River"), TEXT("Lake"), TEXT("Sea"), TEXT("High"), TEXT("Low"), TEXT("Wet") };
	static const TArray<FString> Named = { TEXT("NearBuilding"), TEXT("NearResource"), TEXT("NearImprovement"), TEXT("WithinFeature") };
	TArray<FString> Groups;
	Text.ParseIntoArray(Groups, TEXT(";"));
	for (const FString& G : Groups)
	{
		TArray<FString> Alts;
		G.ParseIntoArray(Alts, TEXT("|"));
		TArray<FPlacementCond>& Group = Out.AddDefaulted_GetRef();
		for (FString A : Alts)
		{
			A.TrimStartAndEndInline();
			if (A.IsEmpty()) { continue; }
			FString Kind = A, Arg;
			A.Split(TEXT(":"), &Kind, &Arg);
			FPlacementCond P;
			P.Kind = FName(*Kind);
			if (Kind == TEXT("MinCenter") || Kind == TEXT("MaxCenter"))
			{
				if (!Arg.IsNumeric()) { OutError = A + TEXT(": write a number of tiles"); return false; }
				P.Number = FCString::Atoi(*Arg);
			}
			else if (Named.Contains(Kind))
			{
				TArray<FString> Names;
				Arg.ParseIntoArray(Names, TEXT("+"));
				for (const FString& N : Names) { P.Names.Add(FName(*N.TrimStartAndEnd())); }
				if (P.Names.Num() == 0) { OutError = A + TEXT(": name the building line / resource / improvement / feature"); return false; }
			}
			else if (!Plain.Contains(Kind) && !ExtraKinds.Contains(Kind)) { OutError = A + TEXT(": unknown placement condition"); return false; }
			Group.Add(P);
		}
		if (Group.Num() == 0) { Out.Pop(); }
	}
	return true;
}

bool Check(const FXWWorld& World, const FPlacementGroups& Groups, int32 Tile, TFunctionRef<bool(const FPlacementCond& Cond, bool& bResult)> Extra)
{
	if (Groups.Num() == 0) { return true; }
	const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
	const FTile& Here = World.GetMap().GetTile(Tile);
	const int32 HereTier = World.GetMap().GetTerrace(Tile).Tier;
	TArray<int32> Around;
	World.GetGrid().GetNeighbors(Tile, Around);
	Around.RemoveAll([](int32 T) { return T == INDEX_NONE; });
	auto AnyAround = [&Around](auto&& Pred) { return Around.ContainsByPredicate(Pred); };
	auto TerrainIs = [&World](int32 T, ETerrainType A, ETerrainType B) { const ETerrainType X = World.GetMap().GetTile(T).Terrain; return X == A || X == B; };

	auto Test = [&](const FPlacementCond& P) -> bool
	{
		bool bExtra = false;
		if (Extra(P, bExtra)) { return bExtra; }
		const FName K = P.Kind;
		if (K == TEXT("MinCenter") || K == TEXT("MaxCenter"))
		{
			if (!City) { return false; }
			const int32 D = World.GetGrid().GetDistance(Tile, City->CenterTile);
			return K == TEXT("MinCenter") ? D >= P.Number : D <= P.Number;
		}
		if (K == TEXT("NearCenter")) { return City && Around.Contains(City->CenterTile); }
		if (K == TEXT("NearBuilding"))   // 挨着这几条楼线之一（2.0 落地 B5：原 NearDistrict）
		{
			return AnyAround([&](int32 T)
			{
				const FDistrict* Di = World.GetDistricts().Find(World.GetDistricts().GetDistrictAt(T));
				return Di && P.Names.Contains(Di->GetLine());
			});
		}
		if (K == TEXT("WithinFeature"))   // 几格内有这种地貌（火山瞭望塔；半径读 District.WithinFeatureRadius）
		{
			TArray<int32> Near;
			World.GetGrid().GetSpiral(Tile, FMath::Max(1, World.DistrictParams.WithinFeatureRadius), Near);
			return Near.ContainsByPredicate([&](int32 T) { return World.GetGrid().IsValidIndex(T) && P.Names.Contains(FName(GetFeatureId(World.GetMap().GetTile(T).Feature))); });
		}
		if (K == TEXT("NearResource"))
		{
			return AnyAround([&](int32 T)
			{
				const FResourceId R = World.GetMap().GetTile(T).Resource;
				return R.IsValid() && P.Names.ContainsByPredicate([R](FName N) { return XWResources::FindId(N) == R; });
			});
		}
		if (K == TEXT("NearImprovement"))
		{
			return AnyAround([&](int32 T)
			{
				const FImprovementId Imp = World.GetMap().GetTile(T).GetWorkingImprovement();
				return Imp.IsValid() && P.Names.ContainsByPredicate([Imp](FName N) { return XWImprovements::IsKind(Imp, N); });
			});
		}
		if (K == TEXT("River")) { return Here.RiverEdges != 0; }
		if (K == TEXT("Lake")) { return AnyAround([&](int32 T) { return TerrainIs(T, ETerrainType::Lake, ETerrainType::Lake); }); }
		if (K == TEXT("Sea")) { return AnyAround([&](int32 T) { return TerrainIs(T, ETerrainType::Coast, ETerrainType::Ocean); }); }
		if (K == TEXT("High") || K == TEXT("Low"))   // 高低差（台地层）：只比陆地邻格
		{
			bool bLower = false, bHigher = false;
			for (int32 T : Around)
			{
				const int32 Tier = World.GetMap().GetTerrace(T).Tier;
				if (Tier < 0) { continue; }
				bLower |= Tier < HereTier;
				bHigher |= Tier > HereTier;
			}
			return K == TEXT("High") ? (bLower && !bHigher) : (bHigher && !bLower);
		}
		if (K == TEXT("Wet"))
		{
			if (Here.Feature == EFeatureType::Marsh || Here.Feature == EFeatureType::Rainforest || Here.Feature == EFeatureType::Floodplains) { return true; }
			return Here.Elevation == EElevationType::Flat
				&& (Here.RiverEdges != 0 || AnyAround([&](int32 T) { return World.GetMap().GetTile(T).IsWater(); }));
		}
		return false;
	};

	for (const TArray<FPlacementCond>& Group : Groups)
	{
		if (!Group.ContainsByPredicate(Test)) { return false; }
	}
	return true;
}

bool Check(const FXWWorld& World, const FPlacementGroups& Groups, int32 Tile)
{
	return Check(World, Groups, Tile, [](const FPlacementCond&, bool&) { return false; });
}

} // namespace XWPlacement
