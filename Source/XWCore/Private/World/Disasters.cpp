// Copyright Epic Games, Inc. All Rights Reserved.

// 灾害：洪水、旱灾、火山、地震、火灾（火山、地震、火灾与小大两档规则见 Disasters.h；瘟疫、闭城 删）

#include "World/Disasters.h"
#include "World/ImprovementTypes.h"
#include "Core/XWDiag.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Authority.h"
#include "World/Chronicle.h"
#include "World/Holdings.h"
#include "World/Improving.h"
#include "World/Modifiers.h"
#include "World/Revenue.h"
#include "World/YieldTypes.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "Entity/PersonTypes.h"
#include "World/Network.h"
#include "Entity/DistrictRegistry.h"
#include "Core/XWLog.h"

const TCHAR* GetDisasterKindId(EDisasterKind Kind)
{
	switch (Kind)
	{
	case EDisasterKind::Flood:   return TEXT("Flood");
	case EDisasterKind::Drought: return TEXT("Drought");
	case EDisasterKind::Volcano: return TEXT("Volcano");
	case EDisasterKind::Quake:   return TEXT("Quake");
	case EDisasterKind::Fire:    return TEXT("Fire");
	default:                     return TEXT("?");
	}
}

namespace XWDisasters
{
namespace
{
	const FDisasterParams& Params() { return XWParams::Get<FDisasterParams>(); }
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }
	const FName SourceKind(TEXT("Disaster"));

	// --- 灾害表 -------------------------------------------------------------------

	TArray<FDisasterDef>& Defs() { static TArray<FDisasterDef> List; return List; }
	bool& DefsLoaded() { static bool b = false; return b; }

