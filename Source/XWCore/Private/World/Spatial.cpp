// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Spatial.h"
#include "Core/XWDiag.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "Movement/MovementRules.h"
#include "World/Modifiers.h"
#include "World/TileTypes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"

const TCHAR* GetSpatialDistanceId(ESpatialDistance Kind)
{
	switch (Kind)
	{
	case ESpatialDistance::Hex:      return TEXT("Hex");
	case ESpatialDistance::Cliff:    return TEXT("Cliff");
	case ESpatialDistance::Walk:     return TEXT("Walk");
	case ESpatialDistance::Adjacent: return TEXT("Adjacent");
	default:                         return TEXT("Unknown");
	}
}

const TCHAR* GetSpatialFalloffId(ESpatialFalloff Falloff)
{
	switch (Falloff)
	{
	case ESpatialFalloff::None:        return TEXT("None");
	case ESpatialFalloff::Linear:      return TEXT("Linear");
	case ESpatialFalloff::Inverse:     return TEXT("Inverse");
	case ESpatialFalloff::Exponential: return TEXT("Exponential");
	default:                           return TEXT("Unknown");
	}
}

namespace XWSpatial
{

namespace
{
	// ------------------------------------------------------------------
	// 范围目录 `Ranges.csv`
	// ------------------------------------------------------------------

	TArray<FRangeDef>& RangeRows() { static TArray<FRangeDef> Rows; return Rows; }
	bool& RangesLoaded() { static bool b = false; return b; }

