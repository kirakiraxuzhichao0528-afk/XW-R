// Copyright Epic Games, Inc. All Rights Reserved.

// 灾害：洪水、旱灾、瘟疫（第一版落地 L7c；规则见 Disasters.h）

#include "World/Disasters.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Holdings.h"
#include "World/Improving.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Revenue.h"
#include "World/TradeRoutes.h"
#include "World/YieldTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetDisasterKindId(EDisasterKind Kind)
{
	switch (Kind)
	{
	case EDisasterKind::Flood:   return TEXT("Flood");
	case EDisasterKind::Drought: return TEXT("Drought");
	case EDisasterKind::Plague:  return TEXT("Plague");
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
	const FName CapEffect(TEXT("DivinityCapPct"));
	const FName WardEffect(TEXT("PlagueWard"));

	// --- 灾害表 -------------------------------------------------------------------

	TArray<FDisasterDef>& Defs() { static TArray<FDisasterDef> List; return List; }
	bool& DefsLoaded() { static bool b = false; return b; }

	void LoadDefs(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Chance"), TEXT("RouteChance"), TEXT("MinPopulation"), TEXT("MinTurns"), TEXT("MaxTurns"), TEXT("HeavyShare"), TEXT("Omen"), TEXT("HeavyOmen") };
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
			XWData::ParseFloatOrZero(T, Row, C(TEXT("RouteChance")), D.RouteChance, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("MinPopulation")), D.MinPopulation, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("MinTurns")), D.MinTurns, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("MaxTurns")), D.MaxTurns, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("HeavyShare")), D.HeavyShare, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Omen")), D.Omen, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("HeavyOmen")), D.HeavyOmen, OutErrors);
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

	/** 有人耕、食物 ≥ 1 的陆地格（旱灾减它）；Only 不空时只数在里面的（沃土） */
	int32 CountWorked(const FXWWorld& World, const FCity& City, const TArray<int32>* Only, bool bNeedFood)
	{
		const FYieldTable& Table = FYieldTable::GetPlaceholder();
		int32 N = 0;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments)
		{
			if (!World.GetGrid().IsValidIndex(W.Value)) { continue; }
			const FTile& T = World.GetMap().GetTile(W.Value);
			if (T.IsWater() || (Only && !Only->Contains(W.Value))) { continue; }
			if (bNeedFood && Table.ComputeTileYields(World.GetMap(), W.Value).Get(EYieldType::Food) < 1.0f) { continue; }
			++N;
		}
		return N;
	}

	int32 RoutesTouching(const FXWWorld& World, FCityHandle City)
	{
		int32 N = 0;
		for (const FTradeRoute& R : World.TradeRoutes) { if (R.HomeCity == City || R.TargetCity == City) { ++N; } }
		return N;
	}

	bool HasWard(const FXWWorld& World, FCityHandle City)
	{
		return XWModifiers::Get(World, FModifierTarget::OfCity(City), WardEffect).bFlag;
	}

	/** 城里的人神性上限掉几成（百分数，正数） */
	float CityCapLoss(const FXWWorld& World, FCityHandle City)
	{
		const int32 Level = GetPlagueLevel(World, City);
		if (Level <= 0) { return 0.0f; }
		const FDisasterParams& P = Params();
		const float Loss = Level >= 2 ? P.PlagueCapHeavy : P.PlagueCapLight;
		return HasWard(World, City) ? Loss * P.WardCapShare : Loss;
	}

	/** 染病的人此刻在哪座城（在城里，或站在城中心那格） */
	FCityHandle CityHere(const FXWWorld& World, FPersonHandle H, const FPerson& P)
	{
		if (const FCityHandle In = World.GetCities().GetCityOf(H); In.IsSet()) { return In; }
		if (!P.IsOnMap()) { return FCityHandle(); }
		const FCityHandle Owner = World.GetCities().GetTileOwner(P.TileIndex);
		const FCity* C = World.GetCities().Find(Owner);
		return C && C->CenterTile == P.TileIndex ? Owner : FCityHandle();
	}

	/** 一掷（场景可以固定成 `DebugDisasterRoll`） */
	float Draw(FXWWorld& World) { return World.DebugDisasterRoll >= 0.0f ? World.DebugDisasterRoll : World.GetRandom(EXWRandom::Disaster).FRand(); }
	bool Roll(FXWWorld& World, float Chance) { return Chance > 0.0f && Draw(World) < Chance; }

	// --- 受灾以后 -------------------------------------------------------------------

	/** 编年史「天灾」的 Count：0 洪水 · 1 旱灾 · 2 轻疫 · 3 重疫（文字表按它分句；奏章听它） */
	int32 ChronicleCount(EDisasterKind Kind, int32 Level) { return Kind == EDisasterKind::Plague ? (Level >= 2 ? 3 : 2) : (int32)Kind; }

	/** 凶兆：本国一座城受灾，王名分降；同一年同一种只算一次 */
	void Omen(FXWWorld& World, FCivilizationHandle Civ, EDisasterKind Kind, int32 Level)
	{
		const FDisasterDef* Def = FindDef(Kind);
		if (!Civ.IsSet() || !Def) { return; }
		const int32 Year = World.GetCurrentTurn() / TurnsPerYear(World);
		int32& Last = World.Disasters.Omens.FindOrAdd(Civ).Year[(int32)Kind];
		if (Last == Year) { return; }
		Last = Year;
		const float Amount = Level >= 2 ? Def->HeavyOmen : Def->Omen;
		XWAuthority::AddLegitimacy(World, Civ, -Amount, TEXT("Disaster"));
	}

	/** 规则兜底的王：国库够（留底）就给受灾的分城拨款、减免上交（玩家的国走奏章的请示） */
	void RuleRelief(FXWWorld& World, FCityHandle City, float Relief)
	{
		const FCity* C = World.GetCities().Find(City);
		if (!C || !C->Civilization.IsSet() || C->bIsCapital || World.IsPlayerControlled(C->Civilization)) { return; }
		const FHolder Treasury = FHolder::Treasury(C->Civilization);
		const float Reserve = Params().ReliefReserve;
		if (Relief > 0.0f && XWHoldings::Get(World, Treasury, EYieldType::Gold) - Relief >= Reserve)
		{
			XWHoldings::Transfer(World, Treasury, FHolder::OfCity(City), EYieldType::Gold, Relief, TEXT("Relief"));
			XWRevenue::NoteSubsidy(World, City);
		}
		if (XWHoldings::Get(World, Treasury, EYieldType::Gold) >= Reserve && XWRevenue::CanGrantRemission(World, C->Civilization, City)) { XWRevenue::GrantRemission(World, C->Civilization, City); }
	}

	void Struck(FXWWorld& World, FCityHandle City, EDisasterKind Kind, int32 Level, float Relief)
	{
		const FCity* C = World.GetCities().Find(City);
		if (!C) { return; }
		Omen(World, C->Civilization, Kind, Level);
		FChronicleEntry Entry;   // 奏章听这一条递报灾、请示、异象
		Entry.Kind = EChronicleKind::Disaster;
		Entry.City = City;
		Entry.Civ = C->Civilization;
		Entry.Count = ChronicleCount(Kind, Level);
		Entry.Amount = Relief;
		Entry.Tile = C->CenterTile;
		XWChronicle::Note(World, MoveTemp(Entry));
		RuleRelief(World, City, Relief);
		UE_LOG(LogTemp, Log, TEXT("[XW] Disaster %s (level %d) struck %s, relief %.1f"), GetDisasterKindId(Kind), Level, C ? *C->Name : TEXT("?"), Relief);
	}

	// --- 效果骨架 -------------------------------------------------------------------

	void AddHit(TArray<FModifierHit>& Out, EDisasterKind Kind, FName Effect, float Value)
	{
		FModifierHit& Hit = Out.AddDefaulted_GetRef();
		Hit.SourceKind = SourceKind;
		Hit.SourceId = GetDisasterKindId(Kind);
		Hit.SourceName = KindName(Kind);
		Hit.Entry.Effect = Effect;
		Hit.Entry.Value = Value;
	}

	/** 提供方：读城时旱灾减、沃土加的食物；读人时瘟疫压的神性上限 */
	void ProvideDisasters(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		const FDisasterParams& P = Params();
		const int32 Turn = World.GetCurrentTurn();
		if (Target.Scope == EModifierScope::City)
		{
			const FCityDisaster* D = World.Disasters.Cities.Find(Target.City);
			const FCity* City = D ? World.GetCities().Find(Target.City) : nullptr;
			if (!City) { return; }
			if (D->DroughtUntil > Turn)
			{
				if (const int32 N = CountWorked(World, *City, nullptr, true)) { AddHit(Out, EDisasterKind::Drought, TEXT("Yield.Food"), -P.DroughtFood * N); }
			}
			if (D->FertileUntil > Turn && D->FertileTiles.Num() > 0)
			{
				if (const int32 N = CountWorked(World, *City, &D->FertileTiles, false)) { AddHit(Out, EDisasterKind::Flood, TEXT("Yield.Food"), P.FertileFood * N); }
			}
			return;
		}
		if (Target.Scope != EModifierScope::Person) { return; }
		const FPerson* Person = World.GetEntities().FindPerson(Target.Person);
		if (!Person || Person->IsMonster()) { return; }
		float Loss = 0.0f;
		if (const FCityHandle In = World.GetCities().GetCityOf(Target.Person); In.IsSet()) { Loss = CityCapLoss(World, In); }
		if (IsInfected(World, Target.Person)) { Loss = FMath::Max(Loss, P.InfectedCap); }   // 在路上染的病和城里的疫不叠，取重的
		if (Loss > 0.0f) { AddHit(Out, EDisasterKind::Plague, CapEffect, -Loss); }
	}

	FXWModifierProviderRegistrar GDisasterProvider(&ProvideDisasters);

	// --- 闭城：不出人、商路停 ----------------------------------------------------------

	bool GateQuarantine(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		FCityHandle Closed;
		if (C.Verb == ECommandVerb::LeaveCity) { Closed = World.GetCities().GetCityOf(C.Actor.IsSet() ? C.Actor : C.Issuer); }
		else if (C.Verb == ECommandVerb::OpenTradeRoute) { Closed = IsQuarantined(World, C.City) ? C.City : C.TargetCity; }
		if (!Closed.IsSet() || !IsQuarantined(World, Closed)) { return true; }
		OutFail.bOk = false;
		OutFail.Code = TEXT("Quarantined");
		OutFail.Text = XWText::Str(TEXT("Command.CityQuarantined"));
		return false;
	}

	FXWCommandGateRegistrar GQuarantineGate(&GateQuarantine, nullptr);

	struct FTradeHook { FTradeHook() { XWTrade::SetRouteBlock(&IsQuarantined); } } GTradeHook;   // 商路两头有一头闭着就停（不往外传、也不被传）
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

