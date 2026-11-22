// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Ultimates.h"
#include "World/GodKingdom.h"
#include "World/Holdings.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Entity/PersonTypes.h"
#include "World/BuildingTiles.h"
#include "World/Chronicle.h"
#include "World/CityDefense.h"
#include "World/Exploration.h"
#include "World/Governor.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"
#include "World/Network.h"
#include "World/Relations.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/Sequence.h"
#include "World/WorldVision.h"
#include "Core/XWLog.h"

const TCHAR* GetUltimateResultId(EUltimateResult Result)
{
	switch (Result)
	{
	case EUltimateResult::Ok:          return TEXT("Ok");
	case EUltimateResult::NotQuasiGod: return TEXT("NotQuasiGod");
	case EUltimateResult::NoUltimate:  return TEXT("NoUltimate");
	case EUltimateResult::Sealed:      return TEXT("Sealed");
	case EUltimateResult::NoDivinity:  return TEXT("NoDivinity");
	case EUltimateResult::BadTile:     return TEXT("BadTile");
	case EUltimateResult::BadTarget:   return TEXT("BadTarget");
	default:                           return TEXT("Unknown");
	}
}

namespace
{
	TArray<FUltimateDef>& Storage() { static TArray<FUltimateDef> S; return S; }
	bool& Loaded() { static bool b = false; return b; }