	void LoadDefs(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Chance"), TEXT("MinPopulation"), TEXT("MinTurns"), TEXT("MaxTurns"), TEXT("Omen"), TEXT("MajorOmen") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Disasters.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FDisasterDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FDisasterDef D;
			XWData::ParseEnumCell(T, Row, TEXT("Id"), &GetDisasterKindId, D.Kind, OutErrors);
			if (Out.ContainsByPredicate([&D](const FDisasterDef& X) { return X.Kind == D.Kind; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate")); }
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Chance")), D.Chance, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("MinPopulation")), D.MinPopulation, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("MinTurns")), D.MinTurns, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("MaxTurns")), D.MaxTurns, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Omen")), D.Omen, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("MajorOmen")), D.MajorOmen, OutErrors);
			if (D.MaxTurns < D.MinTurns) { OutErrors.Add(T.Where(Row, TEXT("MaxTurns")) + TEXT(" below MinTurns")); }
			if (OutErrors.Num() == Before) { Out.Add(D); }
		}
		for (int32 K = 0; K < static_cast<int32>(EDisasterKind::Num); ++K)
		{
			if (!Out.ContainsByPredicate([K](const FDisasterDef& X) { return static_cast<int32>(X.Kind) == K; })) { OutErrors.Add(FString(TEXT("Disasters.csv: missing row ")) + GetDisasterKindId(static_cast<EDisasterKind>(K))); }
		}
		Defs() = MoveTemp(Out);
		DefsLoaded() = true;
	}

	FXWDataTableRegistrar GDisasterTable(TEXT("Disasters"), [](TArray<FString>& OutErrors) { LoadDefs(OutErrors); });

	FString KindName(EDisasterKind Kind) { return XWData::Text(TEXT("Disasters"), GetDisasterKindId(Kind), TEXT("Name")); }

	// --- 城与格 -------------------------------------------------------------------

	FCityDisaster& StateOf(FXWWorld& World, FCityHandle City) { return World.Disasters.Cities.FindOrAdd(City); }

	bool IsFloodTile(const FTile& T) { return !T.IsWater() && (T.IsAdjacentToRiver() || T.Feature == EFeatureType::Floodplains); }

	/** 会起火的格：陆地上的树林、雨林、草原 */
	bool IsFlammable(const FTile& T)
	{
		return !T.IsWater() && T.Elevation != EElevationType::Mountains
			&& (T.Feature == EFeatureType::Forest || T.Feature == EFeatureType::Rainforest || (T.Terrain == ETerrainType::Grassland && T.Feature == EFeatureType::None));
	}

	/** 减灾的改良最多护几格（水渠 2）：找护着的改良时只看这么远 */
	constexpr int32 MaxGuardRadius = 3;

	/** 有人耕、食物 ≥ 1 的陆地格（旱灾减它）；Only 不空时只数在里面的（沃土、焦土）；Guard 不空时跳过被这种减灾护着的格（水渠） */
	int32 CountWorked(const FXWWorld& World, const FCity& City, const TArray<int32>* Only, bool bNeedFood, FName Guard = NAME_None)
	{
		const FYieldTable& Table = FYieldTable::GetPlaceholder();
		int32 N = 0;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments)
		{
			if (!World.GetGrid().IsValidIndex(W.Value)) { continue; }
			const FTile& T = World.GetMap().GetTile(W.Value);
			if (T.IsWater() || (Only && !Only->Contains(W.Value))) { continue; }
			if (bNeedFood && Table.ComputeTileYields(World.GetMap(), W.Value).Get(EYieldType::Food) < 1.0f) { continue; }
			if (!Guard.IsNone() && XWDisasters::IsGuarded(World, W.Value, Guard)) { continue; }
			++N;
		}
		return N;
	}

	/** 有人耕、有起作用的矿场的格（地震后矿藏露出） */
	int32 CountWorkedMines(const FXWWorld& World, const FCity& City)
	{
		int32 N = 0;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments)
		{
			if (!World.GetGrid().IsValidIndex(W.Value)) { continue; }
			const FImprovementId Id = World.GetMap().GetTile(W.Value).GetWorkingImprovement();
			if (Id.IsValid() && XWImprovements::IsKind(Id, TEXT("Mine"))) { ++N; }
		}
		return N;
	}

	/** 一掷（场景可以固定成 `DebugDisasterRoll`） */
	float Draw(FXWWorld& World) { return World.DebugDisasterRoll >= 0.0f ? World.DebugDisasterRoll : World.GetRandom(EXWRandom::Disaster).FRand(); }
	bool Roll(FXWWorld& World, float Chance) { return Chance > 0.0f && Draw(World) < Chance; }

	/** 小大两档（约五分之一是大的）：场景固定了掷值时按 `DebugDisasterMajor` 定，不然另掷一次 */
	bool RollMajor(FXWWorld& World)
	{
		if (World.DebugDisasterRoll >= 0.0f) { return World.DebugDisasterMajor == 1; }
		return World.GetRandom(EXWRandom::Disaster).FRand() < XWParams::Get<FDisasterParams>().MajorChance;
	}

	/** 这座城这种灾害的损失倍率（`DisasterDamagePct.<种类>`：各神的地形特色减半） */
	float HarmOf(const FXWWorld& World, FCityHandle City, EDisasterKind Kind)
	{
		const FName Effect(*(FString(TEXT("DisasterDamagePct.")) + GetDisasterKindId(Kind)));
		return FMath::Max(0.0f, XWModifiers::Apply(World, FModifierTarget::OfCity(City), Effect, 1.0f));
	}

	/** 城的百分数效果折成倍率（死的人 × (1 + %)，测震塔、火山瞭望塔 −50） */
	float PctFactor(const FXWWorld& World, FCityHandle City, const TCHAR* Effect)
	{
		return FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCity(City), Effect).Percent / 100.0f);
	}

	// --- 受灾以后 -------------------------------------------------------------------

	/** 凶兆：本国一座城受灾，王名分降（大的降得多）；同一年同一种只算一次 */
	void Omen(FXWWorld& World, FCivilizationHandle Civ, EDisasterKind Kind, bool bMajor)
	{
		const FDisasterDef* Def = FindDef(Kind);
		if (!Civ.IsSet() || !Def) { return; }
		const int32 Year = World.GetCurrentTurn() / TurnsPerYear(World);
		int32& Last = World.Disasters.Omens.FindOrAdd(Civ).Year[static_cast<int32>(Kind)];
		if (Last == Year) { return; }
		Last = Year;
		XWAuthority::AddLegitimacy(World, Civ, -(bMajor ? Def->MajorOmen : Def->Omen), TEXT("Disaster"));
	}

	void Struck(FXWWorld& World, FCityHandle City, EDisasterKind Kind, float Relief, bool bMajor)
	{
		const FCity* C = World.GetCities().Find(City);
		if (!C) { return; }
		Omen(World, C->Civilization, Kind, bMajor);
		FChronicleEntry Entry;   // 奏章听这一条递报灾、请示、异象
		Entry.Kind = EChronicleKind::Disaster;
		Entry.City = City;
		Entry.Civ = C->Civilization;
		Entry.Count = static_cast<int32>(Kind);   // 0 洪水 · 1 旱灾 · 2 火山 · 3 地震 · 4 火灾（文字表按它分句；奏章听它）
		Entry.Id = bMajor ? FName(TEXT("Major")) : NAME_None;   // 大的
		Entry.Amount = Relief;
		Entry.Tile = C->CenterTile;
		XWChronicle::Note(World, MoveTemp(Entry));
		UE_LOG(LogXWCore, Log, TEXT("[XW.Disasters] Disaster %s%s struck %s, relief %.1f"), bMajor ? TEXT("(major) ") : TEXT(""), GetDisasterKindId(Kind), *C->Name, Relief);
		XWDiag::Count(TEXT("Disaster"), FName(GetDisasterKindId(Kind)), C->Civilization.Index);   // 长跑的覆盖表
	}

	/**
	 * 死凡人（只死凡人）：城里的凡人（不是王）按市民序从后往前死 N 个，死因 Disaster；
	 * 同城活着的人恐惧 + `TerrorPerDeath` × 死的人数。返回死了几个
	 */
	int32 KillMortals(FXWWorld& World, FCityHandle CityHandle, int32 N)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || N <= 0) { return 0; }
		const FPersonHandle King = XWGovernor::GetMonarch(World, City->Civilization);
		TArray<FPersonHandle> Victims;
		for (int32 I = City->Citizens.Num() - 1; I >= 0 && Victims.Num() < N; --I)
		{
			const FPersonHandle H = City->Citizens[I];
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && P->Rank == ESequenceRank::Mortal && H != King && !P->bProtagonist) { Victims.Add(H); }
		}
		for (FPersonHandle H : Victims) { World.KillPerson(H, FPersonHandle(), TEXT("Disaster")); }
		if (Victims.Num() > 0)
		{
			if (const FCity* After = World.GetCities().Find(CityHandle))
			{
				const TArray<FPersonHandle> Left = After->Citizens;
				for (FPersonHandle H : Left) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), Params().TerrorPerDeath * Victims.Num(), TEXT("Disaster")); }
			}
		}
		return Victims.Num();
	}

	/** 死几个：基数 ×（1 + 减灾 %）× 地形特色的损失倍率，四舍五入 */
	int32 DeathsOf(const FXWWorld& World, FCityHandle City, float Base, const TCHAR* DeathPct, float Harm)
	{
		const float Factor = DeathPct ? PctFactor(World, City, DeathPct) : 1.0f;
		return FMath::Max(0, FMath::RoundToInt(Base * Factor * Harm));
	}

	/** 楼被毁 = 降一级（一级的拆掉）；返回降了没有 */
	bool Downgrade(FXWWorld& World, FDistrictHandle Handle)
	{
		return World.GetDistricts().Downgrade(Handle);
	}

	/** 地热裂隙：在这些格里按几率挑一格没地貌、没改良、没楼的陆地变成地热裂隙 */
	void MaybeFissure(FXWWorld& World, const TArray<int32>& Tiles)
	{
		if (!Roll(World, Params().GeothermalFissureChance)) { return; }
		for (int32 T : Tiles)   // 传进来的顺序：确定
		{
			const FTile& Tile = World.GetMap().GetTile(T);
			if (Tile.IsWater() || Tile.Elevation == EElevationType::Mountains || Tile.Feature != EFeatureType::None || Tile.Improvement.IsValid() || World.GetDistricts().HasDistrictAt(T) || World.GetMap().HasConstructedWonder(T)) { continue; }
			World.GetMapMutable().SetFeature(T, EFeatureType::GeothermalFissure);
			return;
		}
	}

	/** 这一格护得住多少（几格内没被毁的改良 `Mitigation` 列写了这个词，取最小的那个数；没有 = 0） */
	float GuardValue(const FXWWorld& World, int32 TileIndex, FName Effect, int32 Radius)
	{
		float Best = 0.0f;
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(TileIndex, Radius, Disk);
		for (int32 T : Disk)
		{
			if (!World.GetGrid().IsValidIndex(T)) { continue; }
			const FImprovementId Id = World.GetMap().GetTile(T).GetWorkingImprovement();
			const FImprovementDef* Def = Id.IsValid() ? XWImprovements::Find(Id) : nullptr;
			if (!Def) { continue; }
			for (const FModifierEntry& M : Def->Mitigation) { if (M.Effect == Effect) { Best = FMath::Min(Best, M.Value); } }
		}
		return Best;
	}

	// --- 减灾 -----------------------------------------------------

	/** 存粮、减粮按城的减灾百分数少丢多少（粮仓线：洪水 FloodFoodLossPct −75、旱灾 DroughtFoodLossPct −25） */
	float LossFactor(const FXWWorld& World, FCityHandle City, const TCHAR* Effect) { return PctFactor(World, City, Effect); }
	float DroughtLossFactor(const FXWWorld& World, FCityHandle City) { return LossFactor(World, City, TEXT("DroughtFoodLossPct")); }

	// --- 效果骨架 -------------------------------------------------------------------

	void AddHit(const FModifierQuery& Query, TArray<FModifierHit>& Out, EDisasterKind Kind, FName Effect, float Value)
	{
		FModifierHit& Hit = Out.AddDefaulted_GetRef();
		Hit.SourceKind = SourceKind;
		Hit.SourceId = GetDisasterKindId(Kind);
		if (Query.bNames) { Hit.SourceName = KindName(Kind); }
		Hit.Entry.Effect = Effect;
		Hit.Entry.Value = Value;
	}

	/** 提供方：读城时旱灾减、沃土与焦土加的食物，地震后矿藏露出加的生产（瘟疫压神性上限 删） */
	void ProvideDisasters(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Disasters");   // 性能取样（加成提速）
		const FDisasterParams& P = Params();
		const int32 Turn = World.GetCurrentTurn();
		if (Target.Scope != EModifierScope::City) { return; }
		const bool bFood = Query.Wants(TEXT("Yield.Food")), bProduction = Query.Wants(TEXT("Yield.Production"));
		if (!bFood && !bProduction) { return; }
		const FCityDisaster* D = World.Disasters.Cities.Find(Target.City);
		const FCity* City = D ? World.GetCities().Find(Target.City) : nullptr;
		if (!City) { return; }
		if (bFood && D->DroughtUntil > Turn)
		{
			if (const int32 N = CountWorked(World, *City, nullptr, true, TEXT("DroughtGuard")))   // 水渠两格内有人耕的不减
			{
				AddHit(Query, Out, EDisasterKind::Drought, TEXT("Yield.Food"), -P.DroughtFood * N * DroughtLossFactor(World, Target.City));
			}
		}
		if (bFood && D->FertileUntil > Turn && D->FertileTiles.Num() > 0)
		{
			if (const int32 N = CountWorked(World, *City, &D->FertileTiles, false)) { AddHit(Query, Out, EDisasterKind::Flood, TEXT("Yield.Food"), (D->FertileFood > 0.0f ? D->FertileFood : P.FertileFood) * N); }
		}
		if (bFood && D->BurntUntil > Turn && D->BurntTiles.Num() > 0)   // 烧过的地肥
		{
			if (const int32 N = CountWorked(World, *City, &D->BurntTiles, false)) { AddHit(Query, Out, EDisasterKind::Fire, TEXT("Yield.Food"), P.BurntFood * N); }
		}
		if (bProduction && D->OreUntil > Turn)   // 地震后矿藏露出
		{
			if (const int32 N = CountWorkedMines(World, *City)) { AddHit(Query, Out, EDisasterKind::Quake, TEXT("Yield.Production"), P.QuakeOreProduction * N); }
		}
	}

	FXWModifierProviderRegistrar GDisasterProvider(&ProvideDisasters);

	// --- 三种新灾害 -----------------------------------------------

	/** 一座火山喷发：小的波及一格、大的两格；改良被毁、挨着的城死凡人、大的毁楼；之后受波及的格按几率变火山土、露出地热裂隙 */
	bool Erupt(FXWWorld& World, int32 Volcano, bool bMajor)
	{
		const FDisasterParams& P = Params();
		const int32 Radius = bMajor ? 2 : 1;
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Volcano, Radius, Disk);   // 由近到远：确定
		TMap<FCityHandle, float> Relief;
		TArray<FCityHandle> Hit;
		TArray<int32> Ash;
		for (int32 T : Disk)
		{
			if (!World.GetGrid().IsValidIndex(T) || T == Volcano) { continue; }
			const FCityHandle Owner = World.GetCities().GetTileOwner(T);
			const float Harm = Owner.IsSet() ? HarmOf(World, Owner, EDisasterKind::Volcano) : 1.0f;
			if (Owner.IsSet()) { Hit.AddUnique(Owner); }
			const FTile& Tile = World.GetMap().GetTile(T);
			if (Tile.GetWorkingImprovement().IsValid() && Draw(World) < P.VolcanoPillageChance * Harm)
			{
				World.GetMapMutable().SetImprovementPillaged(T, true);
				if (Owner.IsSet()) { Relief.FindOrAdd(Owner) += XWImprove::GetRepairCost(World, Owner) * P.ReliefRepairGold; }
			}
			if (bMajor)
			{
				if (const FDistrictHandle D = World.GetDistricts().GetDistrictAt(T); D.IsSet() && Draw(World) < P.VolcanoBuildingChance * Harm && Downgrade(World, D) && Owner.IsSet())
				{
					Relief.FindOrAdd(Owner) += P.ReliefBuildingGold;
				}
			}
			const FTile& After = World.GetMap().GetTile(T);
			if (!After.IsWater() && After.Elevation != EElevationType::Mountains && After.Feature == EFeatureType::None && !World.GetDistricts().HasDistrictAt(T) && Draw(World) < P.VolcanicSoilChance)
			{
				World.GetMapMutable().SetFeature(T, EFeatureType::VolcanicSoil);   // 喷过的格长期多粮多产（火山土）
			}
			Ash.Add(T);
		}
		MaybeFissure(World, Ash);
		// 挨着的城：城心在波及范围外一格之内的也算，死凡人
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle C : All)
		{
			const FCity* City = World.GetCities().Find(C);
			if (City && World.GetGrid().GetDistance(City->CenterTile, Volcano) <= Radius + 1) { Hit.AddUnique(C); }
		}
		Hit.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定性
		for (FCityHandle C : Hit)
		{
			const FCity* City = World.GetCities().Find(C);
			if (!City) { continue; }
			const float Harm = HarmOf(World, C, EDisasterKind::Volcano);
			const int32 Dead = World.GetGrid().GetDistance(City->CenterTile, Volcano) <= Radius + 1
				? KillMortals(World, C, DeathsOf(World, C, bMajor ? P.VolcanoDeathsMajor : P.VolcanoDeaths, TEXT("VolcanoDeathPct"), Harm)) : 0;
			Struck(World, C, EDisasterKind::Volcano, Relief.FindRef(C) + Dead * P.ReliefDeathGold, bMajor);
		}
		return true;
	}

	/** 这座城两格内（领土）最近的火山（没有返回 INDEX_NONE） */
	int32 NearestVolcano(const FXWWorld& World, const FCity& City)
	{
		int32 Best = INDEX_NONE, BestDistance = MAX_int32;
		TArray<int32> Disk;
		for (int32 T : City.OwnedTiles)
		{
			World.GetGrid().GetSpiral(T, 2, Disk);
			for (int32 V : Disk)
			{
				if (!World.GetGrid().IsValidIndex(V) || World.GetMap().GetTile(V).Feature != EFeatureType::Volcano) { continue; }
				const int32 Dist = World.GetGrid().GetDistance(City.CenterTile, V);
				if (Dist < BestDistance || (Dist == BestDistance && V < Best)) { Best = V; BestDistance = Dist; }
			}
		}
		return Best;
	}
}

