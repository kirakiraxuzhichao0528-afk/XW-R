// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/OuterGods.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/DistrictRegistry.h"
#include "Movement/MovementRules.h"
#include "World/BuildingTiles.h"
#include "World/Chronicle.h"
#include "World/Disasters.h"
#include "World/Monsters.h"
#include "World/Network.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "Core/XWParams.h"
#include "World/ReasonPool.h"
#include "World/Era.h"
#include "World/Serenity.h"
#include "World/Stances.h"
#include "World/WorldMap.h"
#include "World/CombatStats.h"

#include "World/CivilizationBirth.h"
#include "World/Chronicle.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
// ⚠️ `Movement/MapOccupancy.h` 与 `Movement/MovementRules.h` 已移除
//    （2026-09-19）：只有找谈崩落脚点那段用得到，⭐ 而那段随化身删了。
#include "World/Pantheon.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

const TCHAR* GetBarrierLiftReasonId(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return TEXT("None");
	case EBarrierLiftReason::Time:          return TEXT("Time");
	case EBarrierLiftReason::YogMadness:    return TEXT("YogMadness");
	default:                                return TEXT("Unknown");
	}
}

const TCHAR* GetBarrierLiftReasonName(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.None"));
	case EBarrierLiftReason::Time:          return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.Time"));
	case EBarrierLiftReason::YogMadness:    return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.YogMadness"));
	default:                                return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.Default"));
	}
}

const TCHAR* GetOuterHarmId(EOuterHarm Harm)
{
	switch (Harm)
	{
	case EOuterHarm::Disaster: return TEXT("Disaster");
	case EOuterHarm::Burn:     return TEXT("Burn");
	case EOuterHarm::Spawn:    return TEXT("Spawn");
	case EOuterHarm::Madness:  return TEXT("Madness");
	default:                   return TEXT("Unknown");
	}
}

namespace
{
	TArray<FOuterGodDef>& BeyondStorage() { static TArray<FOuterGodDef> S; return S; }
	bool& BeyondLoaded() { static bool b = false; return b; }

	void LoadBeyond(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Harm"), TEXT("Radius"), TEXT("PerYear"), TEXT("SpawnSpecies"), TEXT("Strength"), TEXT("OmenYears"), TEXT("Unit") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("OuterGodsBeyond.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FOuterGodDef> Out;
		TSet<FName> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FOuterGodDef D;
			D.Id = FName(*T.Get(Row, C(TEXT("Id"))));
			XWData::ParseEnumCell(T, Row, TEXT("Harm"), &GetOuterHarmId, D.Harm, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Radius")), D.Radius, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("PerYear")), D.PerYear, OutErrors);
			D.SpawnSpecies = FName(*T.Get(Row, C(TEXT("SpawnSpecies"))));
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Strength")), D.Strength, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("OmenYears")), D.OmenYears, OutErrors);
			D.Unit = FName(*T.Get(Row, C(TEXT("Unit"))));
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || Seen.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			if (D.Strength <= 0.0f || D.Radius < 0 || D.PerYear < 0) { OutErrors.Add(T.Where(Row, TEXT("Strength")) + TEXT(" Strength must be > 0, Radius / PerYear >= 0")); continue; }
			if (D.Harm == EOuterHarm::Spawn && D.SpawnSpecies.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("SpawnSpecies")) + TEXT(" Spawn needs SpawnSpecies")); continue; }
			Seen.Add(D.Id);
			Out.Add(MoveTemp(D));
		}
		BeyondStorage() = MoveTemp(Out);
		BeyondLoaded() = true;
	}

	FXWDataTableRegistrar GBeyondTable(TEXT("OuterGodsBeyond"), [](TArray<FString>& OutErrors) { LoadBeyond(OutErrors); });
}