	const TArray<FName>& KnownOps()
	{
		static const TArray<FName> Ops = { TEXT("People:Sleep"), TEXT("People:Madden"), TEXT("People:Freeze"), TEXT("People:Burn"), TEXT("People:Serpent"), TEXT("People:Drown"),
			TEXT("City:Orphan"), TEXT("City:Burn"), TEXT("City:Destroy"), TEXT("Terrain:Ocean"), TEXT("Terrain:Snow"), TEXT("Terrain:Grassland"), TEXT("Feature:VolcanicSoil"),
			TEXT("Move:Region"), TEXT("Divinity:Restore"), TEXT("Divinity:Drain") };
		return Ops;
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Path"), TEXT("Radius"), TEXT("Cost"), TEXT("Ops"), TEXT("Grievance"), TEXT("Mythic") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Ultimates.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FUltimateDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FUltimateDef D;
			D.Id = FName(*T.Get(Row, C(TEXT("Id"))));
			D.Path = FName(*T.Get(Row, C(TEXT("Path"))));
			XWData::ParseIntOrZero(T, Row, C(TEXT("Radius")), D.Radius, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Cost")), D.Cost, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Grievance")), D.Grievance, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Mythic")), D.bMythic, OutErrors);
			TArray<FString> Parts;
			T.Get(Row, C(TEXT("Ops"))).ParseIntoArray(Parts, TEXT("|"));
			for (FString& Op : Parts)
			{
				Op.TrimStartAndEndInline();
				if (!KnownOps().Contains(FName(*Op))) { OutErrors.Add(T.Where(Row, TEXT("Ops")) + TEXT(" unknown op ") + Op); continue; }
				D.Ops.Add(FName(*Op));
			}
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Path.IsNone() || D.Radius < 0 || D.Cost < 0.0f || Out.ContainsByPredicate([&D](const FUltimateDef& X) { return X.Path == D.Path; }))
			{
				OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" needs Id and Path (one per pathway), Radius / Cost >= 0"));
				continue;
			}
			Out.Add(MoveTemp(D));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Ultimates"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const FUltimateParams& P() { return XWParams::Get<FUltimateParams>(); }
	FRandomStream& Rng(FXWWorld& World) { return World.GetRandom(EXWRandom::OuterGods); }

	/** 范围：半径以内的格（带子不算）、城心在里面的城、站在里面的人与这些城的市民（放的人自己、怪物不算） */
	struct FArea
	{
		TArray<int32> Tiles;
		TArray<FCityHandle> Cities;
		TArray<FPersonHandle> People;
	};

	void Gather(const FXWWorld& World, FPersonHandle Caster, int32 Tile, int32 Radius, FArea& Out)
	{
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Tile, Radius, Disk);
		for (int32 T : Disk) { if (World.GetGrid().IsValidIndex(T) && !World.GetMap().IsArenaTile(T)) { Out.Tiles.Add(T); } }
		const TSet<int32> InArea(Out.Tiles);
		World.GetCities().ForEachCity([&](FCityHandle H, const FCity& C) { if (InArea.Contains(C.CenterTile)) { Out.Cities.Add(H); } });
		TSet<FPersonHandle> Seen;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& X)
		{
			if (H == Caster || X.IsMonster() || !X.IsOnMap() || !InArea.Contains(X.TileIndex)) { return; }
			Out.People.Add(H);
			Seen.Add(H);
		});
		for (FCityHandle C : Out.Cities)
		{
			const FCity* City = World.GetCities().Find(C);
			if (!City) { continue; }
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* X = World.GetEntities().FindPerson(H);
				if (H != Caster && X && !X->IsMonster() && !Seen.Contains(H)) { Out.People.Add(H); Seen.Add(H); }
			}
		}
	}

	void ClearImprovement(FXWWorld& World, int32 T) { World.GetMapMutable().SetImprovement(T, FImprovementId()); }

	void Orphan(FXWWorld& World, FCityHandle H)
	{
		FCity* City = World.GetCities().Find(H);
		if (!City || !City->Civilization.IsSet()) { return; }
		const FCivilizationHandle From = City->Civilization;
		const bool bWasCapital = City->bIsCapital;
		XWGovernor::SetGovernor(World, H, FPersonHandle(), TEXT("Ultimate"));
		City = World.GetCities().Find(H);
		City->Civilization = FCivilizationHandle();
		City->bUnclaimed = City->Citizens.Num() == 0;   // 人都睡去了就是空城
		City->bIsCapital = false;
		XWVision::RefreshKnowledge(World, From);
		if (bWasCapital) { XWCityDefense::PickCapital(World, From); }
	}

	void BurnCity(FXWWorld& World, FCityHandle H)
	{
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(H, Ds);
		for (FDistrictHandle D : Ds)
		{
			const FDistrict* X = World.GetDistricts().Find(D);
			if (X && X->Building != XWBuildingTiles::GetPalaceId()) { World.GetDistricts().RemoveDistrict(D); }
		}
	}

	void Apply(FXWWorld& World, FPersonHandle Caster, FName Op, const FArea& A)
	{
		const FPerson* CasterP = World.GetEntities().FindPerson(Caster);
		const FCivilizationHandle CasterCiv = CasterP ? CasterP->Civilization : FCivilizationHandle();
		const FString Cause = Op.ToString();
		auto Alive = [&World](FPersonHandle H) { return World.GetEntities().FindPerson(H) != nullptr; };
		if (Op == TEXT("People:Sleep") || Op == TEXT("People:Freeze") || Op == TEXT("People:Burn"))
		{
			for (FPersonHandle H : A.People) { if (Alive(H)) { World.KillPerson(H, Caster, FName(*Cause)); } }
		}
		else if (Op == TEXT("People:Madden"))
		{
			for (FPersonHandle H : A.People)
			{
				if (!Alive(H)) { continue; }
				if (Rng(World).FRand() * 100.0f < P().MaddenDeathPct) { World.KillPerson(H, FPersonHandle(), FName(*Cause)); continue; }   // 自相残杀
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), 100.0f, TEXT("Ultimate"));
			}
		}
		else if (Op == TEXT("People:Serpent"))
		{
			for (FPersonHandle H : A.People)
			{
				const FPerson* X = World.GetEntities().FindPerson(H);
				if (!X) { continue; }
				const int32 At = X->IsOnMap() ? X->TileIndex : INDEX_NONE;
				World.KillPerson(H, Caster, FName(*Cause));   // 人算死、理性回树（用户 11-08 照甲）
				if (At != INDEX_NONE) { XWMonsters::Spawn(World, TEXT("Monster.Serpentfolk"), At); }
			}
		}
		else if (Op == TEXT("People:Drown"))
		{
			for (FPersonHandle H : A.People)
			{
				const FPerson* X = World.GetEntities().FindPerson(H);
				if (!X || !X->IsOnMap() || !World.GetMap().GetTile(X->TileIndex).IsWater()) { continue; }
				if (XWMovement::GetMovementParamsFor(World, H).bFlying) { continue; }   // 能下水的逃走（会飞的）
				World.KillPerson(H, Caster, FName(*Cause));
			}
		}
		else if (Op == TEXT("City:Orphan")) { for (FCityHandle C : A.Cities) { Orphan(World, C); } }
		else if (Op == TEXT("City:Burn")) { for (FCityHandle C : A.Cities) { BurnCity(World, C); } }
		else if (Op == TEXT("City:Destroy")) { for (FCityHandle C : A.Cities) { if (World.GetCities().Find(C)) { XWCityDefense::Raze(World, C, true); } } }
		else if (Op == TEXT("Terrain:Ocean") || Op == TEXT("Terrain:Snow") || Op == TEXT("Terrain:Grassland"))
		{
			const ETerrainType To = Op == TEXT("Terrain:Ocean") ? ETerrainType::Ocean : Op == TEXT("Terrain:Snow") ? ETerrainType::Snow : ETerrainType::Grassland;
			for (int32 T : A.Tiles)
			{
				if (To != ETerrainType::Ocean && World.GetMap().GetTile(T).IsWater()) { continue; }   // 雪原、沃土只改陆地
				World.GetMapMutable().SetTerrain(T, To);
				if (To == ETerrainType::Ocean) { World.GetMapMutable().SetFeature(T, EFeatureType::None); }
				ClearImprovement(World, T);
			}
		}
		else if (Op == TEXT("Feature:VolcanicSoil"))
		{
			for (int32 T : A.Tiles)
			{
				if (World.GetMap().GetTile(T).IsWater()) { continue; }
				World.GetMapMutable().SetFeature(T, EFeatureType::VolcanicSoil);
				ClearImprovement(World, T);
			}
		}
		else if (Op == TEXT("Divinity:Restore") || Op == TEXT("Divinity:Drain"))
		{
			const bool bRestore = Op == TEXT("Divinity:Restore");
			for (FPersonHandle H : A.People)
			{
				FPerson* X = World.GetEntities().FindPerson(H);
				if (!X || (X->Civilization == CasterCiv) != bRestore || XWGodKingdom::IsKingdomGod(World, H)) { continue; }   // 对准神无效（神国，用户 11-11）
				X->BoundReason = bRestore ? FMath::Max(X->BoundReason, X->DivinityCap) : 0.0f;
			}
		}
	}

	/** 万门归一（B9-6b，用户 11-10 定乙：对调）：以 A、B 为中心、半径 R 的两片地两两对调——格（地形、地貌、资源、改良、神迹、河）、
	 *  城（城心、领土、做工、楼格）、站着的人、探索点、巢穴、在地上的神都跟着各自那片走；跨出边界的河两边都截断；
	 *  没跟着走的城失去这一片里的格，跟着走的城留在原地的格放掉 */
	bool SwapRegions(FXWWorld& World, int32 A, int32 B, int32 R)
	{
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> SA, SB;
		Grid.GetSpiral(A, R, SA);
		Grid.GetSpiral(B, R, SB);
		TMap<int32, int32> Moves;
		for (int32 I = 0; I < SA.Num(); ++I) { Moves.Add(SA[I], SB[I]); Moves.Add(SB[I], SA[I]); }
		// 格
		TMap<int32, FTile> Snapshot;
		for (const TPair<int32, int32>& M : Moves) { Snapshot.Add(M.Key, World.GetMap().GetTile(M.Key)); }
		for (const TPair<int32, int32>& M : Moves) { World.GetMapMutable().CopyTileFrom(M.Value, Snapshot[M.Key]); }
		for (const TPair<int32, int32>& M : Moves)   // 跨出边界的河截断（两边都清）
		{
			for (int32 D = 0; D < (int32)EHexDirection::Num; ++D)
			{
				const int32 N = Grid.GetNeighbor(M.Key, (EHexDirection)D);
				if (N == INDEX_NONE || Moves.Contains(N)) { continue; }
				const EHexDirection Back = (EHexDirection)((D + 3) % 6);
				if (World.GetMap().HasRiverOnEdge(M.Key, (EHexDirection)D) || World.GetMap().HasRiverOnEdge(N, Back)) { World.GetMapMutable().SetRiverOnEdge(M.Key, (EHexDirection)D, false); }
			}
		}
		// 城：城心在这两片里的城跟着走
		TSet<FCityHandle> Moved;
		World.GetCities().ForEachCity([&Moved, &Moves](FCityHandle H, const FCity& C) { if (Moves.Contains(C.CenterTile)) { Moved.Add(H); } });
		World.GetCities().SwapTerritory(Moves, Moved);
		World.GetDistricts().SwapTiles(Moves, Moved);   // 楼格：跟着城走的照映射换，没跟着城的拆掉
		// 站着的人：先都抬起来再放下（两边互换，避免占格打架）
		TArray<TPair<FPersonHandle, int32>> People;
		World.GetEntities().ForEachPerson([&People, &Moves](FPersonHandle H, const FPerson& X) { if (X.IsOnMap()) { if (const int32* To = Moves.Find(X.TileIndex)) { People.Emplace(H, *To); } } });
		for (const TPair<FPersonHandle, int32>& P : People) { FPerson* X = World.GetEntities().FindPerson(P.Key); World.GetOccupancyMutable().OnPersonMoved(P.Key, X->TileIndex, INDEX_NONE); }
		for (const TPair<FPersonHandle, int32>& P : People)
		{
			FPerson* X = World.GetEntities().FindPerson(P.Key);
			X->TileIndex = P.Value;
			X->MoveGoal = INDEX_NONE;
			World.GetOccupancyMutable().OnPersonMoved(P.Key, INDEX_NONE, P.Value);
		}
		// 探索点、神迹实例、巢穴、在地上的神
		for (FExploreSite& Site : World.Exploration.Sites) { if (const int32* To = Moves.Find(Site.Tile)) { Site.Tile = *To; } }
		for (FLandmarkInstance& L : World.GetGenResultMutable().Landmarks) { for (int32& T : L.Tiles) { if (const int32* To = Moves.Find(T)) { T = *To; } } }
		for (FMonsterNest& N : World.MonsterNests) { if (const int32* To = Moves.Find(N.Tile)) { N.Tile = *To; } }
		World.GetGods().ForEachGodMutable([&Moves](FGodHandle, FGod& G) { if (const int32* To = Moves.Find(G.EarthTile)) { G.EarthTile = *To; } });
		// 换完核一遍：一格只属于一座城、城心不在水上
		int32 Bad = 0;
		World.GetCities().ForEachCity([&](FCityHandle H, const FCity& C)
		{
			if (C.CenterTile != INDEX_NONE && World.GetMap().GetTile(C.CenterTile).IsWater()) { ++Bad; UE_LOG(LogXWCore, Warning, TEXT("[XW.Ultimates] AllDoors: city %s center on water"), *C.Name); }
			for (int32 T : C.OwnedTiles) { if (World.GetCities().GetTileOwner(T) != H) { ++Bad; } }
		});
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle C : Civs) { XWVision::RefreshKnowledge(World, C); }
		UE_LOG(LogXWCore, Log, TEXT("[XW.Ultimates] AllDoors swapped %d tiles, %d cities, %d people, %d problems"), Moves.Num(), Moved.Num(), People.Num(), Bad);
		return Bad == 0;
	}

	/** 亡国关头：本国只剩首都，首都 `BesiegeRadius` 格内站着开战国的人 */
	bool IsLastStand(const FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		if (Cities.Num() != 1) { return false; }
		const FCity* Cap = World.GetCities().Find(Cities[0]);
		if (!Cap || Cap->CenterTile == INDEX_NONE) { return false; }
		bool bEnemy = false;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& X)
		{
			if (!bEnemy && X.IsOnMap() && X.Civilization.IsSet() && X.Civilization != Civ && XWRelations::IsAtWar(World.GetEntities(), Civ, X.Civilization)
				&& World.GetGrid().GetDistance(X.TileIndex, Cap->CenterTile) <= P().BesiegeRadius) { bEnemy = true; }
		});
		return bEnemy;
	}

	/** 目标：开战国里离放的人最近的城的城心（同距按句柄）；没有返回 INDEX_NONE */
	int32 PickEnemyCity(const FXWWorld& World, FPersonHandle Caster, int32 From)
	{
		const FPerson* Me = World.GetEntities().FindPerson(Caster);
		if (!Me || !Me->Civilization.IsSet() || From == INDEX_NONE) { return INDEX_NONE; }
		int32 Best = INDEX_NONE, BestD = MAX_int32;
		World.GetCities().ForEachCity([&](FCityHandle, const FCity& C)
		{
			if (!C.Civilization.IsSet() || C.Civilization == Me->Civilization || C.CenterTile == INDEX_NONE || !XWRelations::IsAtWar(World.GetEntities(), Me->Civilization, C.Civilization)) { return; }
			const int32 D = World.GetGrid().GetDistance(From, C.CenterTile);
			if (D < BestD) { BestD = D; Best = C.CenterTile; }
		});
		return Best;
	}

	/** 放的人现在在哪一格（在城里取城心） */
	int32 WhereIs(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* X = World.GetEntities().FindPerson(H);
		if (!X) { return INDEX_NONE; }
		if (X->IsOnMap()) { return X->TileIndex; }
		const FCity* C = World.GetCities().Find(World.GetCities().GetCityOf(H));
		return C ? C->CenterTile : INDEX_NONE;
	}
}

