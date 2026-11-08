// Copyright Epic Games, Inc. All Rights Reserved.

// 灾害：洪水、旱灾（第一版落地 L7c；规则见 Disasters.h；瘟疫、闭城 2026-11-08 删，2.0 落地 D4-1、D4-2）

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

const TCHAR* GetDisasterKindId(EDisasterKind Kind)
{
	switch (Kind)
	{
	case EDisasterKind::Flood:   return TEXT("Flood");
	case EDisasterKind::Drought: return TEXT("Drought");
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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Chance"), TEXT("MinPopulation"), TEXT("MinTurns"), TEXT("MaxTurns"), TEXT("Omen") };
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
			if (D.MaxTurns < D.MinTurns) { OutErrors.Add(T.Where(Row, TEXT("MaxTurns")) + TEXT(" below MinTurns")); }
			if (OutErrors.Num() == Before) { Out.Add(D); }
		}
		for (int32 K = 0; K < (int32)EDisasterKind::Num; ++K)
		{
			if (!Out.ContainsByPredicate([K](const FDisasterDef& X) { return (int32)X.Kind == K; })) { OutErrors.Add(FString(TEXT("Disasters.csv: missing row ")) + GetDisasterKindId((EDisasterKind)K)); }
		}
		Defs() = MoveTemp(Out);
		DefsLoaded() = true;
	}

	FXWDataTableRegistrar GDisasterTable(TEXT("Disasters"), [](TArray<FString>& OutErrors) { LoadDefs(OutErrors); });

	FString KindName(EDisasterKind Kind) { return XWData::Text(TEXT("Disasters"), GetDisasterKindId(Kind), TEXT("Name")); }

	// --- 城与格 -------------------------------------------------------------------

	FCityDisaster& StateOf(FXWWorld& World, FCityHandle City) { return World.Disasters.Cities.FindOrAdd(City); }

	bool IsFloodTile(const FTile& T) { return !T.IsWater() && (T.IsAdjacentToRiver() || T.Feature == EFeatureType::Floodplains); }

	/** 减灾的改良最多护几格（水渠 2）：找护着的改良时只看这么远 */
	constexpr int32 MaxGuardRadius = 3;

	/** 有人耕、食物 ≥ 1 的陆地格（旱灾减它）；Only 不空时只数在里面的（沃土）；Guard 不空时跳过被这种减灾护着的格（水渠，2.0 落地 B5-10） */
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

	/** 一掷（场景可以固定成 `DebugDisasterRoll`） */
	float Draw(FXWWorld& World) { return World.DebugDisasterRoll >= 0.0f ? World.DebugDisasterRoll : World.GetRandom(EXWRandom::Disaster).FRand(); }
	bool Roll(FXWWorld& World, float Chance) { return Chance > 0.0f && Draw(World) < Chance; }

	// --- 受灾以后 -------------------------------------------------------------------

	/** 凶兆：本国一座城受灾，王名分降；同一年同一种只算一次 */
	void Omen(FXWWorld& World, FCivilizationHandle Civ, EDisasterKind Kind)
	{
		const FDisasterDef* Def = FindDef(Kind);
		if (!Civ.IsSet() || !Def) { return; }
		const int32 Year = World.GetCurrentTurn() / TurnsPerYear(World);
		int32& Last = World.Disasters.Omens.FindOrAdd(Civ).Year[(int32)Kind];
		if (Last == Year) { return; }
		Last = Year;
		XWAuthority::AddLegitimacy(World, Civ, -Def->Omen, TEXT("Disaster"));
	}

	void Struck(FXWWorld& World, FCityHandle City, EDisasterKind Kind, float Relief)
	{
		const FCity* C = World.GetCities().Find(City);
		if (!C) { return; }
		Omen(World, C->Civilization, Kind);
		FChronicleEntry Entry;   // 奏章听这一条递报灾、请示、异象
		Entry.Kind = EChronicleKind::Disaster;
		Entry.City = City;
		Entry.Civ = C->Civilization;
		Entry.Count = (int32)Kind;   // 0 洪水 · 1 旱灾（文字表按它分句；奏章听它）
		Entry.Amount = Relief;
		Entry.Tile = C->CenterTile;
		XWChronicle::Note(World, MoveTemp(Entry));
		UE_LOG(LogTemp, Log, TEXT("[XW] Disaster %s struck %s, relief %.1f"), GetDisasterKindId(Kind), C ? *C->Name : TEXT("?"), Relief);
		XWDiag::Count(TEXT("Disaster"), FName(GetDisasterKindId(Kind)), C ? C->Civilization.Index : INDEX_NONE);   // 长跑的覆盖表（L8c1-4）
	}

	// --- 减灾（2.0 落地 B5-10） -----------------------------------------------------

	/** 存粮、减粮按城的减灾百分数少丢多少（粮仓线：洪水 FloodFoodLossPct −75、旱灾 DroughtFoodLossPct −25） */
	float LossFactor(const FXWWorld& World, FCityHandle City, const TCHAR* Effect)
	{
		return FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCity(City), Effect).Percent / 100.0f);
	}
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

	/** 提供方：读城时旱灾减、沃土加的食物（瘟疫压神性上限 2026-11-08 删，D4-3） */
	void ProvideDisasters(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Disasters");   // 性能取样（L9c 加成提速）
		const FDisasterParams& P = Params();
		const int32 Turn = World.GetCurrentTurn();
		if (Target.Scope == EModifierScope::City)
		{
			if (!Query.Wants(TEXT("Yield.Food"))) { return; }
			const FCityDisaster* D = World.Disasters.Cities.Find(Target.City);
			const FCity* City = D ? World.GetCities().Find(Target.City) : nullptr;
			if (!City) { return; }
			if (D->DroughtUntil > Turn)
			{
				if (const int32 N = CountWorked(World, *City, nullptr, true, TEXT("DroughtGuard")))   // 水渠两格内有人耕的不减（2.0 落地 B5-10）
				{
					AddHit(Query, Out, EDisasterKind::Drought, TEXT("Yield.Food"), -P.DroughtFood * N * DroughtLossFactor(World, Target.City));
				}
			}
			if (D->FertileUntil > Turn && D->FertileTiles.Num() > 0)
			{
				if (const int32 N = CountWorked(World, *City, &D->FertileTiles, false)) { AddHit(Query, Out, EDisasterKind::Flood, TEXT("Yield.Food"), P.FertileFood * N); }
			}
		}
	}

	FXWModifierProviderRegistrar GDisasterProvider(&ProvideDisasters);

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
	default:
		return false;
	}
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
	return Count == 1 ? EDisasterKind::Drought : EDisasterKind::Flood;
}