int32 GetPlagueLevel(const FXWWorld& World, FCityHandle City)
{
	const FCityDisaster* D = Find(World, City);
	return D && D->PlagueUntil > World.GetCurrentTurn() ? D->PlagueLevel : 0;
}

bool IsDrought(const FXWWorld& World, FCityHandle City)
{
	const FCityDisaster* D = Find(World, City);
	return D && D->DroughtUntil > World.GetCurrentTurn();
}

bool IsQuarantined(const FXWWorld& World, FCityHandle City)
{
	const FCityDisaster* D = Find(World, City);
	return D && D->bQuarantined;
}

bool IsInfected(const FXWWorld& World, FPersonHandle Person)
{
	const int32* Until = World.Disasters.Infected.Find(Person);
	return Until && *Until > World.GetCurrentTurn();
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
	case EDisasterKind::Plague:
		return true;   // 人口门槛在表里
	default:
		return false;
	}
}

float GetDivinityCapFactor(const FXWWorld& World, FPersonHandle Person)
{
	return FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfPerson(Person), CapEffect).Percent / 100.0f);
}

EDisasterKind KindOfChronicle(int32 Count, int32& OutLevel)
{
	OutLevel = Count >= 3 ? 2 : (Count == 2 ? 1 : 0);
	return Count >= 2 ? EDisasterKind::Plague : (Count == 1 ? EDisasterKind::Drought : EDisasterKind::Flood);
}