namespace XWUltimates
{

const TArray<FUltimateDef>& GetAll()
{
	if (!Loaded()) { TArray<FString> Errors; Load(Errors); XWData::LogErrors(TEXT("Ultimates"), Errors); }
	return Storage();
}

const FUltimateDef* FindForPath(FName Path)
{
	for (const FUltimateDef& D : GetAll()) { if (D.Path == Path) { return &D; } }
	return nullptr;
}

EUltimateResult CheckReady(const FXWWorld& World, FPersonHandle Caster)
{
	const FPerson* X = World.GetEntities().FindPerson(Caster);
	if (!X || X->Rank != ESequenceRank::QuasiGod) { return EUltimateResult::NotQuasiGod; }
	const FUltimateDef* D = FindForPath(XWSequence::GetPathwayOf(World, Caster));
	if (!D) { return EUltimateResult::NoUltimate; }
	if (X->bProtagonist && X->bSkillsSealed) { return EUltimateResult::Sealed; }
	if (!X->Civilization.IsSet() || XWHoldings::Get(World, FHolder::Treasury(X->Civilization), EYieldType::Divinity) < D->Cost) { return EUltimateResult::NoDivinity; }
	return EUltimateResult::Ok;
}

bool PreviewSwap(const FXWWorld& World, FPersonHandle Caster, int32 TileA, int32 TileB, FSwapPreview& Out)
{
	Out = FSwapPreview();
	const FPerson* X = World.GetEntities().FindPerson(Caster);
	const FUltimateDef* D = X ? FindForPath(XWSequence::GetPathwayOf(World, Caster)) : nullptr;
	if (!D || !World.GetGrid().IsValidIndex(TileA) || !World.GetGrid().IsValidIndex(TileB)) { return false; }
	auto Fill = [&World, D](int32 Center, FSwapSide& S)
	{
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Center, D->Radius, Disk);
		TSet<int32> In(Disk);
		for (int32 T : Disk)
		{
			if (!World.GetGrid().IsValidIndex(T)) { continue; }
			if (World.GetMap().GetTile(T).IsWater()) { ++S.Sea; } else { ++S.Land; }
		}
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P) { if (P.IsOnMap() && In.Contains(P.TileIndex)) { ++S.People; } });
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle C, const FCivilization&)
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(C, Cities);
			for (FCityHandle H : Cities) { const FCity* City = World.GetCities().Find(H); if (City && In.Contains(City->CenterTile)) { S.Cities.Add(H); } }
		});
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		for (FGodHandle G : Gods) { const FGod* God = World.GetGods().Find(G); if (God && God->Presence == EGodPresence::Earth && In.Contains(God->EarthTile)) { S.Gods.Add(G); } }
	};
	Fill(TileA, Out.A);
	Fill(TileB, Out.B);
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle C : Civs) { if (C != X->Civilization) { ++Out.GrievanceCivs; } }
	Out.Grievance = D->Grievance;
	Out.DivinityBefore = X->Civilization.IsSet() ? XWHoldings::Get(World, FHolder::Treasury(X->Civilization), EYieldType::Divinity) : 0.0f;
	Out.DivinityAfter = Out.DivinityBefore - D->Cost;
	Out.bMythic = D->bMythic;
	return true;
}