	void LoadRanges(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Distance"), TEXT("Radius"), TEXT("Falloff"), TEXT("FalloffParam") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Ranges.csv"), Required, T, OutErrors);
		TArray<FRangeDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FRangeDef D;
			const FString Id = T.Get(Row, T.FindColumn(TEXT("Id"))).TrimStartAndEnd();
			if (Id.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id")); continue; }
			D.Id = FName(*Id);
			if (Out.ContainsByPredicate([&D](const FRangeDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id: ") + Id); continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Distance"), &GetSpatialDistanceId, D.Distance, OutErrors)) { continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Falloff"), &GetSpatialFalloffId, D.Falloff, OutErrors)) { continue; }
			if (!XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Radius")), D.Radius, OutErrors)) { continue; }
			const FString Param = T.Get(Row, T.FindColumn(TEXT("FalloffParam"))).TrimStartAndEnd();
			if (!Param.IsEmpty() && !XWData::ParseFloat(T, Row, T.FindColumn(TEXT("FalloffParam")), D.FalloffParam, OutErrors)) { continue; }
			if (D.Radius < 0) { OutErrors.Add(T.Where(Row, TEXT("Radius")) + TEXT(" must be >= 0")); continue; }
			if (D.Distance == ESpatialDistance::Adjacent && D.Radius > 1) { OutErrors.Add(T.Where(Row, TEXT("Radius")) + TEXT(" Adjacent ranges take radius 0 or 1")); continue; }
			Out.Add(D);
		}
		RangeRows() = MoveTemp(Out);
		RangesLoaded() = true;
	}

	FXWDataTableRegistrar GRangeTable(TEXT("Ranges"), [](TArray<FString>& OutErrors) { LoadRanges(OutErrors); });

	// ------------------------------------------------------------------
	// 高度层
	// ------------------------------------------------------------------

	int32 SpatialTier(const FXWWorld& World, int32 Tile) { return World.GetMap().GetTerrace(Tile).Tier; }

	/** 两格高度层差 ≥ 2 = 断崖 */
	bool SpatialIsCliff(const FXWWorld& World, int32 A, int32 B) { return FMath::Abs(SpatialTier(World, A) - SpatialTier(World, B)) >= 2; }

	/** 断崖距离 = 格距 + （层差 ≥ 2 时）层差 − 1 */
	int32 SpatialCliffDistance(const FXWWorld& World, int32 A, int32 B)
	{
		const int32 Diff = FMath::Abs(SpatialTier(World, A) - SpatialTier(World, B));
		return World.GetGrid().GetDistance(A, B) + (Diff >= 2 ? Diff - 1 : 0);
	}

	/** 步行：从 Center 限步洪水填充（每一步按真实地图寻路的规矩能不能走），Out[格] = 步数 */
	void SpatialWalkFlood(const FXWWorld& World, int32 Center, int32 MaxSteps, TMap<int32, int32>& Out, int32 StopAt = INDEX_NONE)
	{
		const FWorldMap& Map = World.GetMap();
		const FHexGrid& Grid = World.GetGrid();
		Out.Add(Center, 0);
		TArray<int32> Frontier = { Center };
		for (int32 Step = 1; Step <= MaxSteps && Frontier.Num() > 0; ++Step)
		{
			TArray<int32> Next;
			for (int32 From : Frontier)
			{
				for (int32 D = 0; D < (int32)EHexDirection::Num; ++D)
				{
					const int32 To = Grid.GetNeighbor(From, (EHexDirection)D);
					if (To == INDEX_NONE || Out.Contains(To)) { continue; }
					if (XWMovement::GetMapStepCost(Map, From, To, (EHexDirection)D, World.MovementParams) < 0.0f) { continue; }
					Out.Add(To, Step);
					Next.Add(To);
					if (To == StopAt) { return; }
				}
			}
			Next.Sort();   // 与遍历顺序无关
			Frontier = MoveTemp(Next);
		}
	}

	void SortHits(TArray<FSpatialTileHit>& Out)
	{
		Out.Sort([](const FSpatialTileHit& A, const FSpatialTileHit& B) { return A.Distance != B.Distance ? A.Distance < B.Distance : A.Tile < B.Tile; });
	}

	// ------------------------------------------------------------------
	// 给效果骨架的两种条件（借 Unciv：<within [n] tiles of a [tileFilter]>、<with [a] to [b] neighboring [tileFilter] tiles>）
	// ------------------------------------------------------------------

	/** Within:<范围 Id>/<格筛选>：在读的那一格（读城 = 市中心、读人 = 他站的格）的这个范围里，有没有一格符合 */
	bool SpatialCondWithin(const FXWWorld& World, const FModifierTarget& Subject, FName Name)
	{
		FString RangeId, Filter;
		if (!Name.ToString().Split(TEXT("/"), &RangeId, &Filter)) { return false; }
		TArray<FSpatialTileHit> Hits;
		if (!GetTilesInRange(World, FName(*RangeId), Subject.Tile, Hits)) { return false; }
		for (const FSpatialTileHit& H : Hits) { if (MatchesTileFilter(World, H.Tile, Filter)) { return true; } }
		return false;
	}

	bool SpatialCheckWithin(FName Name)
	{
		FString RangeId, Filter;
		return Name.ToString().Split(TEXT("/"), &RangeId, &Filter) && FindRange(FName(*RangeId)) && IsKnownTileFilter(Filter);
	}

	/** NeighborCount:<格筛选>/<最少>-<最多>：相邻（隔断崖不算）里符合的格数在这个区间 */
	bool SpatialParseCount(const FString& Text, FString& Filter, int32& Min, int32& Max)
	{
		FString Span, A, B;
		if (!Text.Split(TEXT("/"), &Filter, &Span) || !Span.Split(TEXT("-"), &A, &B) || !A.IsNumeric() || !B.IsNumeric()) { return false; }
		Min = FCString::Atoi(*A);
		Max = FCString::Atoi(*B);
		return Min <= Max;
	}

	bool SpatialCondNeighborCount(const FXWWorld& World, const FModifierTarget& Subject, FName Name)
	{
		FString Filter;
		int32 Min = 0, Max = 0;
		if (!SpatialParseCount(Name.ToString(), Filter, Min, Max) || Subject.Tile == INDEX_NONE) { return false; }
		TArray<FSpatialTileHit> Hits;
		GetTilesWithin(World, Subject.Tile, 1, ESpatialDistance::Adjacent, Hits);
		int32 Count = 0;
		for (const FSpatialTileHit& H : Hits) { if (H.Distance == 1 && MatchesTileFilter(World, H.Tile, Filter)) { ++Count; } }
		return Count >= Min && Count <= Max;
	}

	bool SpatialCheckNeighborCount(FName Name)
	{
		FString Filter;
		int32 Min = 0, Max = 0;
		return SpatialParseCount(Name.ToString(), Filter, Min, Max) && IsKnownTileFilter(Filter);
	}

	FXWModifierConditionRegistrar GSpatialWithin(TEXT("Within"), &SpatialCondWithin, ModifierRangeBit(EModifierScope::Tile), true, &SpatialCheckWithin);
	FXWModifierConditionRegistrar GSpatialNeighbors(TEXT("NeighborCount"), &SpatialCondNeighborCount, ModifierRangeBit(EModifierScope::Tile), true, &SpatialCheckNeighborCount);
}

const TArray<FRangeDef>& GetRanges()
{
	if (!RangesLoaded())   // 没经过统一读表（测试）时第一次用自己读
	{
		TArray<FString> Errors;
		LoadRanges(Errors);
		XWData::LogErrors(TEXT("Ranges"), Errors);
	}
	return RangeRows();
}

const FRangeDef* FindRange(FName Id)
{
	return GetRanges().FindByPredicate([Id](const FRangeDef& D) { return D.Id == Id; });
}

int32 GetDistance(const FXWWorld& World, int32 From, int32 To, ESpatialDistance Kind, int32 MaxSteps)
{
	if (From == INDEX_NONE || To == INDEX_NONE) { return INDEX_NONE; }
	if (From == To) { return 0; }
	const FHexGrid& Grid = World.GetGrid();
	switch (Kind)
	{
	case ESpatialDistance::Hex: return Grid.GetDistance(From, To);
	case ESpatialDistance::Cliff: return SpatialCliffDistance(World, From, To);
	case ESpatialDistance::Adjacent: return Grid.GetDistance(From, To) == 1 && !SpatialIsCliff(World, From, To) ? 1 : INDEX_NONE;
	case ESpatialDistance::Walk:
	{
		TMap<int32, int32> Steps;
		SpatialWalkFlood(World, From, MaxSteps, Steps, To);
		const int32* S = Steps.Find(To);
		return S ? *S : INDEX_NONE;
	}
	default: return INDEX_NONE;
	}
}

void GetTilesWithin(const FXWWorld& World, int32 Center, int32 Radius, ESpatialDistance Kind, TArray<FSpatialTileHit>& Out)
{
	XW_DIAG_SCOPE("Spatial::GetTilesWithin");   // 长跑的分阶段计时（L8c1-3）
	Out.Reset();
	if (Center == INDEX_NONE || Radius < 0) { return; }
	const FHexGrid& Grid = World.GetGrid();
	switch (Kind)
	{
	case ESpatialDistance::Hex:
	case ESpatialDistance::Cliff:
	{
		TArray<int32> Spiral;
		Grid.GetSpiral(Center, Radius, Spiral);   // 断崖只会让距离变大，格距半径够用
		for (int32 T : Spiral)
		{
			const int32 D = Kind == ESpatialDistance::Hex ? Grid.GetDistance(Center, T) : SpatialCliffDistance(World, Center, T);
			if (D <= Radius) { Out.Add({ T, D }); }
		}
		break;
	}
	case ESpatialDistance::Adjacent:
	{
		Out.Add({ Center, 0 });
		if (Radius >= 1)
		{
			TArray<int32> Ns;
			Grid.GetNeighbors(Center, Ns);
			for (int32 T : Ns) { if (!SpatialIsCliff(World, Center, T)) { Out.Add({ T, 1 }); } }
		}
		break;
	}
	case ESpatialDistance::Walk:
	{
		TMap<int32, int32> Steps;
		SpatialWalkFlood(World, Center, Radius, Steps);
		for (const TPair<int32, int32>& P : Steps) { Out.Add({ P.Key, P.Value }); }
		break;
	}
	default:
		break;
	}
	SortHits(Out);
}

void GetPeopleWithin(const FXWWorld& World, int32 Center, int32 Radius, ESpatialDistance Kind, TArray<FSpatialPersonHit>& Out, TFunctionRef<bool(FPersonHandle)> Filter)
{
	XW_DIAG_SCOPE("Spatial::GetPeopleWithin");   // 长跑的分阶段计时（L8c1-3）
	Out.Reset();
	TArray<FSpatialTileHit> Tiles;
	GetTilesWithin(World, Center, Radius, Kind, Tiles);
	TMap<int32, int32> DistOf;
	for (const FSpatialTileHit& H : Tiles) { DistOf.Add(H.Tile, H.Distance); }
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle P : People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(P);
		const int32* D = Person && Person->IsOnMap() ? DistOf.Find(Person->TileIndex) : nullptr;
		if (D && Filter(P)) { Out.Add({ P, *D }); }
	}
	Out.StableSort([](const FSpatialPersonHit& A, const FSpatialPersonHit& B) { return A.Distance < B.Distance; });
}