const FDisasterDef* FindDef(EDisasterKind Kind)
{
	if (!DefsLoaded()) { TArray<FString> Errors; LoadDefs(Errors); XWData::LogErrors(TEXT("Disasters"), Errors); }
	return Defs().FindByPredicate([Kind](const FDisasterDef& D) { return D.Kind == Kind; });
}

const FCityDisaster* Find(const FXWWorld& World, FCityHandle City)
{
	return World.Disasters.Cities.Find(City);
}

bool IsDrought(const FXWWorld& World, FCityHandle City)
{
	const FCityDisaster* D = Find(World, City);
	return D && D->DroughtUntil > World.GetCurrentTurn();
}

bool IsVolcanoActive(const FXWWorld& World, int32 Tile)
{
	return World.Disasters.ActiveVolcanoes.Contains(Tile);
}

bool IsEligible(const FXWWorld& World, FCityHandle CityHandle, EDisasterKind Kind)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FDisasterDef* Def = FindDef(Kind);
	if (!City || !Def || City->GetPopulation() < Def->MinPopulation) { return false; }
	const FWorldMap& Map = World.GetMap();
	switch (Kind)
	{
	case EDisasterKind::Flood:
		for (int32 T : City->OwnedTiles) { if (IsFloodTile(Map.GetTile(T))) { return true; } }
		return false;
	case EDisasterKind::Drought:
	{
		int32 Land = 0, Dry = 0;
		for (int32 T : City->OwnedTiles)
		{
			const FTile& Tile = Map.GetTile(T);
			if (Tile.IsWater()) { continue; }
			++Land;
			if (Tile.Terrain == ETerrainType::Desert || Tile.Terrain == ETerrainType::Plains) { ++Dry; }
		}
		if (Land == 0 || Dry * 2 < Land || !World.GetGrid().IsValidIndex(City->CenterTile)) { return false; }
		const FTile& Center = Map.GetTile(City->CenterTile);
		if (Center.IsAdjacentToRiver() || Center.Feature == EFeatureType::Oasis) { return false; }   // 挨河、湖、绿洲的城不旱
		TArray<int32> Near;
		World.GetGrid().GetNeighbors(City->CenterTile, Near);
		for (int32 N : Near) { const FTile& T = Map.GetTile(N); if (T.Terrain == ETerrainType::Lake || T.Feature == EFeatureType::Oasis) { return false; } }
		return true;
	}
	case EDisasterKind::Volcano:   // 领土两格内有火山
		return NearestVolcano(World, *City) != INDEX_NONE;
	case EDisasterKind::Quake:   // 城心离板块边界够近
		return World.GetGrid().IsValidIndex(City->CenterTile) && Map.GetPlateProximity(City->CenterTile) >= Params().QuakeMinProximity;
	case EDisasterKind::Fire:   // 领土里有树林、雨林、草原
		for (int32 T : City->OwnedTiles) { if (IsFlammable(Map.GetTile(T))) { return true; } }
		return false;
	default:
		return false;
	}
}