bool Strike(FXWWorld& World, FCityHandle CityHandle, EDisasterKind Kind, int32 Level)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FDisasterDef* Def = FindDef(Kind);
	const bool bSpread = Kind == EDisasterKind::Plague && Level > 0;   // 传来的瘟疫（或指定了档的）不看人口门槛
	if (!City || !Def || (!bSpread && !IsEligible(World, CityHandle, Kind))) { return false; }
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	FRandomStream& Rng = World.GetRandom(EXWRandom::Disaster);
	float Relief = 0.0f;
	switch (Kind)
	{
	case EDisasterKind::Flood:
	{
		// 河边、泛滥平原上的改良各几成被毁、存粮减半；这些格之后几年是沃土
		TArray<int32> Wet;
		int32 Ruined = 0;
		for (int32 T : City->OwnedTiles)   // 领土的顺序：确定
		{
			const FTile& Tile = World.GetMap().GetTile(T);
			if (!IsFloodTile(Tile)) { continue; }
			Wet.Add(T);
			if (Tile.GetWorkingImprovement().IsValid() && Draw(World) < P.FloodPillageChance)
			{
				World.GetMapMutable().SetImprovementPillaged(T, true);
				++Ruined;
			}
		}
		FCity* Mut = World.GetCities().Find(CityHandle);
		const float Lost = Mut ? Mut->FoodStockpile * (1.0f - P.FloodFoodKeep) : 0.0f;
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
		Relief = CountWorked(World, *City, nullptr, true) * P.DroughtFood * Turns * P.ReliefDroughtGold;
		break;
	}
	case EDisasterKind::Plague:
	{
		const FCityDisaster* Old = Find(World, CityHandle);
		if (GetPlagueLevel(World, CityHandle) > 0 || (Old && Old->ImmuneUntil > Turn)) { return false; }
		if (Level <= 0) { Level = Draw(World) < Def->HeavyShare ? 2 : 1; }
		Level = FMath::Clamp(Level, 1, 2);
		FCityDisaster& D = StateOf(World, CityHandle);
		D.PlagueLevel = (uint8)Level;
		D.PlagueUntil = Turn + FMath::Max(1, Rng.RandRange(Def->MinTurns, Def->MaxTurns));
		const TArray<FPersonHandle> People = City->Citizens;   // 先拷一份：死人会改名单
		for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), P.PlagueTerror, TEXT("Plague")); }
		if (Level >= 2 && !HasWard(World, CityHandle))   // 重疫：凡人里老人、孩子各几成死（医馆的城不死人）
		{
			for (FPersonHandle H : People)
			{
				const FPerson* Person = World.GetEntities().FindPerson(H);
				if (!Person || Person->Rank != ESequenceRank::Mortal || (Person->Age < P.ElderAge && XWLifeStage::IsAdult(*Person))) { continue; }
				if (Draw(World) < P.PlagueDeathChance) { World.KillPerson(H, FPersonHandle(), TEXT("Plague")); }
			}
		}
		break;
	}
	default:
		return false;
	}
	Struck(World, CityHandle, Kind, Kind == EDisasterKind::Plague ? Level : 0, Relief);
	return true;
}