bool Strike(FXWWorld& World, FCityHandle CityHandle, EDisasterKind Kind)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FDisasterDef* Def = FindDef(Kind);
	if (!City || !Def || !IsEligible(World, CityHandle, Kind)) { return false; }
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	FRandomStream& Rng = World.GetRandom(EXWRandom::Disaster);
	float Relief = 0.0f;
	switch (Kind)
	{
	case EDisasterKind::Flood:
	{
		// 河边、泛滥平原上的改良各几成被毁、存粮减半；这些格之后几年是沃土
		// 损失按城的 `DisasterDamagePct.Flood` 改（达贡、克苏鲁的国减半，各神的地形特色，2.0 落地 B2-13）：毁改良的几率、丢的存粮一起乘
		// 减灾（2.0 落地 B5-10）：堤坝护着的受淹格不被毁、不算进大水（丢的存粮按没护着的受淹格占几成）；粮仓线再按 FloodFoodLossPct 少丢
		const float Harm = FMath::Max(0.0f, XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("DisasterDamagePct.Flood"), 1.0f));
		TArray<int32> Wet;
		int32 Ruined = 0, Guarded = 0;
		for (int32 T : City->OwnedTiles)   // 领土的顺序：确定
		{
			const FTile& Tile = World.GetMap().GetTile(T);
			if (!IsFloodTile(Tile)) { continue; }
			Wet.Add(T);
			if (IsGuarded(World, T, TEXT("FloodGuard"))) { ++Guarded; continue; }
			if (Tile.GetWorkingImprovement().IsValid() && Draw(World) < P.FloodPillageChance * Harm)
			{
				World.GetMapMutable().SetImprovementPillaged(T, true);
				++Ruined;
			}
		}
		const float Open = Wet.Num() > 0 ? (float)(Wet.Num() - Guarded) / Wet.Num() : 0.0f;   // 大水降小：没护着的受淹格占几成
		FCity* Mut = World.GetCities().Find(CityHandle);
		const float Lost = Mut ? Mut->FoodStockpile * (1.0f - P.FloodFoodKeep) * Harm * Open * LossFactor(World, CityHandle, TEXT("FloodFoodLossPct")) : 0.0f;
		if (Mut) { Mut->FoodStockpile -= Lost; }
		FCityDisaster& D = StateOf(World, CityHandle);
		D.FertileTiles = MoveTemp(Wet);
		D.FertileUntil = Turn + FMath::CeilToInt(P.FertileYears * TurnsPerYear(World));
		D.LastFlood = Turn;
		Relief = Ruined * XWImprove::GetRepairCost(World, CityHandle) * P.ReliefRepairGold + Lost * P.ReliefFoodGold;
		break;
	}
	case EDisasterKind::Drought:
	{
		if (IsDrought(World, CityHandle)) { return false; }
		const int32 Turns = FMath::Max(1, Rng.RandRange(Def->MinTurns, Def->MaxTurns));
		StateOf(World, CityHandle).DroughtUntil = Turn + Turns;
		Relief = CountWorked(World, *City, nullptr, true, TEXT("DroughtGuard")) * P.DroughtFood * DroughtLossFactor(World, CityHandle) * Turns * P.ReliefDroughtGold;
		break;
	}
	default:
		return false;
	}
	Struck(World, CityHandle, Kind, Relief);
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
		if (D.FertileUntil != INDEX_NONE && D.FertileUntil <= Turn) { D.FertileUntil = INDEX_NONE; D.FertileTiles.Reset(); }
	}

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);   // 注册表序：确定
	// ② 新的：每座城每种掷一次（条件不符、已经在闹的不掷）
	for (FCityHandle C : All)
	{
		for (int32 K = 0; K < (int32)EDisasterKind::Num; ++K)
		{
			const EDisasterKind Kind = (EDisasterKind)K;
			const FDisasterDef* Def = FindDef(Kind);
			if (!Def || !World.GetCities().Find(C) || !IsEligible(World, C, Kind)) { continue; }
			if (Kind == EDisasterKind::Drought && IsDrought(World, C)) { continue; }
			if (Roll(World, Def->Chance)) { Strike(World, C, Kind); }
		}
	}
}

} // namespace XWDisasters