namespace XWOuterGods
{

const TArray<FOuterGodDef>& GetBeyondDefs()
{
	if (!BeyondLoaded()) { TArray<FString> Errors; LoadBeyond(Errors); XWData::LogErrors(TEXT("OuterGodsBeyond"), Errors); }
	return BeyondStorage();
}

const FOuterGodDef* FindBeyondDef(FName Id)
{
	for (const FOuterGodDef& D : GetBeyondDefs()) { if (D.Id == Id) { return &D; } }
	return nullptr;
}





// ---------------------------------------------------------------------------
// ⭐⭐ 犹格的屏障（M6.6-R）
// ---------------------------------------------------------------------------

bool IsBarrierUp(const FXWWorld& World)
{
	return World.YogBarrier.bActive;
}

namespace { void OnInnerLifted(FXWWorld& World); }

void LiftBarriers(FXWWorld& World, EBarrierLiftReason Reason, bool bBoth)
{
	FYogBarrier& Barrier = World.YogBarrier;
	const bool bInnerNow = Barrier.bActive;
	const bool bOuterNow = bBoth && !Barrier.bOuterLifted;
	if (!bInnerNow && !bOuterNow) { return; }
	const int32 Turn = World.GetTurnManager().GetCurrentTurn();
	if (bInnerNow)
	{
		Barrier.bActive = false;
		Barrier.bLifted = true;
		Barrier.LiftedTurn = Turn;
		Barrier.bOuterOpen = true;   // 内层撤去的那一刻外层开一道口
	}
	if (bOuterNow) { Barrier.bOuterLifted = true; }
	// 措辞是撤去，不是破碎：犹格的主动决策（失智那一次除外，日志照样写撤去）
	UE_LOG(LogXWCore, Log, TEXT("[XW.OuterGods] Turn %d: Yog lifted the %s barrier (%s)."), Turn, bOuterNow ? TEXT("inner and outer") : TEXT("inner"), GetBarrierLiftReasonId(Reason));
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::BarrierLifted;
	Entry.SubjectName = GetBarrierLiftReasonName(Reason);
	Entry.Count = bOuterNow ? 2 : 1;   // 撤了几层
	XWChronicle::Note(World, MoveTemp(Entry));
	if (bInnerNow && Reason == EBarrierLiftReason::Time) { OnInnerLifted(World); }   // 古神缠旧日、旧日降临（B9-2；失智那一次世界就结束了）
}

bool TickBarrier(FXWWorld& World)
{
	// 两层屏障（2.0 落地 B0-6）：到第 InnerBarrierLiftYear 年（一回合一年）内层撤去、外层开一道口；原「首位准神诞生就撤」删了（主角开局就是准神）
	if (!World.YogBarrier.bActive) { return false; }
	if (World.GetTurnManager().GetCurrentTurn() < XWParams::Get<FReasonPoolParams>().InnerBarrierLiftYear) { return false; }
	LiftBarriers(World, EBarrierLiftReason::Time, false);
	return true;
}

void GetAwakeOnEarth(const FXWWorld& World, TArray<FGodHandle>& Out)
{
	Out.Reset();
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (God && !God->bIsPlayerGod && God->Presence == EGodPresence::Earth && God->State == EGodState::Outer) { Out.Add(H); }
	}
}

int32 CountAwakeOnEarth(const FXWWorld& World)
{
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	int32 N = 0;
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (God && !God->bIsPlayerGod && God->Presence == EGodPresence::Earth && God->State == EGodState::Outer) { ++N; }
	}
	return N;
}

void TickEndings(FXWWorld& World)
{
	if (World.bGameOver) { return; }
	const FReasonPoolParams& P = XWParams::Get<FReasonPoolParams>();
	auto End = [&World](FName Cause, EChronicleKind Kind, const FString& Who)
	{
		World.bGameOver = true;
		World.EndingCause = Cause;
		World.EndingWho = Who;
		World.EndingSlayer.Reset();
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.SubjectName = Who;
		XWChronicle::Note(World, MoveTemp(Entry));
		UE_LOG(LogXWCore, Display, TEXT("[XW.OuterGods] World's end: %s; game over"), *Cause.ToString());
	};
	// B0-5 犹格失智：理性（就是池子余额，`SyncPlayerGodReason` 刚同步过）低于理智线；不显示犹格理性的数（用户定）
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (!God || !God->bIsPlayerGod || God->IsLucid(P.SanityLine)) { continue; }
		LiftBarriers(World, EBarrierLiftReason::YogMadness, true);
		End(TEXT("YogMadness"), EChronicleKind::YogMadness, God->Name);
		return;
	}
	// B0-7 阿撒托斯苏醒：同时活在地上的外神到 WakeCount 位（消灭的、古神不算）
	if (P.WakeCount > 0 && CountAwakeOnEarth(World) >= P.WakeCount)
	{
		End(TEXT("AzathothWakes"), EChronicleKind::AzathothWakes, FString());
	}
}
namespace
{
	FRandomStream& OuterRng(FXWWorld& World) { return World.GetRandom(EXWRandom::OuterGods); }