EUltimateResult Check(const FXWWorld& World, FPersonHandle Caster, int32 Tile, int32 Target)
{
	const FPerson* X = World.GetEntities().FindPerson(Caster);
	if (!X || X->Rank != ESequenceRank::QuasiGod) { return EUltimateResult::NotQuasiGod; }
	const FUltimateDef* D = FindForPath(XWSequence::GetPathwayOf(World, Caster));
	if (!D) { return EUltimateResult::NoUltimate; }
	if (X->bProtagonist && X->bSkillsSealed) { return EUltimateResult::Sealed; }
	if (!World.GetGrid().IsValidIndex(Tile) || World.GetMap().IsArenaTile(Tile)) { return EUltimateResult::BadTile; }
	if (D->Ops.Contains(FName(TEXT("Move:Region"))))   // 万门归一：两片都要整（不出地图、不进带子），彼此不重叠；另一片可以在海上
	{
		auto Whole = [&World, D](int32 C)
		{
			TArray<int32> Disk;
			World.GetGrid().GetSpiral(C, D->Radius, Disk);
			return Disk.Num() == 1 + 3 * D->Radius * (D->Radius + 1) && !Disk.ContainsByPredicate([&World](int32 T) { return !World.GetGrid().IsValidIndex(T) || World.GetMap().IsArenaTile(T); });
		};
		if (!Whole(Tile)) { return EUltimateResult::BadTile; }
		if (!World.GetGrid().IsValidIndex(Target) || !Whole(Target) || World.GetGrid().GetDistance(Tile, Target) <= 2 * D->Radius) { return EUltimateResult::BadTarget; }
	}
	if (!X->Civilization.IsSet() || XWHoldings::Get(World, FHolder::Treasury(X->Civilization), EYieldType::Divinity) < D->Cost) { return EUltimateResult::NoDivinity; }   // 花本国国库（用户 11-11；原来扣身上的神性上限）
	return EUltimateResult::Ok;
}