FDisasterOutlook Describe(const FXWWorld& World, FCityHandle CityHandle, EDisasterKind Kind)
{
	FDisasterOutlook O;
	const FCity* City = World.GetCities().Find(CityHandle);
	const FDisasterDef* Def = FindDef(Kind);
	if (!City || !Def) { return O; }
	O.bEligible = IsEligible(World, CityHandle, Kind);
	const FWorldMap& Map = World.GetMap();
	switch (Kind)
	{
	case EDisasterKind::Flood: O.Reason = O.bEligible ? TEXT("RiverLand") : TEXT("NoRiverLand"); break;
	case EDisasterKind::Drought:
	{
		int32 Land = 0, Dry = 0;
		for (int32 T : City->OwnedTiles)
		{
			const FTile& Tile = Map.GetTile(T);
			if (Tile.IsWater()) { continue; }
			++Land;
			if (Tile.Terrain == ETerrainType::Desert || Tile.Terrain == ETerrainType::Plains) { ++Dry; }
		}
		O.Reason = O.bEligible ? TEXT("DryLand") : (Land == 0 || Dry * 2 < Land) ? TEXT("NotDry") : TEXT("WetCenter");
		break;
	}
	case EDisasterKind::Volcano: O.Tile = NearestVolcano(World, *City); O.Reason = O.Tile != INDEX_NONE ? TEXT("VolcanoNear") : TEXT("NoVolcano"); break;
	case EDisasterKind::Quake: O.Reason = O.bEligible ? TEXT("NearPlate") : TEXT("FarPlate"); break;
	case EDisasterKind::Fire: O.Reason = O.bEligible ? TEXT("Flammable") : TEXT("NotFlammable"); break;
	default: break;
	}
	if (City->GetPopulation() < Def->MinPopulation) { O.Reason = TEXT("TooSmall"); }
	float Sum = 0.0f;
	int32 N = 0;
	for (const FDisasterDef& D : Defs()) { Sum += D.Chance; ++N; }
	O.bHigh = O.bEligible && ((N > 0 && Def->Chance > Sum / N) || (O.Tile != INDEX_NONE && IsVolcanoActive(World, O.Tile)));
	return O;
}