	/** 能落地的一格：站得上去、不在隐藏带子里 */
	bool IsLandable(const FXWWorld& World, int32 Tile)
	{
		return World.GetGrid().IsValidIndex(Tile) && !World.GetMap().IsArenaTile(Tile) && XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams);
	}

	/** 随机一块陆地，离所有首都至少 `LandMinCapitalDistance`、离树根至少 `LandMinTreeDistance`；凑不到就放宽首都距离 */
	int32 PickLandTile(FXWWorld& World)
	{
		const FOuterArrivalParams& P = XWParams::Get<FOuterArrivalParams>();
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Capitals;
		World.GetCities().ForEachCity([&Capitals](FCityHandle, const FCity& C) { if (C.bIsCapital && C.CenterTile != INDEX_NONE) { Capitals.Add(C.CenterTile); } });
		const int32 Root = World.GetGenResult().TreeCenterTile;   // 树根中心（地图生成记的；没有就不限，不调亚当模块）
		FRandomStream& Rng = OuterRng(World);
		const int32 N = Grid.GetTileCount();
		if (N <= 0) { return INDEX_NONE; }
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (int32 Try = 0; Try < 400; ++Try)
			{
				const int32 T = Rng.RandRange(0, N - 1);
				if (!IsLandable(World, T)) { continue; }
				if (Root != INDEX_NONE && Grid.GetDistance(T, Root) < P.LandMinTreeDistance) { continue; }
				bool bFar = true;
				if (Pass == 0) { for (int32 C : Capitals) { if (Grid.GetDistance(T, C) < P.LandMinCapitalDistance) { bFar = false; break; } } }
				if (bFar) { return T; }
			}
		}
		return INDEX_NONE;
	}

	/** 某一格附近 Radius 以内随机一块能落地的格（螺旋取完洗牌；没有就 INDEX_NONE） */
	int32 PickNear(FXWWorld& World, int32 Center, int32 Radius)
	{
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Center, Radius, Disk);
		TArray<int32> Ok;
		for (int32 T : Disk) { if (IsLandable(World, T)) { Ok.Add(T); } }
		return Ok.Num() > 0 ? Ok[OuterRng(World).RandRange(0, Ok.Num() - 1)] : INDEX_NONE;
	}

	void NoteGod(FXWWorld& World, EChronicleKind Kind, const FGod& God, const FString& Other, int32 Tile, int32 Count = 0)
	{
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.SubjectName = God.Name;
		Entry.OtherName = Other;
		Entry.Tile = Tile;
		Entry.Count = Count;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	/** 外层外的外神里排下一位：还在场外、活着的，星空谱离原点最近的（同距按句柄）；没有了返回空 */
	FGodHandle PickNext(const FXWWorld& World)
	{
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		FGodHandle Best;
		float BestD = MAX_flt;
		for (FGodHandle H : Gods)
		{
			const FGod* G = World.GetGods().Find(H);
			if (!G || !G->IsBeyondOuter() || !G->IsAlive() || G->Presence != EGodPresence::Beyond) { continue; }
			const float D = G->GetPantheonDistance();
			if (D < BestD) { BestD = D; Best = H; }
		}
		return Best;
	}

	/** 6 位都来过了：再来一批（同名，强度按批次上浮；星空谱坐标重新随机，外神随机流） */
	void SpawnRound(FXWWorld& World, int32 Round)
	{
		const FOuterArrivalParams& P = XWParams::Get<FOuterArrivalParams>();
		const float Scale = FMath::Pow(FMath::Max(1.0f, P.RoundStrengthPct) / 100.0f, (float)FMath::Max(0, Round - 1));
		FRandomStream& Rng = OuterRng(World);
		for (const FOuterGodDef& Def : GetBeyondDefs())
		{
			FGod God;
			FString Short = Def.Id.ToString();
			Short.RemoveFromStart(TEXT("Outer."));
			God.Name = XWText::Str(*FString::Printf(TEXT("OuterGods.%s.Name"), *Short));
			God.State = EGodState::Outer;
			God.Presence = EGodPresence::Beyond;
			God.Divinity = Def.Strength * Scale * P.DivinityPerStrength;
			God.BaseCap = God.Divinity;
			God.OuterId = Def.Id;
			God.OuterRound = Round;
			God.PantheonPosition = FVector(Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-1.0f, 1.0f)).GetSafeNormal(KINDA_SMALL_NUMBER, FVector(1.0f, 0.0f, 0.0f))
				* Rng.FRandRange(World.OuterGodParams.OffstageMinStartDistance, World.OuterGodParams.OffstageMaxStartDistance);
			World.GetGods().AddGod(MoveTemp(God));
		}
	}

	/** 内层撤去那一刻（B9-2）：有理智的古神各缠一位星空谱上离它最近的旧日；没被缠住的旧日降临到它文明首都附近 */
	void OnInnerLifted(FXWWorld& World)
	{
		const FReasonPoolParams& RP = XWParams::Get<FReasonPoolParams>();
		const FOuterArrivalParams& P = XWParams::Get<FOuterArrivalParams>();
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		TArray<FGodHandle> OldOnes;
		for (FGodHandle H : Gods)
		{
			const FGod* G = World.GetGods().Find(H);
			if (G && G->IsAlive() && !G->bIsPlayerGod && !G->IsBeyondOuter() && G->State == EGodState::Outer && G->Presence == EGodPresence::Star) { OldOnes.Add(H); }
		}
		for (FGodHandle H : Gods)
		{
			FGod* E = World.GetGods().Find(H);
			if (!E || !E->IsAlive() || E->bIsPlayerGod || E->IsBeyondOuter() || E->State != EGodState::Elder || !E->IsLucid(RP.SanityLine) || OldOnes.Num() == 0) { continue; }
			int32 Best = INDEX_NONE;
			float BestD = MAX_flt;
			for (int32 I = 0; I < OldOnes.Num(); ++I)
			{
				const FGod* O = World.GetGods().Find(OldOnes[I]);
				const float D = O ? FVector::Dist(O->PantheonPosition, E->PantheonPosition) : MAX_flt;
				if (D < BestD) { BestD = D; Best = I; }
			}
			if (Best == INDEX_NONE) { continue; }
			E->Binding = OldOnes[Best];
			const FGod* O = World.GetGods().Find(OldOnes[Best]);
			NoteGod(World, EChronicleKind::OldOneBound, *E, O ? O->Name : FString(), INDEX_NONE);
			OldOnes.RemoveAt(Best);   // 多出来的古神中立，不帮忙（世界构造第十三节第 4 条）
		}
		for (FGodHandle H : OldOnes)
		{
			FGod* O = World.GetGods().Find(H);
			if (!O) { continue; }
			int32 Tile = INDEX_NONE;
			TArray<FCityHandle> Cities;
			if (O->PrimaryBeliever.IsSet()) { World.GetCities().GetCitiesOf(O->PrimaryBeliever, Cities); }
			FCityHandle At;
			for (FCityHandle C : Cities) { const FCity* City = World.GetCities().Find(C); if (City && (City->bIsCapital || !At.IsSet())) { At = C; if (City->bIsCapital) { break; } } }
			if (const FCity* City = World.GetCities().Find(At)) { Tile = PickNear(World, City->CenterTile, P.OldOneDescendNearCapital); }
			if (Tile == INDEX_NONE) { Tile = PickLandTile(World); }
			O = World.GetGods().Find(H);
			if (!O) { continue; }
			O->Presence = EGodPresence::Earth;
			O->EarthTile = Tile;
			UE_LOG(LogXWCore, Log, TEXT("[XW.OuterGods] %s descends to tile %d"), *O->Name, Tile);
			NoteGod(World, EChronicleKind::OldOneDescended, *O, FString(), Tile);
		}
	}

	/** 某一格 Radius 以内的城（按离得近排，同距按句柄），最多 Max 座 */
	void CitiesNear(const FXWWorld& World, int32 Center, int32 Radius, int32 Max, TArray<FCityHandle>& Out)
	{
		Out.Reset();
		if (Center == INDEX_NONE || Max <= 0) { return; }
		TArray<TPair<int32, FCityHandle>> Found;
		World.GetCities().ForEachCity([&](FCityHandle H, const FCity& C)
		{
			if (C.CenterTile == INDEX_NONE) { return; }
			const int32 D = World.GetGrid().GetDistance(Center, C.CenterTile);
			if (D <= Radius) { Found.Emplace(D, H); }
		});
		Found.StableSort([](const TPair<int32, FCityHandle>& A, const TPair<int32, FCityHandle>& B) { return A.Key < B.Key; });
		for (int32 I = 0; I < Found.Num() && Out.Num() < Max; ++I) { Out.Add(Found[I].Value); }
	}

	void Burn(FXWWorld& World, FCityHandle CityHandle)
	{
		const FOuterArrivalParams& P = XWParams::Get<FOuterArrivalParams>();
		FRandomStream& Rng = OuterRng(World);
		for (int32 B = 0; B < P.BurnBuildingsPerYear; ++B)   // 毁楼：降一级，一级的拆掉；宫殿不烧
		{
			TArray<FDistrictHandle> Ds;
			World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
			Ds.RemoveAll([&World](FDistrictHandle D) { const FDistrict* X = World.GetDistricts().Find(D); return !X || X->Building == XWBuildingTiles::GetPalaceId(); });
			if (Ds.Num() == 0) { break; }
			World.GetDistricts().Downgrade(Ds[Rng.RandRange(0, Ds.Num() - 1)]);
		}
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FPersonHandle King = XWGovernor::GetMonarch(World, City->Civilization);
		TArray<FPersonHandle> Mortals;
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* X = World.GetEntities().FindPerson(H);
			if (X && !X->IsMonster() && X->Rank == ESequenceRank::Mortal && H != King && !X->bProtagonist) { Mortals.Add(H); }
		}
		const int32 Dead = FMath::Min(Mortals.Num(), FMath::CeilToInt(Mortals.Num() * P.BurnDeathPct / 100.0f));
		for (int32 I = 0; I < Dead; ++I)
		{
			const int32 Pick = Rng.RandRange(0, Mortals.Num() - 1);
			World.KillPerson(Mortals[Pick], FPersonHandle(), TEXT("OuterGod"));
			Mortals.RemoveAtSwap(Pick);
		}
	}

	void Madden(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const TArray<FPersonHandle> People = City->Citizens;
		const float Terror = XWParams::Get<FOuterArrivalParams>().MadnessTerror;
		for (FPersonHandle H : People) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), Terror, TEXT("OuterGod")); }
	}

	void SpawnAround(FXWWorld& World, int32 Center, int32 Radius, FName Species, int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			for (int32 Try = 0; Try < 8; ++Try)
			{
				const int32 T = PickNear(World, Center, Radius);
				if (T == INDEX_NONE) { return; }
				if (XWMonsters::Spawn(World, Species, T).IsSet()) { break; }
			}
		}
	}
}