void GetCitiesWithin(const FXWWorld& World, int32 Center, int32 Radius, ESpatialDistance Kind, TArray<FSpatialCityHit>& Out, TFunctionRef<bool(FCityHandle)> Filter)
{
	Out.Reset();
	TArray<FSpatialTileHit> Tiles;
	GetTilesWithin(World, Center, Radius, Kind, Tiles);
	for (const FSpatialTileHit& H : Tiles)   // 已按距离、格号排好
	{
		const FCityHandle C = World.GetCities().GetTileOwner(H.Tile);
		const FCity* City = World.GetCities().Find(C);
		if (City && City->CenterTile == H.Tile && Filter(C)) { Out.Add({ C, H.Distance }); }
	}
}

bool GetTilesInRange(const FXWWorld& World, FName RangeId, int32 Center, TArray<FSpatialTileHit>& Out)
{
	Out.Reset();
	const FRangeDef* R = FindRange(RangeId);
	if (!R) { return false; }
	GetTilesWithin(World, Center, R->Radius, R->Distance, Out);
	return true;
}

float Falloff(ESpatialFalloff Kind, int32 Distance, int32 Radius, float Param)
{
	if (Distance < 0 || Distance > Radius) { return 0.0f; }
	switch (Kind)
	{
	case ESpatialFalloff::None:        return 1.0f;
	case ESpatialFalloff::Linear:      return 1.0f - (float)Distance / (float)(Radius + 1);
	case ESpatialFalloff::Inverse:     return Distance <= 0 ? 1.0f : 1.0f / (float)Distance;
	case ESpatialFalloff::Exponential: return FMath::Pow(Param, (float)Distance);
	default:                           return 0.0f;
	}
}