void Infect(FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FDisasterDef* Def = FindDef(EDisasterKind::Plague);
	if (!P || P->IsMonster() || !Def) { return; }
	World.Disasters.Infected.Add(Person, World.GetCurrentTurn() + FMath::Max(1, Def->MaxTurns));
}

void SetQuarantine(FXWWorld& World, FCityHandle CityHandle, bool bClosed)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || IsQuarantined(World, CityHandle) == bClosed) { return; }
	StateOf(World, CityHandle).bQuarantined = bClosed;
	if (!bClosed) { return; }
	for (FPersonHandle H : City->Citizens) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Anger"), FNetNode::MakeSelf(), Params().QuarantineAnger, TEXT("Quarantine")); }
}

void TickTurn(FXWWorld& World)
{
	const FDisasterParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();

	// ① 到期的结束：瘟疫过了免疫一阵；没了的城、死了的人删掉
	for (auto It = World.Disasters.Cities.CreateIterator(); It; ++It)
	{
		if (!World.GetCities().Find(It.Key())) { It.RemoveCurrent(); continue; }
		FCityDisaster& D = It.Value();
		if (D.PlagueLevel > 0 && D.PlagueUntil <= Turn) { D.PlagueLevel = 0; D.PlagueUntil = INDEX_NONE; D.ImmuneUntil = Turn + P.ImmuneTurns; }
		if (D.DroughtUntil != INDEX_NONE && D.DroughtUntil <= Turn) { D.DroughtUntil = INDEX_NONE; }
		if (D.FertileUntil != INDEX_NONE && D.FertileUntil <= Turn) { D.FertileUntil = INDEX_NONE; D.FertileTiles.Reset(); }
	}
	for (auto It = World.Disasters.Infected.CreateIterator(); It; ++It)
	{
		if (It.Value() <= Turn || !World.GetEntities().FindPerson(It.Key())) { It.RemoveCurrent(); }
	}

	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);   // 注册表序：确定
	TSet<FCityHandle> Sick;   // 这回合开头就在闹的（传出去的只从它们算）
	for (FCityHandle C : All) { if (GetPlagueLevel(World, C) > 0) { Sick.Add(C); } }

	// ② 瘟疫传：商路两头、从疫城出发的人、染病的人进城、战斗区域
	if (Sick.Num() > 0 || World.Disasters.Infected.Num() > 0)
	{
		for (int32 I = 0; I < World.TradeRoutes.Num(); ++I)
		{
			const FTradeRoute Route = World.TradeRoutes[I];
			if (IsQuarantined(World, Route.HomeCity) || IsQuarantined(World, Route.TargetCity)) { continue; }
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FCityHandle From = Side == 0 ? Route.HomeCity : Route.TargetCity;
				const FCityHandle To = Side == 0 ? Route.TargetCity : Route.HomeCity;
				if (!Sick.Contains(From) || GetPlagueLevel(World, To) > 0) { continue; }
				const int32 Level = GetPlagueLevel(World, From);
				if (Roll(World, Level >= 2 ? P.RouteSpreadHeavy : P.RouteSpread)) { Strike(World, To, EDisasterKind::Plague, Level); }
			}
		}
		TArray<FPersonHandle> Travelers;
		World.GetEntities().ForEachPerson([&Travelers](FPersonHandle H, const FPerson& Person) { if (!Person.IsMonster()) { Travelers.Add(H); } });
		for (FPersonHandle H : Travelers)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person) { continue; }
			if (Person->IsOnMap() && Sick.Contains(Person->FromCity) && !IsInfected(World, H) && Roll(World, P.TravelerInfect)) { Infect(World, H); continue; }
			if (!IsInfected(World, H)) { continue; }
			const FCityHandle Here = CityHere(World, H, *Person);
			if (Here.IsSet() && !Sick.Contains(Here) && GetPlagueLevel(World, Here) == 0 && !IsQuarantined(World, Here) && Roll(World, P.TravelerSpread)) { Strike(World, Here, EDisasterKind::Plague, 1); }
		}
		for (const FBattleZone& Zone : TArray<FBattleZone>(World.BattleZones))
		{
			if (!Zone.Order.ContainsByPredicate([&World](FPersonHandle H) { return IsInfected(World, H); })) { continue; }
			for (FPersonHandle H : Zone.Order)
			{
				const FPerson* Person = World.GetEntities().FindPerson(H);
				if (Person && !Person->IsMonster() && !IsInfected(World, H) && Roll(World, P.BattleSpread)) { Infect(World, H); }
			}
		}
	}

	// ③ 新的：每座城每种掷一次（条件不符、已经在闹的不掷）
	for (FCityHandle C : All)
	{
		for (int32 K = 0; K < (int32)EDisasterKind::Num; ++K)
		{
			const EDisasterKind Kind = (EDisasterKind)K;
			const FDisasterDef* Def = FindDef(Kind);
			if (!Def || !World.GetCities().Find(C) || !IsEligible(World, C, Kind)) { continue; }
			if (Kind == EDisasterKind::Drought && IsDrought(World, C)) { continue; }
			if (Kind == EDisasterKind::Plague && (GetPlagueLevel(World, C) > 0 || (Find(World, C) && Find(World, C)->ImmuneUntil > Turn))) { continue; }
			const float Chance = Def->Chance + (Kind == EDisasterKind::Plague ? Def->RouteChance * RoutesTouching(World, C) : 0.0f);
			if (Roll(World, Chance)) { Strike(World, C, Kind); }
		}
	}

	// ④ 上限压下来：超出的那截进伤兵池（病好了照伤兵回来，不花国库；第一版落地 L5a 的神性上限落地后改成直接读效果）
	bool bAnySick = World.Disasters.Infected.Num() > 0;
	for (FCityHandle C : All) { bAnySick = bAnySick || GetPlagueLevel(World, C) > 0; }
	if (!bAnySick) { return; }
	TArray<FPersonHandle> People;
	World.GetEntities().ForEachPerson([&People](FPersonHandle H, const FPerson& Person) { if (!Person.IsMonster()) { People.Add(H); } });
	for (FPersonHandle H : People)
	{
		const float Factor = GetDivinityCapFactor(World, H);
		if (Factor >= 1.0f) { continue; }
		FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person) { continue; }
		const float Limit = Person->GetDivinityCeiling() * Factor;
		if (Person->BoundReason <= Limit) { continue; }
		Person->WoundedTroops += Person->BoundReason - Limit;
		Person->BoundReason = Limit;
	}
}

} // namespace XWDisasters