namespace { XWUltimates::FCastListener& CastListener() { static XWUltimates::FCastListener L = nullptr; return L; } }

void SetCastListener(FCastListener Listener) { CastListener() = Listener; }

EUltimateResult Cast(FXWWorld& World, FPersonHandle Caster, int32 Tile, int32 Target)
{
	const EUltimateResult R = Check(World, Caster, Tile, Target);
	if (R != EUltimateResult::Ok) { return R; }
	const FUltimateDef& D = *FindForPath(XWSequence::GetPathwayOf(World, Caster));
	FPerson* X = World.GetEntities().FindPerson(Caster);
	XWHoldings::Spend(World, FHolder::Treasury(X->Civilization), EYieldType::Divinity, D.Cost, TEXT("Ultimate"));   // 花本国国库（用户 11-11；原来扣身上的神性上限）
	XWGodKingdom::SyncOne(World, Caster);   // 神国：神性跟着少
	X = World.GetEntities().FindPerson(Caster);
	if (CastListener()) { CastListener()(World, Caster); X = World.GetEntities().FindPerson(Caster); }   // 神谕「万门归一」（内容审核第 3 批）
	if (D.bMythic) { X->bMythicFormActive = true; World.Ultimates.Mythic.AddUnique(Caster); }
	const FCivilizationHandle Civ = X->Civilization;
	const FString Name = X->Name;
	FArea A;
	Gather(World, Caster, Tile, D.Radius, A);
	for (FName Op : D.Ops)
	{
		if (Op == TEXT("Move:Region")) { SwapRegions(World, Tile, Target, D.Radius); continue; }   // 万门归一（用户 11-10 定乙：对调）
		Apply(World, Caster, Op, A);
	}
	if (Civ.IsSet() && D.Grievance > 0.0f)   // 全世界每一国对这一国记一笔大怨（世界不认识玩家）
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle C : Civs) { if (C != Civ) { XWRelations::AddOpinion(World, C, Civ, EOpinionSource::Ultimate, -D.Grievance); } }
	}
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::UltimateCast;
	Entry.Person = Caster;
	Entry.Civ = Civ;
	Entry.SubjectName = Name;
	Entry.OtherName = XWText::Str(*FString::Printf(TEXT("Ultimates.%s.Name"), *D.Id.ToString()));
	Entry.Tile = Tile;
	Entry.Count = A.People.Num();
	XWChronicle::Note(World, MoveTemp(Entry));
	UE_LOG(LogXWCore, Log, TEXT("[XW.Ultimates] Turn %d: %s casts %s at tile %d (%d people, %d cities)"), World.GetCurrentTurn(), *Name, *D.Id.ToString(), Tile, A.People.Num(), A.Cities.Num());
	return EUltimateResult::Ok;
}