float Falloff(const FRangeDef& Range, int32 Distance)
{
	return Falloff(Range.Falloff, Distance, Range.Radius, Range.FalloffParam);
}

float SumInfluence(const FXWWorld& World, FName RangeId, int32 Center, const TArray<FSpatialSource>& Sources)
{
	const FRangeDef* R = FindRange(RangeId);
	if (!R) { return 0.0f; }
	float Sum = 0.0f;
	for (const FSpatialSource& S : Sources)
	{
		const int32 D = GetDistance(World, Center, S.Tile, R->Distance, R->Radius);
		if (D != INDEX_NONE && D <= R->Radius) { Sum += S.Value * Falloff(*R, D); }
	}
	return Sum;
}

bool IsKnownTileFilter(const FString& Filter)
{
	if (Filter == TEXT("City") || Filter == TEXT("Capital") || Filter == TEXT("Water") || Filter == TEXT("Landmark")) { return true; }
	FString Kind, Name;
	if (!Filter.Split(TEXT("."), &Kind, &Name)) { return false; }
	if (Kind == TEXT("Terrain")) { ETerrainType T; return XWData::FindEnumByName(Name, &GetTerrainId, T); }
	if (Kind == TEXT("Feature")) { EFeatureType F; return XWData::FindEnumByName(Name, &GetFeatureId, F); }
	if (Kind == TEXT("District")) { EDistrictType D; return XWData::FindEnumByName(Name, &GetDistrictTypeId, D); }
	return false;
}

bool MatchesTileFilter(const FXWWorld& World, int32 Tile, const FString& Filter)
{
	if (Tile == INDEX_NONE) { return false; }
	const FTile& T = World.GetMap().GetTile(Tile);
	const FCityHandle Owner = World.GetCities().GetTileOwner(Tile);
	const FCity* City = World.GetCities().Find(Owner);
	if (Filter == TEXT("City")) { return City && City->CenterTile == Tile; }
	if (Filter == TEXT("Capital")) { return City && City->CenterTile == Tile && World.GetCities().GetCapitalOf(City->Civilization) == Owner; }
	if (Filter == TEXT("Water")) { return T.IsWater(); }
	if (Filter == TEXT("Landmark")) { return T.Landmark.IsValid(); }   // 神迹（方略 · 循着神迹朝圣，5h）
	FString Kind, Name;
	if (!Filter.Split(TEXT("."), &Kind, &Name)) { return false; }
	if (Kind == TEXT("Terrain")) { return Name == GetTerrainId(T.Terrain); }
	if (Kind == TEXT("Feature")) { return Name == GetFeatureId(T.Feature); }
	if (Kind == TEXT("District"))
	{
		const FDistrict* D = World.GetDistricts().Find(World.GetDistricts().GetDistrictAt(Tile));
		return D && Name == GetDistrictTypeId(D->Type);
	}
	return false;
}

} // namespace XWSpatial