bool IsGuarded(const FXWWorld& World, int32 TileIndex, FName Effect)
{
	if (!World.GetGrid().IsValidIndex(TileIndex)) { return false; }
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(TileIndex, MaxGuardRadius, Disk);   // 由近到远：确定
	for (int32 T : Disk)
	{
		if (!World.GetGrid().IsValidIndex(T)) { continue; }
		const FImprovementId Id = World.GetMap().GetTile(T).GetWorkingImprovement();   // 被毁的不护
		const FImprovementDef* Def = Id.IsValid() ? XWImprovements::Find(Id) : nullptr;
		if (!Def) { continue; }
		for (const FModifierEntry& M : Def->Mitigation)
		{
			if (M.Effect == Effect && World.GetGrid().GetDistance(T, TileIndex) <= FMath::RoundToInt(M.Value)) { return true; }
		}
	}
	return false;
}

EDisasterKind KindOfChronicle(int32 Count)
{
	return Count >= 0 && Count < static_cast<int32>(EDisasterKind::Num) ? static_cast<EDisasterKind>(Count) : EDisasterKind::Flood;
}

/** 洪水落到这座城：毁改良、死人、留下的状态；OutRelief = 估的赈济金。返回 false = 没成灾 */
static bool StrikeFlood(FXWWorld& World, FCityHandle CityHandle, const FCity* City, const FDisasterDef* Def, bool bMajor, float Harm, float& OutRelief)
{
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	// 河边、泛滥平原上的改良各几成被毁、存粮减半；这些格之后几年是沃土；大水毁得更多、死几个凡人、沃土更肥更久
	// 损失按城的 `DisasterDamagePct.Flood` 改（达贡、克苏鲁的国减半，各神的地形特色）：毁改良的几率、丢的存粮、死的人一起乘
	// 减灾：堤坝护着的受淹格不被毁、不算进大水（丢的存粮按没护着的受淹格占几成）；粮仓线再按 FloodFoodLossPct 少丢
	TArray<int32> Wet;
	int32 Ruined = 0, Guarded = 0;
	const float Pillage = bMajor ? P.FloodPillageChanceMajor : P.FloodPillageChance;
	for (int32 T : City->OwnedTiles)   // 领土的顺序：确定
	{
		const FTile& Tile = World.GetMap().GetTile(T);
		if (!IsFloodTile(Tile)) { continue; }
		Wet.Add(T);
		if (IsGuarded(World, T, TEXT("FloodGuard"))) { ++Guarded; continue; }
		if (Tile.GetWorkingImprovement().IsValid() && Draw(World) < Pillage * Harm)
		{
			World.GetMapMutable().SetImprovementPillaged(T, true);
			++Ruined;
		}
	}
	const float Open = Wet.Num() > 0 ? static_cast<float>(Wet.Num() - Guarded) / Wet.Num() : 0.0f;   // 大水降小：没护着的受淹格占几成
	FCity* Mut = World.GetCities().Find(CityHandle);
	const float Lost = Mut ? Mut->FoodStockpile * (1.0f - P.FloodFoodKeep) * Harm * Open * LossFactor(World, CityHandle, TEXT("FloodFoodLossPct")) : 0.0f;
	if (Mut) { Mut->FoodStockpile -= Lost; }
	const int32 Dead = bMajor ? KillMortals(World, CityHandle, DeathsOf(World, CityHandle, P.FloodDeathsMajor * Open, nullptr, Harm)) : 0;
	FCityDisaster& D = StateOf(World, CityHandle);
	D.FertileTiles = MoveTemp(Wet);
	D.FertileFood = bMajor ? P.FertileFoodMajor : P.FertileFood;
	D.FertileUntil = Turn + FMath::CeilToInt((bMajor ? P.FertileYearsMajor : P.FertileYears) * TurnsPerYear(World));
	D.LastFlood = Turn;
	OutRelief = Ruined * XWImprove::GetRepairCost(World, CityHandle) * P.ReliefRepairGold + Lost * P.ReliefFoodGold + Dead * P.ReliefDeathGold;
	return true;
}