int32 Land(FXWWorld& World, FGodHandle Handle, int32 PreferredTile)
{
	FGod* God = World.GetGods().Find(Handle);
	if (!God || !God->IsBeyondOuter() || !God->IsAlive() || God->Presence != EGodPresence::Beyond) { return INDEX_NONE; }
	// 征兆那年挑好的格（C3-9）还能落就用它，不能落了（这些年里变了）再随机挑
	const int32 Tile = IsLandable(World, PreferredTile) ? PreferredTile : PickLandTile(World);
	if (Tile == INDEX_NONE) { return INDEX_NONE; }
	God = World.GetGods().Find(Handle);
	God->Presence = EGodPresence::Earth;
	God->EarthTile = Tile;
	UE_LOG(LogXWCore, Log, TEXT("[XW.OuterGods] Turn %d: %s lands on tile %d"), World.GetCurrentTurn(), *God->Name, Tile);
	NoteGod(World, EChronicleKind::OuterLanded, *God, FString(), Tile);
	return Tile;
}

int32 TickArrivals(FXWWorld& World)
{
	FOuterArrivals& Q = World.OuterArrivals;
	const FYogBarrier& Barrier = World.YogBarrier;
	if (!Barrier.bOuterOpen || World.bGameOver) { return 0; }
	const FOuterArrivalParams& P = XWParams::Get<FOuterArrivalParams>();
	const int32 Now = World.GetCurrentTurn();
	auto Schedule = [&World, &Q, &P](int32 From)
	{
		Q.Next = PickNext(World);
		if (!Q.Next.IsSet())
		{
			++Q.Round;   // 6 位都来过了、莎布还在：再来一批（汇总第 38 条）
			SpawnRound(World, Q.Round);
			Q.Next = PickNext(World);
		}
		Q.NextTurn = From + FMath::Max(1, P.ArriveEveryYears);
		Q.bOmenNoted = false;
		Q.NextTile = INDEX_NONE;
	};
	if (Q.NextTurn == INDEX_NONE) { Schedule(FMath::Max(0, Barrier.LiftedTurn)); }
	int32 Landed = 0;
	if (Now >= Q.NextTurn)
	{
		if (Land(World, Q.Next, Q.NextTile) != INDEX_NONE) { ++Landed; }
		Schedule(Now);
	}
	if (!Q.bOmenNoted)   // 征兆：落地前几年天上的光痕变了，记一条编年史（观天台、回合报告以后读同一个状态）
	{
		const FGod* G = World.GetGods().Find(Q.Next);
		const FOuterGodDef* Def = G ? FindBeyondDef(G->OuterId) : nullptr;
		const int32 Omen = Def && Def->OmenYears > 0 ? Def->OmenYears : P.OmenYearsDefault;
		if (G && Q.NextTurn - Now <= Omen)
		{
			NoteGod(World, EChronicleKind::OuterOmen, *G, FString(), INDEX_NONE, Q.NextTurn - Now);
			Q.bOmenNoted = true;
			Q.NextTile = PickLandTile(World);   // 落地格这时就挑好，征兆画在那里（C3-9）
		}
	}
	return Landed;
}