void TickYear(FXWWorld& World)
{
	for (FPersonHandle H : World.Ultimates.Mythic) { if (FPerson* X = World.GetEntities().FindPerson(H)) { X->bMythicFormActive = false; } }   // 放的那一年过去了
	World.Ultimates.Mythic.Reset();
	// 别国的准神（B9-8，世界构造「谁会用」）：每位每年判一次；谨慎的只在亡国关头对围城的敌人用，有野心或心境失控的主动对开战的国用；主角归玩家
	TArray<FPersonHandle> Quasi;
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& X)
	{
		if (X.Rank == ESequenceRank::QuasiGod && !X.bProtagonist && X.Civilization.IsSet() && !World.IsPlayerControlled(X.Civilization)) { Quasi.Add(H); }
	});
	for (FPersonHandle H : Quasi)
	{
		const FPerson* X = World.GetEntities().FindPerson(H);
		if (!X) { continue; }
		const int32 From = WhereIs(World, H);
		auto Mood = [&World, H](const TCHAR* Kind) { return XWNetwork::Get(World, FNetNode::Of(H), Kind, FNetNode::MakeSelf()); };
		const bool bFrenzy = Mood(TEXT("Despair")) >= P().FrenzyMoodLine || Mood(TEXT("Terror")) >= P().FrenzyMoodLine || Mood(TEXT("Anger")) >= P().FrenzyMoodLine;   // 心境疯乱（同规则兜底的劣势失控线）
		const bool bBold = XWPersonality::GetTendencyScore(X->Personality, ETendency::Ambition) >= P().AmbitionLine || bFrenzy;   // 读性格模块，不调规则兜底（层级）
		if (!bBold && !IsLastStand(World, X->Civilization)) { continue; }
		const int32 Target = PickEnemyCity(World, H, From);
		if (Target == INDEX_NONE || Check(World, H, Target) != EUltimateResult::Ok) { continue; }
		Cast(World, H, Target);
	}
}

} // namespace XWUltimates