/** 旱灾落到这座城：毁改良、死人、留下的状态；OutRelief = 估的赈济金。返回 false = 没成灾 */
static bool StrikeDrought(FXWWorld& World, FCityHandle CityHandle, const FCity* City, const FDisasterDef* Def, bool bMajor, float Harm, float& OutRelief)
{
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	FRandomStream& Rng = World.GetRandom(EXWRandom::Disaster);
	// 大旱两倍长、农田和牧场被毁（水渠护着的不毁）
	const int32 Turns = FMath::Max(1, Rng.RandRange(Def->MinTurns, Def->MaxTurns)) * (bMajor ? 2 : 1);
	StateOf(World, CityHandle).DroughtUntil = Turn + Turns;
	int32 Ruined = 0;
	if (bMajor)
	{
		for (int32 T : City->OwnedTiles)
		{
			const FImprovementId Id = World.GetMap().GetTile(T).GetWorkingImprovement();
			if (!Id.IsValid() || !(XWImprovements::IsKind(Id, TEXT("Farm")) || XWImprovements::IsKind(Id, TEXT("Pasture"))) || IsGuarded(World, T, TEXT("DroughtGuard"))) { continue; }
			if (Draw(World) < Harm) { World.GetMapMutable().SetImprovementPillaged(T, true); ++Ruined; }
		}
	}
	OutRelief = CountWorked(World, *City, nullptr, true, TEXT("DroughtGuard")) * P.DroughtFood * DroughtLossFactor(World, CityHandle) * Turns * P.ReliefDroughtGold
		+ Ruined * XWImprove::GetRepairCost(World, CityHandle) * P.ReliefRepairGold;
	return true;
}