int32 GetOmenTile(const FXWWorld& World)
{
	const FOuterArrivals& Q = World.OuterArrivals;
	if (!Q.bOmenNoted || Q.NextTurn == INDEX_NONE || World.GetCurrentTurn() >= Q.NextTurn || World.bGameOver) { return INDEX_NONE; }
	const FGod* G = World.GetGods().Find(Q.Next);
	if (!G || !G->IsAlive() || G->Presence != EGodPresence::Beyond) { return INDEX_NONE; }
	return World.GetGrid().IsValidIndex(Q.NextTile) ? Q.NextTile : INDEX_NONE;
}

void TickHarm(FXWWorld& World)
{
	const FOuterArrivalParams& P = XWParams::Get<FOuterArrivalParams>();
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle H : Gods)
	{
		const FGod* G = World.GetGods().Find(H);
		if (!G || !G->IsAlive() || G->bIsPlayerGod || G->Presence != EGodPresence::Earth || G->EarthTile == INDEX_NONE) { continue; }
		const int32 At = G->EarthTile;
		const FOuterGodDef* Def = G->IsBeyondOuter() ? FindBeyondDef(G->OuterId) : nullptr;
		const EOuterHarm Harm = Def ? Def->Harm : EOuterHarm::Disaster;   // 降临的旧日：唤醒灾害（自定）
		const int32 Radius = Def ? Def->Radius : P.OldOneHarmRadius;
		const int32 PerYear = Def ? Def->PerYear : P.OldOneHarmPerYear;
		if (Harm == EOuterHarm::Spawn)
		{
			SpawnAround(World, At, Radius, Def ? Def->SpawnSpecies : NAME_None, PerYear);
			continue;
		}
		TArray<FCityHandle> Cities;
		CitiesNear(World, At, Radius, PerYear, Cities);
		for (FCityHandle C : Cities)
		{
			switch (Harm)
			{
			case EOuterHarm::Disaster:
				if (!XWDisasters::Strike(World, C, EDisasterKind::Flood)) { XWDisasters::Strike(World, C, EDisasterKind::Drought); }
				break;
			case EOuterHarm::Burn:    Burn(World, C); break;
			case EOuterHarm::Madness: Madden(World, C); break;
			default: break;
			}
		}
	}
}


} // namespace XWOuterGods