/** 地震落到这座城：毁改良、死人、留下的状态；OutRelief = 估的赈济金。返回 false = 没成灾 */
static bool StrikeQuake(FXWWorld& World, FCityHandle CityHandle, const FCity* City, const FDisasterDef* Def, bool bMajor, float Harm, float& OutRelief)
{
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	// 城里的改良和楼按几率被毁（楼降一级），死凡人、人心恐惧；大的城里级别最高的一栋必降一级、死得多；之后几年矿场多一份生产，偶尔露出地热裂隙
	int32 Ruined = 0, Fell = 0;
	for (int32 T : City->OwnedTiles)
	{
		if (World.GetMap().GetTile(T).GetWorkingImprovement().IsValid() && Draw(World) < P.QuakePillageChance * Harm)
		{
			World.GetMapMutable().SetImprovementPillaged(T, true);
			++Ruined;
		}
	}
	TArray<FDistrictHandle> Buildings;
	World.GetDistricts().GetDistrictsOf(CityHandle, Buildings);
	FDistrictHandle Top;   // 大地震必降一级：城里级别最高的一栋（同级取格号小的）
	int32 TopLevel = 0, TopTile = MAX_int32;
	for (FDistrictHandle B : bMajor ? Buildings : TArray<FDistrictHandle>())
	{
		const FDistrict* D = World.GetDistricts().Find(B);
		if (!D) { continue; }
		const int32 Level = D->GetLevel();
		if (Level > TopLevel || (Level == TopLevel && D->TileIndex < TopTile)) { Top = B; TopLevel = Level; TopTile = D->TileIndex; }
	}
	for (FDistrictHandle B : Buildings)
	{
		const bool bTop = bMajor && B == Top;
		if ((bTop || Draw(World) < (bMajor ? P.QuakeBuildingChanceMajor : P.QuakeBuildingChance) * Harm) && Downgrade(World, B)) { ++Fell; }
	}
	const int32 Dead = KillMortals(World, CityHandle, DeathsOf(World, CityHandle, bMajor ? P.QuakeDeathsMajor : P.QuakeDeaths, TEXT("QuakeDeathPct"), Harm));
	FCityDisaster& D = StateOf(World, CityHandle);
	D.OreUntil = Turn + FMath::CeilToInt(P.QuakeOreYears * TurnsPerYear(World));
	if (const FCity* After = World.GetCities().Find(CityHandle)) { MaybeFissure(World, After->OwnedTiles); }
	OutRelief = Ruined * XWImprove::GetRepairCost(World, CityHandle) * P.ReliefRepairGold + Fell * P.ReliefBuildingGold + Dead * P.ReliefDeathGold;
	return true;
}

/** 火灾落到这座城：毁改良、死人、留下的状态；OutRelief = 估的赈济金。返回 false = 没成灾 */
static bool StrikeFire(FXWWorld& World, FCityHandle CityHandle, const FCity* City, const FDisasterDef* Def, bool bMajor, float Harm, float& OutRelief)
{
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	// 烧一格树林 / 雨林 / 草原（树林烧成空地、不长回来），上面的改良被毁、死几个凡人；大火当年蔓延到相邻的林地草原一圈（林场两格内不蔓延）。
	// 林场两格内起火几率按 FireChancePct 减（−50 = 一半起不来）
	TArray<int32> Candidates;
	for (int32 T : City->OwnedTiles) { if (IsFlammable(World.GetMap().GetTile(T))) { Candidates.Add(T); } }
	if (Candidates.Num() == 0) { return false; }
	const int32 Start = Candidates[FMath::Min(Candidates.Num() - 1, static_cast<int32>(Draw(World) * Candidates.Num()))];
	const float Damp = GuardValue(World, Start, TEXT("FireChancePct"), P.FireGuardRadius);
	if (Damp < 0.0f && Draw(World) >= FMath::Max(0.0f, 1.0f + Damp / 100.0f)) { return false; }   // 林场护着：没烧起来
	TArray<int32> Burnt = { Start };
	if (bMajor)
	{
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(Start, Ring);
		for (int32 N : Ring)
		{
			if (World.GetGrid().IsValidIndex(N) && IsFlammable(World.GetMap().GetTile(N)) && !IsGuarded(World, N, TEXT("FireSpreadBlock"))) { Burnt.Add(N); }
		}
	}
	int32 Ruined = 0;
	FCityDisaster& D = StateOf(World, CityHandle);
	for (int32 T : Burnt)
	{
		const FTile& Tile = World.GetMap().GetTile(T);
		if (Tile.GetWorkingImprovement().IsValid() && Draw(World) < Harm) { World.GetMapMutable().SetImprovementPillaged(T, true); ++Ruined; }
		if (Tile.Feature == EFeatureType::Forest || Tile.Feature == EFeatureType::Rainforest) { World.GetMapMutable().SetFeature(T, EFeatureType::None); }
		D.BurntTiles.AddUnique(T);
	}
	D.BurntUntil = Turn + FMath::CeilToInt(P.BurntYears * TurnsPerYear(World));
	const int32 Dead = KillMortals(World, CityHandle, DeathsOf(World, CityHandle, bMajor ? P.FireDeathsMajor : P.FireDeaths, nullptr, Harm));
	OutRelief = Ruined * XWImprove::GetRepairCost(World, CityHandle) * P.ReliefRepairGold + Dead * P.ReliefDeathGold;
	return true;
}

bool Strike(FXWWorld& World, FCityHandle CityHandle, EDisasterKind Kind)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FDisasterDef* Def = FindDef(Kind);
	if (!City || !Def || !IsEligible(World, CityHandle, Kind)) { return false; }
	if (Kind == EDisasterKind::Drought && IsDrought(World, CityHandle)) { return false; }
	const bool bMajor = RollMajor(World);
	const float Harm = HarmOf(World, CityHandle, Kind);
	float Relief = 0.0f;
	switch (Kind)
	{
	case EDisasterKind::Flood:
		if (!StrikeFlood(World, CityHandle, City, Def, bMajor, Harm, Relief)) { return false; }
		break;
	case EDisasterKind::Drought:
		if (!StrikeDrought(World, CityHandle, City, Def, bMajor, Harm, Relief)) { return false; }
		break;
	case EDisasterKind::Volcano:   // 场景、开发命令点名：这座城两格内最近的火山喷发
		return Erupt(World, NearestVolcano(World, *City), bMajor);
	case EDisasterKind::Quake:
		if (!StrikeQuake(World, CityHandle, City, Def, bMajor, Harm, Relief)) { return false; }
		break;
	case EDisasterKind::Fire:
		if (!StrikeFire(World, CityHandle, City, Def, bMajor, Harm, Relief)) { return false; }
		break;
	default:
		return false;
	}
	Struck(World, CityHandle, Kind, Relief, bMajor);
	return true;
}

void TickTurn(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();

	// ① 到期的结束；没了的城删掉
	for (auto It = World.Disasters.Cities.CreateIterator(); It; ++It)
	{
		if (!World.GetCities().Find(It.Key())) { It.RemoveCurrent(); continue; }
		FCityDisaster& D = It.Value();
		if (D.DroughtUntil != INDEX_NONE && D.DroughtUntil <= Turn) { D.DroughtUntil = INDEX_NONE; }
		if (D.FertileUntil != INDEX_NONE && D.FertileUntil <= Turn) { D.FertileUntil = INDEX_NONE; D.FertileTiles.Reset(); D.FertileFood = 0.0f; }
		if (D.BurntUntil != INDEX_NONE && D.BurntUntil <= Turn) { D.BurntUntil = INDEX_NONE; D.BurntTiles.Reset(); }
		if (D.OreUntil != INDEX_NONE && D.OreUntil <= Turn) { D.OreUntil = INDEX_NONE; }
	}

	// ② 火山：按火山掷，不按城掷——活跃的按几率喷，喷完就静下来；静的按灾害表的几率变活跃（活跃一年起，有火山瞭望塔的城先知道）
	if (const FDisasterDef* Volcano = FindDef(EDisasterKind::Volcano))
	{
		const FDisasterParams& P = Params();
		for (int32 T = 0; T < World.GetGrid().GetTileCount(); ++T)   // 格序：确定
		{
			if (World.GetMap().GetTile(T).Feature != EFeatureType::Volcano) { continue; }
			if (World.Disasters.ActiveVolcanoes.Contains(T))
			{
				if (Roll(World, P.VolcanoEruptChance))
				{
					World.Disasters.ActiveVolcanoes.Remove(T);
					Erupt(World, T, RollMajor(World));
				}
			}
			else if (Roll(World, Volcano->Chance))
			{
				World.Disasters.ActiveVolcanoes.Add(T, Turn);
				UE_LOG(LogXWCore, Log, TEXT("[XW.Disasters] Volcano at tile %d became active"), T);
			}
		}
	}

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);   // 注册表序：确定
	// ③ 新的：每座城每种掷一次（条件不符、已经在闹的不掷；火山上面按火山掷过了）
	for (FCityHandle C : All)
	{
		for (int32 K = 0; K < static_cast<int32>(EDisasterKind::Num); ++K)
		{
			const EDisasterKind Kind = static_cast<EDisasterKind>(K);
			if (Kind == EDisasterKind::Volcano) { continue; }
			const FDisasterDef* Def = FindDef(Kind);
			if (!ensureMsgf(Def, TEXT("[XW.Disasters] no Disasters.csv row for %s"), GetDisasterKindId(Kind))) { continue; }
			if (!World.GetCities().Find(C) || !IsEligible(World, C, Kind)) { continue; }
			if (Kind == EDisasterKind::Drought && IsDrought(World, C)) { continue; }
			if (Roll(World, Def->Chance)) { Strike(World, C, Kind); }
		}
	}
}

} // namespace XWDisasters
