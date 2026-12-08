// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Exploration.h"
#include "World/ExplorationContent.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/Personality.h"
#include "Entity/SequenceTable.h"
#include "World/Sequence.h"
#include "World/SequencePromotion.h"
#include "World/Spatial.h"
#include "Core/XWDiag.h"
#include "Hex/HexGrid.h"
#include "Movement/MovementRules.h"
#include "Progress/CivilizationProgress.h"
#include "World/Adam.h"
#include "World/Aging.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Disasters.h"
#include "World/Errands.h"
#include "World/Gaze.h"
#include "World/Holdings.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"
#include "World/Modifiers.h"
#include "World/MoveOrders.h"
#include "World/Morale.h"
#include "World/NeutralSkillPool.h"
#include "World/ReasonPool.h"
#include "World/ResourceTypes.h"
#include "World/SkillResearch.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/WorldMap.h"
#include "World/YogAbilities.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWLog.h"

const TCHAR* GetExploreSiteKindId(EExploreSiteKind Kind)
{
	switch (Kind)
	{
	case EExploreSiteKind::Wonder: return TEXT("Wonder");
	default:                       return TEXT("?");
	}
}

const TCHAR* GetExploreSiteKindName(EExploreSiteKind Kind)
{
	return XWText::Ptr(*(FString(TEXT("Enum.EExploreSiteKind.")) + GetExploreSiteKindId(Kind)));
}

const TCHAR* GetExploreResultId(EExploreResult Result)
{
	switch (Result)
	{
	case EExploreResult::Ok:               return TEXT("Ok");
	case EExploreResult::NoPerson:         return TEXT("NoPerson");
	case EExploreResult::NotAMap:          return TEXT("NotAMap");
	case EExploreResult::NotYourMap:       return TEXT("NotYourMap");
	case EExploreResult::NotOnSite:        return TEXT("NotOnSite");
	case EExploreResult::AlreadyExploring: return TEXT("AlreadyExploring");
	default:                               return TEXT("?");
	}
}

const TCHAR* GetExploreResultName(EExploreResult Result)
{
	return XWText::Ptr(*(FString(TEXT("Enum.EExploreResult.")) + GetExploreResultId(Result)));
}

const TCHAR* GetExploreSiteResultId(EExploreSiteResult Result)
{
	switch (Result)
	{
	case EExploreSiteResult::Ok:                  return TEXT("Ok");
	case EExploreSiteResult::NoSite:              return TEXT("NoSite");
	case EExploreSiteResult::Unknown:             return TEXT("Unknown");
	case EExploreSiteResult::Done:                return TEXT("Done");
	case EExploreSiteResult::Busy:                return TEXT("Busy");
	case EExploreSiteResult::NoPeople:            return TEXT("NoPeople");
	case EExploreSiteResult::InvalidPerson:       return TEXT("InvalidPerson");
	case EExploreSiteResult::NotSameCivilization: return TEXT("NotSameCivilization");
	case EExploreSiteResult::Unreachable:         return TEXT("Unreachable");
	default:                                      return TEXT("?");
	}
}

const TCHAR* GetExploreSiteResultName(EExploreSiteResult Result)
{
	return XWText::Ptr(*(FString(TEXT("Enum.EExploreSiteResult.")) + GetExploreSiteResultId(Result)));
}

namespace
{
	const FName ExploreErrandKind(TEXT("Explore"));

	const FFallenLeafParams& LeafParams() { return XWParams::Get<FFallenLeafParams>(); }

	// --- 落叶之地的种类表 -------------------------------------------------------

	/** `FallenLeafKinds.csv` 一行再加上投放条件（地形 / 地貌 / 起伏：写了才限） */
	struct FLeafKindRow
	{
		FFallenLeafKindDef Def;
		TArray<ETerrainType> Terrains;
		TArray<EFeatureType> Features;
		TArray<EElevationType> Elevations;
	};

	TArray<FLeafKindRow>& LeafRows() { static TArray<FLeafKindRow> T; return T; }
	bool& LeafLoaded() { static bool b = false; return b; }

	void LoadLeafKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("Attributes"),
			TEXT("TierShift"), TEXT("FailDivinity"), TEXT("LostChance"), TEXT("Water") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("FallenLeafKinds.csv"), Required, T, OutErrors);
		TArray<FLeafKindRow> Out;
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FLeafKindRow R;
			R.Def.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (R.Def.Id.IsNone() || Ids.Contains(R.Def.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *R.Def.Id.ToString())); }
			R.Def.DisplayName = XWData::Text(TEXT("FallenLeafKinds"), R.Def.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Terrains"), &GetTerrainId, R.Terrains, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Features"), &GetFeatureId, R.Features, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Elevations"), &GetElevationId, R.Elevations, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Attributes"), &GetAttributeId, R.Def.Attributes, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("TierShift")), R.Def.TierShift, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("FailDivinity")), R.Def.FailDivinity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("LostChance")), R.Def.LostChance, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Water")), R.Def.bWater, OutErrors);
			if (R.Def.Attributes.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Attributes")) + TEXT(" needs at least one attribute")); }
			if (OutErrors.Num() == Before) { Ids.Add(R.Def.Id); Out.Add(MoveTemp(R)); }
		}
		LeafRows() = MoveTemp(Out);
		LeafLoaded() = true;
	}

	/** 敕令「差遣·探索」的关卡：Tile 上是本国发现了的探索点、没人在探、没探完，队伍合规（敕令那边不回头调探索） */
	bool GateExploreEdict(const FXWWorld& World, const FXWCommand& C, FCommandResult& OutFail)
	{
		if (C.Verb != ECommandVerb::IssueEdict || C.Id != TEXT("Explore")) { return true; }
		const FExploreSite* Site = XWExploration::FindSiteAt(World, C.Tile);
		const EExploreSiteResult R = XWExploration::CanStart(World, Site ? Site->Id : INDEX_NONE, C.Actor, C.People);
		if (R == EExploreSiteResult::Ok) { return true; }
		OutFail.bOk = false;
		OutFail.Code = GetExploreSiteResultId(R);
		OutFail.Text = GetExploreSiteResultName(R);
		return false;
	}
	FXWCommandGateRegistrar GExploreEdictGate(&GateExploreEdict, nullptr);

	bool GuardianStays(const FXWWorld& World, FPersonHandle Monster) { return XWExploration::IsGuardian(World, Monster); }
	FXWMonsterStationaryRegistrar GGuardianStays(&GuardianStays);   // 守卫不走动、只打射程内（怪物不回头调探索）

	FXWDataTableRegistrar GLeafKindTable(TEXT("FallenLeafKinds"), [](TArray<FString>& OutErrors) { LoadLeafKinds(OutErrors); });

	// --- 落叶按离树几格分圈（`LeafRings.csv`） ---------------------

	/** 一圈：到离树几格（含）、这一圈每格被挑中的权重、落在这一圈的难度 */
	struct FLeafRing
	{
		int32 MaxDistance = 0;
		float TileWeight = 0.0f;
		int32 Difficulty = 1;
	};

	TArray<FLeafRing>& RingRows() { static TArray<FLeafRing> T; return T; }
	bool& RingLoaded() { static bool b = false; return b; }

	void LoadLeafRings(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("MaxDistance"), TEXT("TileWeight"), TEXT("Difficulty") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("LeafRings.csv"), Required, T, OutErrors);
		TArray<FLeafRing> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FLeafRing R;
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("MaxDistance")), R.MaxDistance, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("TileWeight")), R.TileWeight, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Difficulty")), R.Difficulty, OutErrors);
			if (Out.Num() > 0 && R.MaxDistance <= Out.Last().MaxDistance) { OutErrors.Add(T.Where(Row, TEXT("MaxDistance")) + TEXT(" must grow from row to row (near to far)")); }
			if (R.TileWeight < 0.0f) { OutErrors.Add(T.Where(Row, TEXT("TileWeight")) + TEXT(" must not be negative")); }
			if (R.Difficulty < 1 || R.Difficulty > 4) { OutErrors.Add(T.Where(Row, TEXT("Difficulty")) + TEXT(" must be 1 ~ 4")); }
			if (OutErrors.Num() == Before) { Out.Add(R); }
		}
		if (Out.Num() == 0) { OutErrors.Add(TEXT("LeafRings.csv needs at least one ring")); }
		RingRows() = MoveTemp(Out);
		RingLoaded() = true;
	}
	FXWDataTableRegistrar GLeafRingTable(TEXT("LeafRings"), [](TArray<FString>& OutErrors) { LoadLeafRings(OutErrors); });

	/** 离树 Distance 格落在哪一圈；比最后一圈还远算最后一圈；表空返回空 */
	const FLeafRing* RingAt(int32 Distance)
	{
		if (!RingLoaded()) { TArray<FString> Errors; LoadLeafRings(Errors); XWData::LogErrors(TEXT("LeafRings"), Errors); }
		for (const FLeafRing& R : RingRows()) { if (Distance <= R.MaxDistance) { return &R; } }
		return RingRows().Num() > 0 ? &RingRows().Last() : nullptr;
	}

	/** 离理性之树投影中心（树根中心那一格）几格；没有树根取地图正中（`XWAdam::FindTreeRootTile`） */
	int32 TreeDistance(const FXWWorld& World, int32 Tile)
	{
		const int32 Center = XWAdam::FindTreeRootTile(World);
		return Center == INDEX_NONE ? 0 : World.GetGrid().GetDistance(Tile, Center);
	}
	FXWTextRefreshRegistrar GLeafKindText([]()
	{
		for (FLeafKindRow& R : LeafRows()) { R.Def.DisplayName = XWData::Text(TEXT("FallenLeafKinds"), R.Def.Id.ToString(), TEXT("Name")); }
	});

	const TArray<FLeafKindRow>& Leaves()
	{
		if (!LeafLoaded()) { TArray<FString> Errors; LoadLeafKinds(Errors); XWData::LogErrors(TEXT("FallenLeafKinds"), Errors); }
		return LeafRows();
	}

	// --- 小工具 -----------------------------------------------------------------

	FExploreSite* FindSiteMutable(FXWWorld& World, int32 Id)
	{
		return World.Exploration.Sites.FindByPredicate([Id](const FExploreSite& S) { return S.Id == Id; });
	}

	float RollFraction(FXWWorld& World)
	{
		return World.DebugExploreRoll >= 0.0f ? World.DebugExploreRoll : World.GetRandom(EXWRandom::Exploration).FRand();
	}

	/** 这个人的几项四维的平均 */
	float AttributeAverage(const FPerson& P, const TArray<EAttribute>& Attributes)
	{
		if (Attributes.Num() == 0) { return 0.0f; }
		float Sum = 0.0f;
		for (EAttribute A : Attributes) { Sum += P.GetEffectiveAttribute(A); }
		return Sum / Attributes.Num();
	}

	/** 首都库放不放得下一件 */
	bool HasRoom(const FXWWorld& World, FCityHandle City)
	{
		if (!City.IsSet()) { return false; }
		const FItemLocation Where = FItemLocation::InCity(City);
		const int32 Capacity = XWItems::GetCapacity(World, Where);
		return Capacity < 0 || XWItems::GetUsedSlots(World, Where) < Capacity;
	}

	/** 首都库里最少的那种安抚物（同样少按表序），跳过 Exclude 里的；种类表空时返回 NAME_None */
	FName PickScarceKind(const FXWWorld& World, FCityHandle Capital, const TArray<FName>& Exclude)
	{
		TMap<FName, int32> Have;
		if (Capital.IsSet())
		{
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, Capital, Stock);
			for (FItemHandle H : Stock) { if (const FItemInstance* It = World.Items.Find(H)) { ++Have.FindOrAdd(It->DefId); } }
		}
		FName Best;
		int32 BestCount = MAX_int32;
		for (const FAppeasementKindDef& D : XWAppeasementKinds::GetAll())
		{
			if (Exclude.Contains(D.Id)) { continue; }
			const int32 N = Have.FindRef(D.Id);
			if (N < BestCount) { Best = D.Id; BestCount = N; }
		}
		return Best;
	}

	/** 一件安抚物：凝固的理性从犹格池划走（守恒），进首都库，放不下就留在那一格；Kind 空 = 看那一格的地形 */
	FItemHandle GiveAppeasement(FXWWorld& World, FCivilizationHandle Civ, int32 Tile, EAppeasementTier Tier, FName Kind = NAME_None)
	{
		if (Kind.IsNone()) { Kind = XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Tile)); }
		if (Kind.IsNone()) { Kind = FName(TEXT("Appeasement.Generic")); }
		FItemInstance Item = XWAppeasement::MakeAtTier(Kind, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		const bool bRoom = HasRoom(World, Capital);
		return XWItems::PlaceInstance(World, MoveTemp(Item), bRoom ? FItemLocation::InCity(Capital) : FItemLocation::OnTile(Tile));
	}

	/** 落叶之地的难度：按离树几格落在哪一圈（`LeafRings.csv`，越近越难） */
	int32 LeafDifficultyAt(const FXWWorld& World, int32 Tile)
	{
		const FLeafRing* Ring = RingAt(TreeDistance(World, Tile));
		return Ring ? FMath::Clamp(Ring->Difficulty, 1, 4) : 1;
	}

	bool LeafTaken(const FXWWorld& World, int32 Tile)
	{
		return World.Exploration.Leaves.ContainsByPredicate([Tile](const FLeafSite& S) { return S.Tile == Tile; })
			|| World.Exploration.Sites.ContainsByPredicate([Tile](const FExploreSite& S) { return S.Tile == Tile; });
	}

	/** 放一处落叶之地（不出图）；返回下标 */
	int32 PlaceLeaf(FXWWorld& World, int32 Tile, FName Kind, int32 Difficulty)
	{
		FLeafSite Site;
		Site.Tile = Tile;
		Site.Kind = Kind.IsNone() ? XWExploration::GetLeafKindAt(World, Tile) : Kind;
		Site.Difficulty = Difficulty > 0 ? FMath::Clamp(Difficulty, 1, 4) : LeafDifficultyAt(World, Tile);
		if (Site.Kind.IsNone()) { return INDEX_NONE; }
		return World.Exploration.Leaves.Add(Site);
	}

	// --- 事件 -------------------------------------------------------------------

	void NoteLeaf(FXWWorld& World, FPersonHandle Explorer, int32 Tile, int32 Got, const FString& What)
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::ExploreDone;
		E.Person = Explorer;
		E.Tile = Tile;
		E.Count = Got;
		E.OtherName = What;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 和守卫打的结果：Count 0 打输 · 2 打赢（剧情「TrialCleared」听 2） */
	void NoteTrial(FXWWorld& World, const FExploreSite& Site, FPersonHandle Leader, int32 Count, const FString& What)
	{
		const FPerson* P = World.GetEntities().FindPerson(Leader);
		FWorldEvent E;
		E.Kind = EWorldEventKind::TrialDone;
		E.Person = Leader;
		E.Civ = P ? P->Civilization : FCivilizationHandle();
		E.Id = Site.Landmark.IsNone() ? Site.Template : Site.Landmark;
		E.Tile = Site.Tile;
		E.Count = Count;
		E.Amount = static_cast<float>(Site.Id);
		E.OtherName = What;
		XWEvents::Note(World, MoveTemp(E));
	}

	// --- 隐藏带子里的战场 -------------------

	/** 救亚当那一处：树根当一处神迹类的探索点，对手是亚当的看护者；模板不进表（不让神迹挑到它） */
	const FName AdamPrisonTemplate(TEXT("Adam.Prison"));

	bool IsAdamSite(const FExploreSite& Site) { return Site.Template == AdamPrisonTemplate; }

	/** 亚当还关着、树根在、还没有这一处：在树根中心补一处，看护者记成这一处的守卫（估打不打得过、开打时搬进战场都读它） */
	void EnsureAdamSite(FXWWorld& World)
	{
		if (!XWAdam::IsCaged(World) || World.Exploration.Sites.ContainsByPredicate([](const FExploreSite& S) { return IsAdamSite(S); })) { return; }
		const int32 Root = XWAdam::FindTreeRootTile(World);
		if (Root == INDEX_NONE) { return; }
		FExploreSite S;
		S.Id = World.Exploration.NextId++;
		S.Kind = EExploreSiteKind::Wonder;
		S.Template = AdamPrisonTemplate;
		S.Tile = Root;
		S.Difficulty = 5;
		for (FPersonHandle G : World.AdamState.Guardians) { if (const FPerson* P = World.GetEntities().FindPerson(G); P && P->IsStanding()) { S.Guardians.Add(G); } }
		World.Exploration.Sites.Add(MoveTemp(S));
	}

	/** 一片战场的范围：离中心这么多格以内、带子里不是深渊的格（战场半径 3，彼此隔 8 格，4 不会碰到别的片） */
	const int32 ArenaReach = 4;

	bool InArena(const FXWWorld& World, int32 Center, int32 Tile)
	{
		const FWorldMap& Map = World.GetMap();
		return Center != INDEX_NONE && Map.IsArenaTile(Tile) && !Map.GetTile(Tile).bVoid && World.GetGrid().GetDistance(Center, Tile) <= ArenaReach;
	}

	/** 带子里每一片战场的中心：不是深渊的格连成一片，取离片里最远那一格最近的（格号序，确定） */
	void GetArenaCenters(const FXWWorld& World, TArray<int32>& Out)
	{
		Out.Reset();
		const FWorldMap& Map = World.GetMap();
		const FHexGrid& G = Map.GetGrid();
		if (Map.GetArenaRows() <= 0) { return; }
		TSet<int32> Seen;
		for (int32 T = Map.GetMainHeight() * G.GetWidth(); T < G.GetTileCount(); ++T)
		{
			if (!Map.IsArenaTile(T) || Map.GetTile(T).bVoid || Seen.Contains(T)) { continue; }
			TArray<int32> Plot;
			TArray<int32> Stack = { T };
			Seen.Add(T);
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop();
				Plot.Add(X);
				TArray<int32> Nb;
				G.GetNeighbors(X, Nb);
				for (int32 N : Nb)
				{
					if (N != INDEX_NONE && !Seen.Contains(N) && Map.IsArenaTile(N) && !Map.GetTile(N).bVoid) { Seen.Add(N); Stack.Add(N); }
				}
			}
			Plot.Sort();
			int32 Best = INDEX_NONE, BestFar = MAX_int32;
			for (int32 A : Plot)
			{
				int32 Far = 0;
				for (int32 B : Plot) { Far = FMath::Max(Far, G.GetDistance(A, B)); }
				if (Far < BestFar) { BestFar = Far; Best = A; }
			}
			Out.Add(Best);
		}
	}

	/** 挑一片空的战场：别的神迹没占着、上面没人 */
	int32 PickArena(const FXWWorld& World)
	{
		TArray<int32> Centers;
		GetArenaCenters(World, Centers);
		for (int32 C : Centers)
		{
			if (World.Exploration.Sites.ContainsByPredicate([C](const FExploreSite& S) { return S.ArenaCenter == C && !S.bDone; })) { continue; }
			TArray<int32> Disk;
			World.GetGrid().GetSpiral(C, ArenaReach, Disk);
			if (Disk.ContainsByPredicate([&World](int32 T) { return World.GetOccupancy().IsOccupied(T); })) { continue; }
			return C;
		}
		return INDEX_NONE;
	}

	/** 把一个人放到 Anchor 周围 MinR ~ MaxR 格里第一个站得下的格（螺旋序，确定）；Filter 挡掉不要的格 */
	template <typename FFilter>
	bool PlaceAround(FXWWorld& World, FPersonHandle H, int32 Anchor, int32 MinR, int32 MaxR, FFilter Filter)
	{
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Anchor, MaxR, Disk);
		for (int32 T : Disk)
		{
			if (T == INDEX_NONE || World.GetGrid().GetDistance(Anchor, T) < MinR || !Filter(T)) { continue; }
			if (XWMovement::PlacePersonAt(World, H, T))
			{
				if (FPerson* P = World.GetEntities().FindPerson(H)) { P->MoveGoal = INDEX_NONE; }
				return true;
			}
		}
		return false;
	}

	// --- 小队 -------------------------------------------------------------------

	/** 这一处的差事里还活着的人（队长在前） */
	void GetTeam(const FXWWorld& World, const FExploreSite& Site, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		if (!E) { return; }
		if (World.GetEntities().FindPerson(E->Leader)) { Out.Add(E->Leader); }
		for (FPersonHandle M : E->Members) { if (World.GetEntities().FindPerson(M)) { Out.Add(M); } }
	}

	/** 站在这一处上或挨着、还站着的队员 */
	void GetPresent(const FXWWorld& World, const FExploreSite& Site, TArray<FPersonHandle>& Out)
	{
		TArray<FPersonHandle> Team;
		GetTeam(World, Site, Team);
		Out.Reset();
		for (FPersonHandle H : Team)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsOnMap() || !P->IsStanding()) { continue; }
			const bool bThere = Site.FightSince != INDEX_NONE && Site.ArenaCenter != INDEX_NONE ? InArena(World, Site.ArenaCenter, P->TileIndex) : XWExploration::IsAt(World, Site, P->TileIndex);   // 在战场里打的看战场
			if (bThere) { Out.Add(H); }
		}
	}

	FPersonHandle LeaderOf(const FXWWorld& World, const FExploreSite& Site)
	{
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		return E ? E->Leader : FPersonHandle();
	}

	FCivilizationHandle CivOfRun(const FXWWorld& World, const FExploreSite& Site)
	{
		const FPerson* P = World.GetEntities().FindPerson(LeaderOf(World, Site));
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 去哪一格：能站的话就站在那一处上，不能（神迹不可通行、有人站着）就挑旁边离他最近的一格 */
	int32 ApproachTile(const FXWWorld& World, const FExploreSite& Site, FPersonHandle Who)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P) { return INDEX_NONE; }
		if (XWMovement::CanStandAt(World, Who, Site.Tile) && XWMovement::IsStandable(World.GetMap(), Site.Tile, XWMovement::GetMovementParamsFor(World, Who))) { return Site.Tile; }
		int32 Best = INDEX_NONE;
		for (int32 R = 1; R <= 2 && Best == INDEX_NONE; ++R)   // 挨着站不下（树根四周是断崖）再往外一圈
		{
			TArray<int32> Ring;
			World.GetGrid().GetRing(Site.Tile, R, Ring);
			int32 BestD = MAX_int32;
			for (int32 T : Ring)   // 环序：确定
			{
				if (T == INDEX_NONE || !XWMovement::CanStandAt(World, Who, T) || !XWMovement::IsStandable(World.GetMap(), T, XWMovement::GetMovementParamsFor(World, Who)) || !XWExploration::IsAt(World, Site, T)) { continue; }
				const int32 D = P->IsOnMap() ? World.GetGrid().GetDistance(P->TileIndex, T) : 0;
				if (D < BestD) { BestD = D; Best = T; }
			}
		}
		return Best;
	}

	// --- 一处的流程 -------------------------------------------------------------

	void EndRun(FXWWorld& World, FExploreSite& Site);

	/** 结羁绊（办成、撤回、到期都结）：全程同队活着回来的两两好感、信任 +；一起打过仗的再 +；有人死了在乎他的队员怨队长 */
	void SettleBonds(FXWWorld& World, const FExploreSite& Site, FPersonHandle Leader)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		TArray<FPersonHandle> Alive, Dead;
		for (FPersonHandle H : Site.Team) { (World.GetEntities().FindPerson(H) ? Alive : Dead).Add(H); }
		const FName Reason(TEXT("Explored"));
		for (int32 I = 0; I < Alive.Num(); ++I)
		{
			for (int32 J = 0; J < Alive.Num(); ++J)
			{
				if (I == J) { continue; }
				const FNetNode A = FNetNode::Of(Alive[I]), B = FNetNode::Of(Alive[J]);
				const bool bFought = Site.Fought.Contains(Alive[I]) && Site.Fought.Contains(Alive[J]);
				XWNetwork::Add(World, A, TEXT("Affection"), B, P.BondAffection + (bFought ? P.BondFought : 0.0f), Reason);
				XWNetwork::Add(World, A, TEXT("Trust"), B, P.BondTrust, Reason);
			}
		}
		if (!Leader.IsSet()) { return; }
		for (FPersonHandle Gone : Dead)
		{
			for (FPersonHandle H : Alive)
			{
				if (H == Leader || XWNetwork::Get(World, FNetNode::Of(H), TEXT("Affection"), FNetNode::Of(Gone)) < P.CareAffection) { continue; }
				XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(Leader), P.DeathHatred, TEXT("ExploreDeath"));
			}
		}
	}

	/** 有没有哪个文明已经有这张图纸（A 级起全局唯一：谁拿到了别人就拿不到） */
	bool AnyoneHasBlueprint(const FXWWorld& World, FName Skill)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(H);
			if (C && XWSkillResearch::HasBlueprint(*C, Skill)) { return true; }
		}
		return false;
	}

	/**
	 * 给本国 Count 条这一品级的构筑术式（直接会）：先给建图时留给这座神迹的那几条，不够从中立池里补
	 * （别的神迹留的、谁已经有了的不要）；返回给了几张
	 */
	int32 GiveBlueprints(FXWWorld& World, const FExploreSite& Site, const FErrand& E, FCivilizationHandle Civ, ESkillGrade Grade, int32 Count, TArray<FString>& OutText)
	{
		FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C || Count <= 0) { return 0; }
		TArray<FName> Picks;
		TSet<FName> Reserved;
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
		{
			for (FName Skill : Inst.RewardSkills)
			{
				const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
				if (Inst.DefId != Site.Landmark) { Reserved.Add(Skill); }
				else if (Def && Def->Grade == Grade && !AnyoneHasBlueprint(World, Skill)) { Picks.AddUnique(Skill); }
			}
		}
		TArray<const FNeutralSkillDef*> Pool;
		XWNeutralSkills::GetConverted(Grade, Pool);   // 表序：确定
		Pool.RemoveAll([&World, &Reserved, &Picks](const FNeutralSkillDef* S) { return Reserved.Contains(S->Id) || Picks.Contains(S->Id) || AnyoneHasBlueprint(World, S->Id); });
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
		while (Picks.Num() < Count && Pool.Num() > 0)
		{
			const int32 I = Stream.RandRange(0, Pool.Num() - 1);
			Picks.Add(Pool[I]->Id);
			Pool.RemoveAt(I);
		}
		int32 Given = 0;
		for (int32 I = 0; I < FMath::Min(Count, Picks.Num()); ++I)
		{
			const FNeutralSkillDef* Def = XWNeutralSkills::Find(Picks[I]);
			if (!Def || !XWSkillResearch::AddBlueprint(*C, Picks[I])) { continue; }
			XWErrands::AddReward(World, E.Id, Picks[I]);
			OutText.Add(XWText::Fmt(TEXT("Explore.Reward.Skill"), TEXT("Skill"), FText::FromString(Def->Name)));
			++Given;
		}
		return Given;
	}

	/**
	 * 打赢了的收获（按神迹表 `Reward`）：启示、灾厄、庇护给一条 S，丰饶、余辉给两条 A；
	 * S 一条都给不出（都被拿走了）就换成两条 A。不发安抚物、宝图、神性（安抚物只从落叶来）
	 */
	void GiveSiteRewards(FXWWorld& World, FExploreSite& Site, const FErrand& E, FCivilizationHandle Civ, TArray<FString>& OutText)
	{
		if (const FLandmarkDef* L = XWLandmarks::Find(Site.Landmark))
		{
			const bool bS = L->Reward == ELandmarkReward::OneS;
			if (!bS || GiveBlueprints(World, Site, E, Civ, ESkillGrade::S, 1, OutText) == 0)
			{
				GiveBlueprints(World, Site, E, Civ, ESkillGrade::A, 2, OutText);
			}
		}
		FChronicleEntry Entry;   // 编年史：神迹探完
		Entry.Kind = EChronicleKind::LandmarkCleared;
		Entry.Civ = Civ;
		Entry.Id = Site.Landmark;
		Entry.Tile = Site.Tile;
		if (const FLandmarkDef* L = XWLandmarks::Find(Site.Landmark)) { Entry.OtherName = L->DisplayName; }
		if (const FPerson* D = World.GetEntities().FindPerson(E.Delegate)) { Entry.AgentName = D->Name; }   // 机构经手派的：「某某奉命」
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	void EndRun(FXWWorld& World, FExploreSite& Site)
	{
		if (Site.ArenaCenter != INDEX_NONE)   // 在战场里的队员（倒下的也算）放回神迹旁边
		{
			TArray<FPersonHandle> Team = Site.Team;
			GetTeam(World, Site, Team);
			for (FPersonHandle M : Site.Team) { Team.AddUnique(M); }
			const int32 Radius = FMath::Max(1, XWExploration::GetParams().ArenaReturnRadius);
			for (FPersonHandle H : Team)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsOnMap() || !InArena(World, Site.ArenaCenter, P->TileIndex)) { continue; }
				const FWorldMap& Map = World.GetMap();
				auto Main = [&Map](int32 T) { return !Map.IsArenaTile(T); };
				if (!PlaceAround(World, H, Site.Tile, 0, Radius, Main)) { PlaceAround(World, H, Site.Tile, 0, Radius + 4, Main); }
			}
		}
		Site.Errand = INDEX_NONE;
		Site.FightSince = INDEX_NONE;
		Site.Fought.Reset();
		Site.Team.Reset();
	}

	/** 打赢：差事办成（评价照差事骨架）、发收获、结羁绊 */
	void Complete(FXWWorld& World, FExploreSite& Site)
	{
		const int32 ErrandId = Site.Errand;
		const FPersonHandle Leader = LeaderOf(World, Site);
		const FCivilizationHandle Civ = CivOfRun(World, Site);
		XWErrands::Finish(World, ErrandId, true);
		const FErrand* E = XWErrands::Find(World, ErrandId);
		Site.bDone = true;
		Site.DoneBy = Civ;
		const int32 Arena = Site.ArenaCenter;
		TArray<FString> Text;
		if (IsAdamSite(Site)) { if (Civ.IsSet()) { XWAdam::Free(World, Civ); } }   // 救亚当：看护者都倒了，亚当入那一国
		else if (E && Civ.IsSet()) { GiveSiteRewards(World, Site, *E, Civ, Text); }
		const FPerson* L = World.GetEntities().FindPerson(Leader);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] Exploration site %d (%s) won by %s, grade %s: %s"),
			Site.Id, *Site.Template.ToString(), L ? *L->Name : TEXT("?"), E ? GetErrandGradeId(E->Grade) : TEXT("?"), *FString::Join(Text, TEXT(" ")));
		NoteTrial(World, Site, Leader, 2, FString::Join(Text, TEXT(" ")));
		SettleBonds(World, Site, Leader);
		Site.ArenaCenter = Arena;
		EndRun(World, Site);
		Site.ArenaCenter = INDEX_NONE;   // 打下来了：战场放出来
	}

	/** 刷守卫：在这一处旁边刷一位（模板写的物种里挑档 = 难度的，没有就用写的；模板没写挑「守卫」那一档的）；上次打输了还在就不刷 */
	void SpawnGuardians(FXWWorld& World, FExploreSite& Site)
	{
		Site.Guardians.RemoveAll([&World](FPersonHandle H) { const FPerson* G = World.GetEntities().FindPerson(H); return !G || !G->IsStanding(); });
		if (Site.Guardians.Num() > 0) { return; }
		const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(Site.Template);
		TArray<FName> Pool;
		if (Tpl)
		{
			for (FName G : Tpl->Guardians) { if (const FMonsterDef* D = XWMonsters::Find(G); D && D->Tier == Site.Difficulty) { Pool.Add(G); } }
			if (Pool.Num() == 0) { Pool = Tpl->Guardians; }
		}
		if (Pool.Num() == 0)
		{
			for (const FMonsterDef& D : XWMonsters::GetAll()) { if (D.Habitat == EMonsterHabitat::Guardian && D.Tier == Site.Difficulty) { Pool.Add(D.Id); } }
		}
		if (Pool.Num() == 0) { return; }
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
		if (Site.ArenaCenter != INDEX_NONE)   // 单独一层：守卫在战场正中现身
		{
			const FPersonHandle G = XWMonsters::Spawn(World, Pool[Stream.RandRange(0, Pool.Num() - 1)], Site.ArenaCenter);
			if (G.IsSet()) { Site.Guardians.Add(G); }
			return;
		}
		TArray<int32> Ring;
		World.GetGrid().GetRing(Site.Tile, 1, Ring);
		for (int32 T : Ring)
		{
			if (T == INDEX_NONE || World.GetMap().GetTile(T).IsWater() != World.GetMap().GetTile(Site.Tile).IsWater()) { continue; }
			const FPersonHandle G = XWMonsters::Spawn(World, Pool[Stream.RandRange(0, Pool.Num() - 1)], T);
			if (G.IsSet()) { Site.Guardians.Add(G); break; }
		}
	}

	/** 打输：差事失败，守卫带着伤留着，羁绊照结 */
	void Lose(FXWWorld& World, FExploreSite& Site)
	{
		const FPersonHandle Leader = LeaderOf(World, Site);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] Exploration site %d: the team lost to the guardian"), Site.Id);
		NoteTrial(World, Site, Leader, 0, FString());
		XWErrands::Finish(World, Site.Errand, false);
		SettleBonds(World, Site, Leader);
		EndRun(World, Site);
	}

	/** 和守卫打：守卫都倒了 = 打赢；在场没人站着、或打满 `FightTurnsMax` 年 = 打输 */
	void TickFight(FXWWorld& World, FExploreSite& Site)
	{
		Site.Guardians.RemoveAll([&World](FPersonHandle H) { const FPerson* G = World.GetEntities().FindPerson(H); return !G || !G->IsStanding(); });
		if (Site.Guardians.Num() == 0) { Complete(World, Site); return; }
		TArray<FPersonHandle> Present;
		GetPresent(World, Site, Present);
		for (FPersonHandle H : Present) { Site.Fought.AddUnique(H); }
		if (Present.Num() == 0 || World.GetCurrentTurn() - Site.FightSince >= XWExploration::GetParams().FightTurnsMax) { Lose(World, Site); }
	}

	/** 一队这一回合：差事结束了就收尾；人没到就接着走；到了就和守卫打 */
	void TickRun(FXWWorld& World, FExploreSite& Site)
	{
		const FErrand* E = XWErrands::Find(World, Site.Errand);
		if (!E || E->Status != EErrandStatus::Active)   // 到期、放弃、全队没了：守卫留着，羁绊照结
		{
			SettleBonds(World, Site, E ? E->Leader : FPersonHandle());
			EndRun(World, Site);
			return;
		}
		TArray<FPersonHandle> Team;
		GetTeam(World, Site, Team);
		const FPerson* Leader = World.GetEntities().FindPerson(E->Leader);
		if (!Leader) { return; }
		if (Site.FightSince != INDEX_NONE && Site.ArenaCenter != INDEX_NONE)   // 已经在战场里打：后到神迹的队员也搬进去，还在路上的接着走
		{
			const int32 Arena = Site.ArenaCenter;
			for (FPersonHandle H : Team)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsOnMap() || !P->IsStanding() || InArena(World, Arena, P->TileIndex)) { continue; }
				if (XWExploration::IsAt(World, Site, P->TileIndex)) { PlaceAround(World, H, Arena, 2, ArenaReach - 1, [&World, Arena](int32 T) { return InArena(World, Arena, T); }); continue; }
				if (P->MoveGoal != INDEX_NONE) { continue; }
				const int32 Goal = ApproachTile(World, Site, H);
				if (Goal != INDEX_NONE) { XWMoveOrders::GoTo(World, H, Goal); }
			}
			TickFight(World, Site);
			return;
		}
		if (!Leader->IsOnMap() || !XWExploration::IsAt(World, Site, Leader->TileIndex))   // 还在路上：没有目的地的人重新朝那里走
		{
			for (FPersonHandle H : Team)
			{
				if (World.GetCities().GetCityOf(H).IsSet() && XWMovement::LeaveCity(World, H) != ECityPassResult::Ok) { continue; }   // 还在城里：出城
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsOnMap() || !P->IsStanding() || P->MoveGoal != INDEX_NONE || XWExploration::IsAt(World, Site, P->TileIndex)) { continue; }
				const int32 Goal = ApproachTile(World, Site, H);
				if (Goal != INDEX_NONE) { XWMoveOrders::GoTo(World, H, Goal); }
			}
			return;
		}
		if (Site.FightSince == INDEX_NONE)   // 刚到：守卫现身，开打
		{
			// 神迹战单独一层：到了的队员搬进隐藏带子里的一片战场（上次打输守卫还在的那一片接着用）；带子满了照旧在神迹旁边打
			const int32 Arena = Site.ArenaCenter != INDEX_NONE ? Site.ArenaCenter : PickArena(World);
			if (Arena != INDEX_NONE)
			{
				Site.ArenaCenter = Arena;
				TArray<FPersonHandle> Present;
				GetPresent(World, Site, Present);
				for (FPersonHandle H : Present) { PlaceAround(World, H, Arena, 2, ArenaReach - 1, [&World, Arena](int32 T) { return InArena(World, Arena, T); }); }
				for (FPersonHandle G : Site.Guardians)   // 已有的守卫（亚当的看护者）也搬进战场正中
				{
					const FPerson* GP = World.GetEntities().FindPerson(G);
					if (GP && GP->IsOnMap() && GP->IsStanding() && !InArena(World, Arena, GP->TileIndex)) { PlaceAround(World, G, Arena, 0, 1, [&World, Arena](int32 T) { return InArena(World, Arena, T); }); }
				}
			}
			SpawnGuardians(World, Site);
			if (Site.Guardians.Num() == 0) { Complete(World, Site); return; }   // 刷不出守卫（四周站不下）：当作没人拦
			Site.FightSince = World.GetCurrentTurn();
			UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] Exploration site %d: the guardian appeared"), Site.Id);
		}
		TickFight(World, Site);
	}

	// --- 开局放探索点、发现 -----------------------------------------------------

	void Seed(FXWWorld& World)
	{
		FWorldExploration& X = World.Exploration;
		X.bSeeded = true;
		const FExplorationParams& P = XWExploration::GetParams();
		const FWorldMap& Map = World.GetMap();
		const FHexGrid& Grid = World.GetGrid();

		// 神迹：建图时放的每一座
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
			if (!Def || Inst.Tiles.Num() == 0) { continue; }
			const FExploreTemplateDef* Tpl = XWExploreContent::PickTemplate(EExploreSiteKind::Wonder, Inst.DefId, FName(GetLandmarkClassId(Def->Class)), 0);
			if (!Tpl) { continue; }
			const int32 Id = XWExploration::AddSite(World, EExploreSiteKind::Wonder, Inst.Tiles[0], Tpl->Id);
			if (FExploreSite* S = FindSiteMutable(World, Id)) { S->Landmark = Inst.DefId; }
		}

		// 落叶之地开局不撒：从 `LeafFirstYear` 起每年落几处（`DropYearlyLeaves`）
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] Exploration seeded: %d sites"), X.Sites.Num());
		(void)Grid; (void)Map; (void)P;
	}

	/** 本国的人走到 `SeeRadius` 格内自己看见；星「藏宝之梦」揭开离首都最近的 `DreamReveal` 处 */
	void TickDiscovery(FXWWorld& World)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle CivH : Civs)   // 注册表序：确定
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
			if (!Civ) { continue; }
			for (FPersonHandle H : Civ->People)
			{
				const FPerson* Who = World.GetEntities().FindPerson(H);
				if (!Who || !Who->IsOnMap()) { continue; }
				for (const FExploreSite& S : World.Exploration.Sites)
				{
					if (XWExploration::IsKnownBy(S, CivH)) { continue; }
					if (World.GetGrid().GetDistance(Who->TileIndex, S.Tile) <= P.SeeRadius) { XWExploration::Reveal(World, S.Id, CivH); }
				}
			}
			if (Civ->Progress.HasResearched(TEXT("Star.TreasureDream")) && !World.Exploration.Dreamed.Contains(CivH))
			{
				World.Exploration.Dreamed.Add(CivH);
				const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
				const FCity* City = World.GetCities().Find(Capital);
				if (!City) { continue; }
				TArray<TPair<int32, int32>> Near;   // 距离, 探索点 Id
				for (const FExploreSite& S : World.Exploration.Sites)
				{
					if (S.bDone || XWExploration::IsKnownBy(S, CivH)) { continue; }
					Near.Add({ World.GetGrid().GetDistance(City->CenterTile, S.Tile), S.Id });
				}
				Near.Sort([](const TPair<int32, int32>& A, const TPair<int32, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
				for (int32 I = 0; I < FMath::Min(P.DreamReveal, Near.Num()); ++I) { XWExploration::Reveal(World, Near[I].Value, CivH); }
			}
		}
	}

	// --- 落叶之地：探查 -----------------------------------------------

	/**
	 * 神话叶子的保底那一处挖到了：开出天使容纳要的那几件（种类不同、主属性对本途径），
	 * 直接交到被挑中的天使手上；记日志、发事件。图和这一处由调用方收掉
	 */
	void DigMythicGift(FXWWorld& World, const FLeafSite& Site, const FPerson* Person, const FString& Detail)
	{
		const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Angel);
		TArray<FString> Gifted;
		FPersonHandle Recipient;   // 挖到那一刻古神挑着的那位（古神按注视度换人，投的时候挑的那位可能已经不是了）；没有就是投时的那位
		World.GetGods().ForEachGod([&World, &Site, &Recipient](FGodHandle G, const FGod& God) { if (!Recipient.IsSet() && God.Pathway == Site.GiftPathway) { Recipient = XWSequence::GetChosenOf(World, G); } });
		if (!Recipient.IsSet() || !World.GetEntities().FindPerson(Recipient)) { Recipient = Site.GiftFor; }
		if (Cost)
		{
			int32 Given = 0;
			for (const FAppeasementKindDef& K : XWAppeasementKinds::GetAll())   // 表序：确定
			{
				if (Given >= Cost->Count) { break; }
				if (!Cost->bAnyAttribute && !XWSequence::FitsPathway(Site.GiftPathway, K.Id)) { continue; }
				const FItemHandle Leaf = GiveAppeasement(World, Person->Civilization, Site.Tile, Cost->Tier, K.Id);
				// 直接交到被挑中的天使手上（他还活着）：进首都库会被集市卖掉、被别人的晋升当越级件吃掉，保底就白投了
				if (Leaf.IsSet() && World.GetEntities().FindPerson(Recipient)) { XWItems::MoveTo(World, Leaf, FItemLocation::HeldBy(Recipient)); }
				Gifted.Add(XWItems::Describe(World, Leaf));
				++Given;
			}
		}
		const FString What = FString::Join(Gifted, *XWText::Str(TEXT("Common.ListSep")));   // 叶落人间卡「得到」一栏照这串写：用界面的顿号，不用半角逗号
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s searched the mythic gift place (%s): found %s. %s"), *Person->Name, *Site.Kind.ToString(), *What, *Detail);
		XWDiag::Count(TEXT("MythicGift"), TEXT("Dug"), Person->Civilization.Index);
		NoteLeaf(World, Site.Explorer, Site.Tile, Gifted.Num(), What);
	}

	/**
	 * 落叶之地挖到了，开几件进首都库：底子 + 他出发那座城的探查所多开的（人的效果 FallenLeafPieces）+ 招叶时隐修院多的；
	 * 第一件看那一格的地形，第二件起换一种（首都库里最少的那种），各掷各的品级（招叶时点了禁 3 的高几档）。图和这一处由调用方收掉
	 */
	void DigLeafPieces(FXWWorld& World, const FLeafSite& Site, const FPerson* Person, const FFallenLeafParams& LP, const FString& Detail)
	{
		const int32 Pieces = FMath::Max(1, LP.AppeasementsPerSite + FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfPerson(Site.Explorer), TEXT("FallenLeafPieces")).Flat) + Site.BonusPieces);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Person->Civilization);
		TArray<FName> Kinds;
		TArray<FString> Found;
		for (int32 I = 0; I < Pieces; ++I)
		{
			FName Piece;
			if (I > 0) { Piece = PickScarceKind(World, Capital, Kinds); }
			if (Piece.IsNone()) { Piece = XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Site.Tile)); }
			if (Piece.IsNone()) { Piece = FName(TEXT("Appeasement.Generic")); }
			Kinds.Add(Piece);
			const EAppeasementTier Rolled = XWExploration::PickLeafTier(World, Site.Tile, Site.Kind, Site.Difficulty, RollFraction(World));
			const EAppeasementTier Tier = static_cast<EAppeasementTier>(FMath::Clamp(static_cast<int32>(Rolled) + Site.BonusTier, 0, static_cast<int32>(EAppeasementTier::Num) - 1));
			Found.Add(XWItems::Describe(World, GiveAppeasement(World, Person->Civilization, Site.Tile, Tier, Piece)));
		}
		const FString What = FString::Join(Found, *XWText::Str(TEXT("Common.ListSep")));   // 叶落人间卡「得到」一栏照这串写：用界面的顿号，不用半角逗号
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s searched a fallen leaf place (%s): found %s. %s"), *Person->Name, *Site.Kind.ToString(), *What, *Detail);
		NoteLeaf(World, Site.Explorer, Site.Tile, Found.Num(), What);
	}

	/**
	 * 一年两判：站到这一格的那一年，先按智力找入口，过了再按类型的四维挖。
	 * 找入口没过：图留着、这一处还在，明年再来；会迷路的类型按几率迷路（这一年回不了城：下一年开头移动力清零）。
	 * 挖没过：图用掉、这一处没了，有的类型还要掉神性。挖到了：开几件理性之叶进首都库，图用掉、这一处没了
	 */
	void ResolveLeaf(FXWWorld& World, int32 Index)
	{
		const FLeafSite Site = World.Exploration.Leaves[Index];
		FPerson* Person = World.GetEntities().FindPerson(Site.Explorer);
		const FFallenLeafKindDef* Kind = XWExploration::FindLeafKind(Site.Kind);
		if (!Person || !Kind) { return; }
		const FFallenLeafParams& LP = LeafParams();
		const float Gate = LP.ThresholdPerDifficulty * (Site.Difficulty - 1);

		// ① 找入口：智力
		const float Wit = Person->GetEffectiveAttribute(EAttribute::Intelligence);
		const float FindChance = XWExploration::GetCheckChance(Wit - Gate);
		const bool bFound = RollFraction(World) < FindChance;
		FString Detail = XWText::Fmt(TEXT("Explore.Leaf.Entrance"), TEXT("Value"), XWText::Num(Wit, 1), TEXT("Percent"), XWText::Num(FindChance * 100.0f),
			TEXT("Result"), XWText::Get(bFound ? TEXT("Explore.Leaf.Found") : TEXT("Explore.Leaf.NotFound")));
		if (!bFound)
		{
			World.Exploration.Leaves[Index].Explorer = FPersonHandle();   // 图留着，明年再来
			if (Kind->LostChance > 0.0f && World.GetRandom(EXWRandom::Exploration).FRandRange(0.0f, 100.0f) < Kind->LostChance)
			{
				World.Exploration.Lost.AddUnique(Site.Explorer);   // 迷路
				Detail += XWText::Str(TEXT("Explore.Leaf.Strayed"));
			}
			UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s could not find the way into a fallen leaf place (%s). %s"), *Person->Name, *Site.Kind.ToString(), *Detail);
			NoteLeaf(World, Site.Explorer, Site.Tile, 0, FString());
			return;
		}

		// ② 挖：类型的四维
		const float Attr = AttributeAverage(*Person, Kind->Attributes);
		const float Chance = XWExploration::GetCheckChance(Attr - Gate);
		const bool bGot = RollFraction(World) < Chance;
		Detail += XWText::Fmt(TEXT("Explore.Leaf.Check"), TEXT("Kind"), FText::FromString(Kind->DisplayName), TEXT("Value"), XWText::Num(Attr, 1),
			TEXT("Percent"), XWText::Num(Chance * 100.0f), TEXT("Result"), XWText::Get(bGot ? TEXT("Explore.Leaf.Passed") : TEXT("Explore.Leaf.Failed")));

		auto Finish = [&World, &Site, Index]()
		{
			XWItems::Destroy(World, Site.Map);
			World.Exploration.Leaves.RemoveAt(Index);
		};

		if (!bGot)
		{
			// 没挖到：有的类型掉神性（看类型表的 FailDivinity）
			if (Kind->FailDivinity > 0.0f)
			{
				const float Lost = FMath::Min(Kind->FailDivinity, FMath::Max(0.0f, Person->GetHeldDivinity()));
				Person->BoundReason = FMath::Max(0.0f, Person->BoundReason - Lost);
				Person->WoundedTroops += Lost;
				if (Person->GetHeldDivinity() <= 0.0f) { Person->bIncapacitated = true; }
				Detail += XWText::Fmt(TEXT("Explore.Leaf.Lost"), TEXT("Amount"), XWText::Num(Lost));
			}
			UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s searched a fallen leaf place (%s): found nothing. %s"), *Person->Name, *Site.Kind.ToString(), *Detail);
			NoteLeaf(World, Site.Explorer, Site.Tile, 0, FString());
			Finish();
			return;
		}

		if (!Site.GiftPathway.IsNone())   // 神话叶子的保底
		{
			DigMythicGift(World, Site, Person, Detail);
			Finish();
			return;
		}

		DigLeafPieces(World, Site, Person, LP, Detail);
		Finish();
	}

	void TickLeaves(FXWWorld& World)
	{
		// 按生成顺序：保证确定。挖完会删掉当前这一处，所以删了就不前进
		for (int32 Index = 0; Index < World.Exploration.Leaves.Num(); )
		{
			FLeafSite& Site = World.Exploration.Leaves[Index];
			if (Site.Map.IsSet() && !World.Items.Find(Site.Map)) { Site.Map = FItemHandle(); Site.Explorer = FPersonHandle(); }   // 图没了（城被毁、道具被销毁）：等下一卷图
			if (!Site.Explorer.IsSet()) { ++Index; continue; }
			const FPerson* Person = World.GetEntities().FindPerson(Site.Explorer);
			if (!Person || Person->IsIncapacitated() || !Person->IsOnMap() || Person->TileIndex != Site.Tile)
			{
				Site.Explorer = FPersonHandle();   // 人走开或倒下：这次探查作废
				++Index;
				continue;
			}
			const int32 Before = World.Exploration.Leaves.Num();
			ResolveLeaf(World, Index);   // 站到这一格的那一年就判
			if (World.Exploration.Leaves.Num() == Before) { ++Index; }   // 没找到入口：这一处还在
		}
	}

	/**
	 * 征兆：每处新落的叶子，`OmenRadius` 格内的城里住着的人、
	 * 地图上路过的人按智力各掷一次（判定成功率 × `OmenSeeShare`）；第一个看见的人，他那国拿到这一处的宝图（进首都库）。
	 * 一年一次：每处新叶子 × 附近的人，可以不计
	 */
	void TickOmens(FXWWorld& World, int32 FirstNew)
	{
		const FFallenLeafParams& LP = LeafParams();
		const FHexGrid& Grid = World.GetGrid();
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);   // 登记序：确定
		for (int32 I = FMath::Max(0, FirstNew); I < World.Exploration.Leaves.Num(); ++I)
		{
			if (World.Exploration.Leaves[I].Map.IsSet()) { continue; }
			const int32 Tile = World.Exploration.Leaves[I].Tile;
			TArray<FPersonHandle> Seers;
			for (FCityHandle C : Cities)
			{
				const FCity* City = World.GetCities().Find(C);
				if (City && Grid.GetDistance(City->CenterTile, Tile) <= LP.OmenRadius) { Seers.Append(City->Citizens); }
			}
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
			{
				if (P.IsOnMap() && !P.IsMonster() && P.Civilization.IsSet() && Grid.GetDistance(P.TileIndex, Tile) <= LP.OmenRadius) { Seers.AddUnique(H); }
			});
			for (FPersonHandle H : Seers)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->IsMonster() || !P->Civilization.IsSet()) { continue; }
				const float See = XWExploration::GetCheckChance(P->GetEffectiveAttribute(EAttribute::Intelligence)) * LP.OmenSeeShare;
				if (World.GetRandom(EXWRandom::Exploration).FRand() >= See) { continue; }
				const FCityHandle Capital = World.GetCities().GetCapitalOf(P->Civilization);
				if (!Capital.IsSet() || !HasRoom(World, Capital)) { continue; }
				if (XWExploration::CreateMapAt(World, Capital, Tile).IsSet())
				{
					UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s saw an omen of a fallen leaf at tile %d; a treasure map goes to the capital"), *P->Name, Tile);
					break;
				}
			}
		}
	}

	/**
	 * 理性之树每年落几处：从 `LeafFirstYear` 起每年 `LeafPerYear` 处，
	 * 按离树几格的圈权重（`LeafRings.csv`，越近每格权重越大）不放回地挑；类型照地形、难度照圈；
	 * 树根、神迹、已有探索点和落叶的格不落，同时在地图上的两处至少隔 `LeafMinSpacing`。
	 * 没人拿到图的满了 `LeafMaxOnMap`，先撤最早落的那处。一年一次：全图一遍 + 每处 × 现有落叶，可以不计
	 */
	void DropYearlyLeaves(FXWWorld& World)
	{
		const FExplorationParams& P = XWExploration::GetParams();
		const int32 Year = World.GetCurrentTurn() / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
		if (Year < P.LeafFirstYear || Year <= World.Exploration.LastLeafYear) { return; }
		World.Exploration.LastLeafYear = Year;
		const int32 Placed = XWExploration::DropLeaves(World);
		TickOmens(World, World.Exploration.Leaves.Num() - Placed);   // 新落的几处在表尾（满了先撤的是表头）
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] Year %d: %d fallen leaf places dropped, %d on the map"), Year, Placed, World.Exploration.Leaves.Num());
	}
}

namespace XWExploration
{
int32 GetLeafDifficultyAt(const FXWWorld& World, int32 Tile)
{
	return LeafDifficultyAt(World, Tile);
}

int32 DropLeaves(FXWWorld& World)
{
		const FExplorationParams& P = XWExploration::GetParams();
		if (P.LeafPerYear <= 0) { return 0; }
		const FWorldMap& Map = World.GetMap();
		const TArray<int32>& Root = World.GetGenResult().TreeRootTiles;
		TArray<int32> Tiles;
		TArray<float> Weights;
		for (int32 T = 0; T < Map.GetTileCount(); ++T)   // 格号序 —— 确定
		{
			if (Root.Contains(T) || Map.IsArenaTile(T) || Map.GetTile(T).Landmark.IsValid() || LeafTaken(World, T)) { continue; }   // 树根和隐藏带子不落
			if (XWExploration::GetLeafKindAt(World, T).IsNone()) { continue; }
			const FLeafRing* Ring = RingAt(TreeDistance(World, T));
			if (!Ring || Ring->TileWeight <= 0.0f) { continue; }
			Tiles.Add(T);
			Weights.Add(Ring->TileWeight);
		}
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
		int32 Placed = 0;
		for (int32 N = 0; N < P.LeafPerYear && Tiles.Num() > 0; ++N)
		{
			// 满了：撤最早落、还没人拿到图的那处
			int32 Open = 0;
			for (const FLeafSite& S : World.Exploration.Leaves) { if (!S.Map.IsSet()) { ++Open; } }
			if (P.LeafMaxOnMap > 0 && Open >= P.LeafMaxOnMap)
			{
				const int32 Oldest = World.Exploration.Leaves.IndexOfByPredicate([](const FLeafSite& S) { return !S.Map.IsSet(); });
				if (Oldest != INDEX_NONE) { World.Exploration.Leaves.RemoveAt(Oldest); }
			}
			// 按权重挑一格；挨着现有落叶的剔掉再挑
			while (Tiles.Num() > 0)
			{
				float Total = 0.0f;
				for (float W : Weights) { Total += W; }
				float Roll = Stream.FRand() * Total;
				int32 Pick = Tiles.Num() - 1;
				for (int32 I = 0; I < Tiles.Num(); ++I) { Roll -= Weights[I]; if (Roll < 0.0f) { Pick = I; break; } }
				const int32 T = Tiles[Pick];
				Tiles.RemoveAt(Pick);
				Weights.RemoveAt(Pick);
				bool bNear = false;
				for (const FLeafSite& S : World.Exploration.Leaves) { if (World.GetGrid().GetDistance(T, S.Tile) < P.LeafMinSpacing) { bNear = true; break; } }
				if (bNear) { continue; }
				if (PlaceLeaf(World, T, NAME_None, 0) != INDEX_NONE) { ++Placed; }
				break;
			}
		}
		return Placed;
}
}

namespace
{

	/** 城 `SearchRadius` 格内、从市中心走得到的格（广度优先，顺序确定），对得上一种落叶；能涉水就带上水格 */
	void CollectCandidates(const FXWWorld& World, FCityHandle CityHandle, bool bTaken, TArray<int32>& Out)
	{
		const FHexGrid& Grid = World.GetGrid();
		const FWorldMap& Map = World.GetMap();
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const int32 Center = City->CenterTile;
		FMovementCostParams Move = World.MovementParams;
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization))
		{
			Move.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"), Civ->Progress, World.GetTrees());
			Move.bClimbing = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Cliffclimb"), Civ->Progress, World.GetTrees());
		}
		TMap<int32, int32> Depth;
		TArray<int32> Queue;
		Depth.Add(Center, 0);
		Queue.Add(Center);
		TArray<int32> Neighbors;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Tile = Queue[Head];
			const int32 D = Depth[Tile];
			const FName Kind = XWExploration::GetLeafKindAt(World, Tile);
			const FFallenLeafKindDef* KindDef = XWExploration::FindLeafKind(Kind);
			if (Tile != Center && KindDef && (!KindDef->bWater || Move.bCoastalWading) && (bTaken || !LeafTaken(World, Tile))) { Out.Add(Tile); }
			if (D >= LeafParams().SearchRadius) { continue; }
			Neighbors.Reset();
			Grid.GetNeighbors(Tile, Neighbors);
			for (int32 Next : Neighbors)
			{
				if (Next == INDEX_NONE || Depth.Contains(Next)) { continue; }
				const FTile& T = Map.GetTile(Next);
				const bool bWade = T.IsWater() && XWMovement::IsWadeable(Map, Next, Move);
				if ((T.IsWater() && !bWade) || !XWMovement::IsStandable(Map, Next, Move)
					|| (!bWade && !XWMovement::CanCrossTerrace(Map, Tile, Next, Move))) { continue; }
				Depth.Add(Next, D + 1);
				Queue.Add(Next);
			}
		}
	}
}

namespace XWExploration
{
const FExplorationParams& GetParams() { return XWParams::Get<FExplorationParams>(); }

// --- 探索点 ---------------------------------------------------------------------

const FExploreSite* FindSite(const FXWWorld& World, int32 Id)
{
	return World.Exploration.Sites.FindByPredicate([Id](const FExploreSite& S) { return S.Id == Id; });
}

const FExploreSite* FindSiteAt(const FXWWorld& World, int32 Tile)
{
	for (const FExploreSite& S : World.Exploration.Sites) { if (S.Tile == Tile) { return &S; } }
	for (const FExploreSite& S : World.Exploration.Sites)   // 神迹的其余格
	{
		if (S.Kind != EExploreSiteKind::Wonder) { continue; }
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks) { if (Inst.DefId == S.Landmark && Inst.Tiles.Contains(Tile)) { return &S; } }
	}
	return nullptr;
}

const FExploreSite* FindWonderSite(const FXWWorld& World, FName Landmark)
{
	return World.Exploration.Sites.FindByPredicate([Landmark](const FExploreSite& S) { return S.Kind == EExploreSiteKind::Wonder && S.Landmark == Landmark; });
}

bool IsKnownBy(const FExploreSite& Site, FCivilizationHandle Civ) { return Civ.IsSet() && Site.KnownBy.Contains(Civ); }

bool IsAt(const FXWWorld& World, const FExploreSite& Site, int32 Tile)
{
	if (Tile == INDEX_NONE) { return false; }
	if (World.GetGrid().GetDistance(Tile, Site.Tile) <= 1) { return true; }
	if (Site.Kind != EExploreSiteKind::Wonder) { return false; }
	if (IsAdamSite(Site)) { return false; }   // 救亚当：要站上树根（离中心 1 格内，浮空、四周断崖，只有会飞的上得去，开局与建国卡）
	for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
	{
		if (Inst.DefId != Site.Landmark) { continue; }
		for (int32 T : Inst.Tiles) { if (World.GetGrid().GetDistance(Tile, T) <= 1) { return true; } }
	}
	return false;
}

FString Describe(const FXWWorld& World, const FExploreSite& Site)
{
	if (IsAdamSite(Site)) { return XWText::Str(TEXT("Explore.AdamPrison")); }
	const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(Site.Template);
	if (const FLandmarkDef* L = XWLandmarks::Find(Site.Landmark)) { return L->DisplayName; }
	return XWText::Fmt(TEXT("Explore.SiteName"), TEXT("Kind"), FText::FromString(GetExploreSiteKindName(Site.Kind)), TEXT("Template"), FText::FromString(Tpl ? Tpl->DisplayName : Site.Template.ToString()));
}

int32 AddSite(FXWWorld& World, EExploreSiteKind Kind, int32 Tile, FName Template, int32 Difficulty, FCivilizationHandle DiscoveredBy)
{
	const FExploreTemplateDef* Tpl = Template.IsNone() ? XWExploreContent::PickTemplate(Kind, NAME_None, NAME_None, World.Exploration.NextId) : XWExploreContent::FindTemplate(Template);
	if (!Tpl || !World.GetGrid().IsValidIndex(Tile)) { return INDEX_NONE; }
	FExploreSite S;
	S.Id = World.Exploration.NextId++;
	S.Kind = Kind;
	S.Template = Tpl->Id;
	S.Tile = Tile;
	S.Difficulty = Difficulty > 0 ? FMath::Clamp(Difficulty, 1, 5) : Tpl->Difficulty;
	const int32 Id = S.Id;
	World.Exploration.Sites.Add(MoveTemp(S));
	if (DiscoveredBy.IsSet()) { Reveal(World, Id, DiscoveredBy); }
	return Id;
}

bool Reveal(FXWWorld& World, int32 SiteId, FCivilizationHandle Civ)
{
	FExploreSite* S = FindSiteMutable(World, SiteId);
	if (!S || !Civ.IsSet() || S->KnownBy.Contains(Civ)) { return false; }
	S->KnownBy.Add(Civ);
	FWorldEvent E;
	E.Kind = EWorldEventKind::ExploreFound;
	E.Civ = Civ;
	E.Count = S->Id;
	E.Tile = S->Tile;
	E.Id = S->Landmark.IsNone() ? S->Template : S->Landmark;
	E.OtherName = Describe(World, *S);
	XWEvents::Note(World, MoveTemp(E));
	return true;
}

EExploreSiteResult CanStart(const FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members)
{
	const FExploreSite* S = FindSite(World, SiteId);
	if (!S) { return EExploreSiteResult::NoSite; }
	if (S->bDone) { return EExploreSiteResult::Done; }
	if (S->Errand != INDEX_NONE) { return EExploreSiteResult::Busy; }
	if (Members.Num() + 1 > FMath::Max(1, GetParams().MaxTeam)) { return EExploreSiteResult::NoPeople; }
	const FPerson* L = World.GetEntities().FindPerson(Leader);
	auto Placed = [&World](FPersonHandle H, const FPerson& P) { return P.IsOnMap() || World.GetCities().GetCityOf(H).IsSet(); };   // 地图上或城里（从城里派，探索带着出城）
	if (!L || L->IsMonster() || !Placed(Leader, *L) || !L->IsStanding() || XWErrands::IsBusy(World, Leader)) { return EExploreSiteResult::InvalidPerson; }
	if (!L->Civilization.IsSet()) { return EExploreSiteResult::NotSameCivilization; }
	if (!IsKnownBy(*S, L->Civilization)) { return EExploreSiteResult::Unknown; }
	for (FPersonHandle M : Members)
	{
		const FPerson* P = World.GetEntities().FindPerson(M);
		if (!P || P->IsMonster() || !Placed(M, *P) || !P->IsStanding() || M == Leader || XWErrands::IsBusy(World, M)) { return EExploreSiteResult::InvalidPerson; }
		if (P->Civilization != L->Civilization) { return EExploreSiteResult::NotSameCivilization; }
	}
	return EExploreSiteResult::Ok;
}

int32 Start(FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members, FNetNode Issuer)
{
	if (CanStart(World, SiteId, Leader, Members) != EExploreSiteResult::Ok) { return INDEX_NONE; }
	FExploreSite* S = FindSiteMutable(World, SiteId);
	const FPerson* L = World.GetEntities().FindPerson(Leader);
	FErrandOrder Order;
	Order.Kind = ExploreErrandKind;
	Order.Issuer = Issuer.IsSet() ? Issuer : FNetNode::Of(Leader);
	Order.Leader = Leader;
	Order.Members = Members;
	Order.TargetTile = S->Tile;
	Order.Goal = S->Template;
	Order.Turns = FMath::Max(1, GetParams().Deadline);
	const int32 ErrandId = XWErrands::Start(World, Order);
	if (ErrandId == INDEX_NONE) { return INDEX_NONE; }
	S = FindSiteMutable(World, SiteId);
	S->Errand = ErrandId;
	S->Team = { Leader };
	S->Team.Append(Members);
	for (FPersonHandle H : S->Team)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && !IsAt(World, *S, P->TileIndex)) { const int32 Goal = ApproachTile(World, *S, H); if (Goal != INDEX_NONE) { XWMoveOrders::GoTo(World, H, Goal); } }
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s leads %d people to explore %s (site %d, difficulty %d)"),
		*L->Name, Members.Num() + 1, *Describe(World, *S), SiteId, S->Difficulty);
	return ErrandId;
}

void BindErrand(FXWWorld& World, int32 ErrandId)
{
	const FErrand* E = XWErrands::Find(World, ErrandId);
	if (!E || E->Kind != ExploreErrandKind || E->Status != EErrandStatus::Active) { return; }
	if (World.Exploration.Sites.ContainsByPredicate([ErrandId](const FExploreSite& S) { return S.Errand == ErrandId; })) { return; }
	const FExploreSite* Found = FindSiteAt(World, E->TargetTile);
	FExploreSite* S = Found ? FindSiteMutable(World, Found->Id) : nullptr;
	if (!S || S->bDone || S->Errand != INDEX_NONE) { XWErrands::Finish(World, ErrandId, false); return; }
	XWErrands::SetDeadline(World, ErrandId, E->StartTurn + FMath::Max(1, GetParams().Deadline));
	S->Errand = ErrandId;
	S->Team = { E->Leader };
	S->Team.Append(E->Members);
}

bool Withdraw(FXWWorld& World, int32 SiteId)
{
	FExploreSite* S = FindSiteMutable(World, SiteId);
	if (!S || S->Errand == INDEX_NONE) { return false; }
	const FPersonHandle Leader = LeaderOf(World, *S);
	XWErrands::Abandon(World, S->Errand);
	SettleBonds(World, *S, Leader);
	EndRun(World, *S);
	return true;
}

float GetGuardianBlood(const FXWWorld& World, const FExploreSite& Site)
{
	float Blood = 0.0f;
	bool bAny = false;
	for (FPersonHandle H : Site.Guardians)
	{
		if (const FPerson* G = World.GetEntities().FindPerson(H); G && G->IsStanding()) { Blood += FMath::Max(0.0f, G->GetHeldDivinity()); bAny = true; }
	}
	if (bAny) { return Blood; }
	// 还没刷出来：模板守卫里档 = 难度的那种的满血（没有就第一种）
	const FExploreTemplateDef* Tpl = XWExploreContent::FindTemplate(Site.Template);
	const FMonsterDef* Pick = nullptr;
	for (FName Id : Tpl ? Tpl->Guardians : TArray<FName>())
	{
		const FMonsterDef* D = XWMonsters::Find(Id);
		if (D && (!Pick || D->Tier == Site.Difficulty)) { Pick = D; }
	}
	return Pick ? Pick->Blood : 0.0f;
}

float GetGuardianHealth(const FXWWorld& World, const FExploreSite& Site)
{
	float Now = 0.0f, Full = 0.0f;
	for (FPersonHandle H : Site.Guardians)
	{
		const FPerson* G = World.GetEntities().FindPerson(H);
		const FMonsterDef* D = G ? XWMonsters::FindFor(World, H) : nullptr;
		if (!G || !D) { continue; }
		Full += D->Blood;
		if (G->IsStanding()) { Now += FMath::Max(0.0f, G->GetHeldDivinity()); }
	}
	return Full > 0.0f ? FMath::Clamp(Now / Full, 0.0f, 1.0f) : 1.0f;
}

bool IsAdamPrison(const FExploreSite& Site) { return IsAdamSite(Site); }

void GetLeavesOf(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FLeafSite*>& Out)
{
	for (const FLeafSite& L : World.Exploration.Leaves)
	{
		const FItemInstance* Map = L.Map.IsSet() ? World.Items.Find(L.Map) : nullptr;
		if (!Map) { continue; }
		FCivilizationHandle Of;
		if (const FCity* C = World.GetCities().Find(Map->Where.City)) { Of = C->Civilization; }
		else if (const FPerson* P = World.GetEntities().FindPerson(Map->Where.Person)) { Of = P->Civilization; }
		if (Of.IsSet() && Of == Civ) { Out.Add(&L); }
	}
}

int32 GetLeafRing(const FXWWorld& World, int32 Tile)
{
	const FLeafRing* R = RingAt(TreeDistance(World, Tile));
	return R ? static_cast<int32>(R - RingRows().GetData()) : 0;
}

void EstimateLeafChances(const FXWWorld& World, FPersonHandle Person, const FLeafSite& Site, float& OutFind, float& OutDig)
{
	OutFind = OutDig = 0.0f;
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FFallenLeafKindDef* Kind = FindLeafKind(Site.Kind);
	if (!P || !Kind) { return; }
	const float Gate = LeafParams().ThresholdPerDifficulty * (Site.Difficulty - 1);
	OutFind = GetCheckChance(P->GetEffectiveAttribute(EAttribute::Intelligence) - Gate);
	OutDig = GetCheckChance(AttributeAverage(*P, Kind->Attributes) - Gate);
}

float EstimateChance(const FXWWorld& World, int32 SiteId, const TArray<FPersonHandle>& Team)
{
	const FExploreSite* S = FindSite(World, SiteId);
	if (!S || Team.Num() == 0) { return 0.0f; }
	float Ours = 0.0f;
	for (FPersonHandle H : Team) { if (const FPerson* P = World.GetEntities().FindPerson(H)) { Ours += FMath::Max(0.0f, P->GetHeldDivinity()); } }
	const float Theirs = GetGuardianBlood(World, *S);
	return Ours + Theirs > 0.0f ? Ours / (Ours + Theirs) : 0.0f;
}

bool IsGuardian(const FXWWorld& World, FPersonHandle Person)
{
	return World.Exploration.Sites.ContainsByPredicate([Person](const FExploreSite& S) { return S.Guardians.Contains(Person); });
}

float GetFeudDanger(const FXWWorld& World, FPersonHandle Leader, const TArray<FPersonHandle>& Members)
{
	const FExplorationParams& P = GetParams();
	TArray<FPersonHandle> Team = { Leader };
	Team.Append(Members);
	for (int32 I = 0; I < Team.Num(); ++I)
	{
		for (int32 J = I + 1; J < Team.Num(); ++J)
		{
			const FNetNode A = FNetNode::Of(Team[I]), B = FNetNode::Of(Team[J]);
			const bool bHate = XWNetwork::Get(World, A, TEXT("Hatred"), B) >= P.FeudLine && XWNetwork::Get(World, B, TEXT("Hatred"), A) >= P.FeudLine;
			const bool bRival = XWNetwork::Get(World, A, TEXT("Rivalry"), B) >= P.FeudLine || XWNetwork::Get(World, B, TEXT("Rivalry"), A) >= P.FeudLine;   // 情敌：为同一个人竞争到线
			if (bHate || bRival) { return P.FeudDanger; }
		}
	}
	return 0.0f;
}

// --- 落叶之地 -------------------------------------------------------------------

FName GetMapDefId() { return FName(TEXT("TreasureMap")); }

FName GetLeafCallResultId() { return FName(TEXT("LeafCall")); }

int32 CallLeaves(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Host)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!City || !Civ) { return 0; }
	const FExplorationParams& P = GetParams();
	const bool bPlus = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("LeafCallingPlus"), Civ->Progress, World.GetTrees());   // 禁 3「唤叶之仪」
	const int32 Count = FMath::Max(1, P.CondensePieces) + (bPlus ? P.LeafCallBonusSites : 0);
	const int32 BonusPieces = FMath::Max(0, FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("CondensePieces")).Flat));   // 隐修院
	const FCivilizationHandle CivHandle = City->Civilization;
	const FWorldMap& Map = World.GetMap();
	const TArray<int32>& Root = World.GetGenResult().TreeRootTiles;
	TArray<int32> Tiles;
	TArray<float> Weights;
	for (int32 T = 0; T < Map.GetTileCount(); ++T)   // 格号序 —— 确定；本国领土里、对得上一种落叶、没被占的格
	{
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
		if (!Owner || Owner->Civilization != CivHandle || Owner->CenterTile == T) { continue; }
		if (Root.Contains(T) || Map.GetTile(T).Landmark.IsValid() || LeafTaken(World, T) || GetLeafKindAt(World, T).IsNone()) { continue; }
		const FLeafRing* Ring = RingAt(TreeDistance(World, T));
		if (!Ring || Ring->TileWeight <= 0.0f) { continue; }
		Tiles.Add(T);
		Weights.Add(Ring->TileWeight);
	}
	FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
	int32 Placed = 0;
	for (int32 N = 0; N < Count && Tiles.Num() > 0; ++N)
	{
		while (Tiles.Num() > 0)
		{
			float Total = 0.0f;
			for (float W : Weights) { Total += W; }
			float Roll = Stream.FRand() * Total;
			int32 Pick = Tiles.Num() - 1;
			for (int32 I = 0; I < Tiles.Num(); ++I) { Roll -= Weights[I]; if (Roll < 0.0f) { Pick = I; break; } }
			const int32 T = Tiles[Pick];
			Tiles.RemoveAt(Pick);
			Weights.RemoveAt(Pick);
			bool bNear = false;
			for (const FLeafSite& S : World.Exploration.Leaves) { if (World.GetGrid().GetDistance(T, S.Tile) < P.LeafMinSpacing) { bNear = true; break; } }
			if (bNear) { continue; }
			const int32 Index = PlaceLeaf(World, T, NAME_None, 0);
			if (Index == INDEX_NONE) { continue; }
			World.Exploration.Leaves[Index].BonusPieces = BonusPieces;
			World.Exploration.Leaves[Index].BonusTier = bPlus ? P.LeafCallBonusTier : 0;
			CreateMapAt(World, CityHandle, T);   // 直接给一张宝图（进本国首都库）
			++Placed;
			break;
		}
	}
	const FPerson* H = World.GetEntities().FindPerson(Host);
	UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s called the tree at %s: %d fallen leaf places in its land"), H ? *H->Name : TEXT("?"), *City->Name, Placed);
	return Placed;
}

void HoldLost(FXWWorld& World)
{
	for (FPersonHandle H : World.Exploration.Lost)
	{
		if (FPerson* P = World.GetEntities().FindPerson(H)) { P->MovementLeft = 0.0f; }
	}
	World.Exploration.Lost.Reset();
}

float GetCheckChance(float Attribute) { const FExplorationParams& P = XWParams::Get<FExplorationParams>(); return FMath::Clamp((Attribute - P.CheckAttrBase) / P.CheckAttrSpan, P.CheckChanceMin, P.CheckChanceMax); }

const FFallenLeafKindDef* FindLeafKind(FName Id)
{
	for (const FLeafKindRow& R : Leaves()) { if (R.Def.Id == Id) { return &R.Def; } }
	return nullptr;
}

FName GetLeafKindAt(const FXWWorld& World, int32 Tile)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return NAME_None; }
	const FTile& T = World.GetMap().GetTile(Tile);
	if (T.Elevation == EElevationType::Mountains || T.Terrain == ETerrainType::Ocean || T.Terrain == ETerrainType::Lake) { return NAME_None; }
	if (XWAppeasementKinds::FindForTile(T).IsNone()) { return NAME_None; }   // 对不上安抚物种类的格不落
	for (const FLeafKindRow& R : Leaves())   // 表序：先写的先认
	{
		if (R.Terrains.Num() > 0 && !R.Terrains.Contains(T.Terrain)) { continue; }
		if (R.Features.Num() > 0 && !R.Features.Contains(T.Feature)) { continue; }
		if (R.Elevations.Num() > 0 && !R.Elevations.Contains(T.Elevation)) { continue; }
		if (R.Def.bWater != T.IsWater()) { continue; }
		return R.Def.Id;
	}
	return NAME_None;
}

void GetCandidateTiles(const FXWWorld& World, FCityHandle City, TArray<int32>& Out)
{
	Out.Reset();
	CollectCandidates(World, City, /*bTaken*/ false, Out);
}

FItemHandle CreateMapAt(FXWWorld& World, FCityHandle CityHandle, int32 Tile, FName Kind, int32 Difficulty)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCityHandle Capital = City ? World.GetCities().GetCapitalOf(City->Civilization) : FCityHandle();
	if (!Capital.IsSet() || !World.GetGrid().IsValidIndex(Tile)) { return FItemHandle(); }
	int32 Index = World.Exploration.Leaves.IndexOfByPredicate([Tile](const FLeafSite& S) { return S.Tile == Tile; });
	if (Index == INDEX_NONE) { Index = PlaceLeaf(World, Tile, Kind, Difficulty); }
	if (Index == INDEX_NONE || World.Exploration.Leaves[Index].Map.IsSet()) { return FItemHandle(); }
	const FItemHandle Map = XWItems::Create(World, GetMapDefId(), FItemLocation::InCity(Capital));
	if (Map.IsSet()) { World.Exploration.Leaves[Index].Map = Map; }
	return Map;
}

bool HasMythicGift(const FXWWorld& World, FName Pathway)
{
	return !Pathway.IsNone() && World.Exploration.Leaves.ContainsByPredicate([Pathway](const FLeafSite& S) { return S.GiftPathway == Pathway; });
}

bool PlaceMythicGift(FXWWorld& World, FPersonHandle Angel, FName Pathway)
{
	const FMythicGiftParams& GP = XWParams::Get<FMythicGiftParams>();
	const FPerson* P = World.GetEntities().FindPerson(Angel);
	const FCityHandle CityHandle = World.GetCities().GetCityOf(Angel);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!P || !City || Pathway.IsNone() || HasMythicGift(World, Pathway)) { return false; }
	// 城 Radius 格内、本国领土、不是城心、对得上一种类型、没被占；挑最近的（一样近按格号）
	int32 Best = INDEX_NONE, BestDist = MAX_int32;
	TArray<FSpatialTileHit> Tiles;
	XWSpatial::GetTilesWithin(World, City->CenterTile, FMath::Max(1, GP.Radius), ESpatialDistance::Hex, Tiles);
	for (const FSpatialTileHit& Hit : Tiles)
	{
		const int32 T = Hit.Tile;
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
		if (T == City->CenterTile || !Owner || Owner->Civilization != City->Civilization) { continue; }
		if (LeafTaken(World, T) || World.GetMap().GetTile(T).Landmark.IsValid() || GetLeafKindAt(World, T).IsNone()) { continue; }
		const int32 D = World.GetGrid().GetDistance(City->CenterTile, T);
		if (D < BestDist || (D == BestDist && T < Best)) { Best = T; BestDist = D; }
	}
	if (Best == INDEX_NONE) { return false; }
	const int32 Index = PlaceLeaf(World, Best, NAME_None, FMath::Clamp(GP.Difficulty, 1, 4));
	if (Index == INDEX_NONE) { return false; }
	World.Exploration.Leaves[Index].GiftFor = Angel;
	World.Exploration.Leaves[Index].GiftPathway = Pathway;
	if (!CreateMapAt(World, CityHandle, Best).IsSet())   // 首都库满了等：这一处撤掉，明年再投
	{
		World.Exploration.Leaves.RemoveAt(Index);
		return false;
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] A mythic gift place falls near %s for %s (tile %d)"), *City->Name, *P->Name, Best);
	XWDiag::Count(TEXT("MythicGift"), TEXT("Placed"), City->Civilization.Index);
	return true;
}

FItemHandle CreateMap(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->CenterTile == INDEX_NONE) { return FItemHandle(); }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	if (!Capital.IsSet() || !HasRoom(World, Capital))
	{
		UE_LOG(LogXWCore, Warning, TEXT("[XW.Exploration] %s hidden oracle cannot be issued: no capital or the vault is full; retry next turn"), *City->Name);
		return FItemHandle();
	}
	// 先找现成的：城 SearchRadius 格内走得到、还没人有图的落叶之地，离城最近的（同距按生成序）
	TArray<int32> Reach;
	CollectCandidates(World, CityHandle, /*bTaken*/ true, Reach);
	int32 Best = INDEX_NONE, BestD = MAX_int32;
	for (const FLeafSite& S : World.Exploration.Leaves)
	{
		if (S.Map.IsSet() || !Reach.Contains(S.Tile)) { continue; }
		const int32 D = World.GetGrid().GetDistance(City->CenterTile, S.Tile);
		if (D < BestD) { BestD = D; Best = S.Tile; }
	}
	if (Best == INDEX_NONE)   // 感应不到：附近没有还没人知道的落叶（不凭空在城附近落一处：落叶只从树上落）
	{
		UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s sensed no unknown fallen leaf place within %d tiles"), *City->Name, LeafParams().SearchRadius);
		return FItemHandle();
	}
	const FItemHandle Map = CreateMapAt(World, CityHandle, Best);
	if (Map.IsSet()) { UE_LOG(LogXWCore, Log, TEXT("[XW.Exploration] %s obtained a hidden oracle pointing to tile %d"), *City->Name, Best); }
	return Map;
}

const FLeafSite* FindLeafOfMap(const FXWWorld& World, FItemHandle Map)
{
	if (!Map.IsSet()) { return nullptr; }
	return World.Exploration.Leaves.FindByPredicate([Map](const FLeafSite& S) { return S.Map == Map; });
}

EExploreResult CanStartLeaf(const FXWWorld& World, FPersonHandle PersonHandle, FItemHandle Map)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || Person->IsIncapacitated()) { return EExploreResult::NoPerson; }
	const FLeafSite* Site = FindLeafOfMap(World, Map);
	const FItemInstance* MapItem = World.Items.Find(Map);
	if (!Site || !MapItem) { return EExploreResult::NotAMap; }
	const FCity* Holder = MapItem->Where.Place == EItemPlace::City ? World.GetCities().Find(MapItem->Where.City) : nullptr;
	if (!Holder || Holder->Civilization != Person->Civilization) { return EExploreResult::NotYourMap; }
	if (!Person->IsOnMap() || Person->TileIndex != Site->Tile) { return EExploreResult::NotOnSite; }
	if (Site->Explorer.IsSet() && Site->Explorer != PersonHandle && World.GetEntities().FindPerson(Site->Explorer)) { return EExploreResult::AlreadyExploring; }
	return EExploreResult::Ok;
}

EExploreResult StartLeaf(FXWWorld& World, FPersonHandle PersonHandle, FItemHandle Map)
{
	if (const EExploreResult Check = CanStartLeaf(World, PersonHandle, Map); Check != EExploreResult::Ok) { return Check; }
	FLeafSite& Site = *World.Exploration.Leaves.FindByPredicate([Map](const FLeafSite& S) { return S.Map == Map; });
	Site.Explorer = PersonHandle;   // 这一年就判；迷路在找入口没过时掷
	return EExploreResult::Ok;
}

EAppeasementTier PickLeafTier(const FXWWorld& World, int32 Tile, FName Kind, int32 Difficulty, float Fraction)
{
	const FFallenLeafKindDef* Def = FindLeafKind(Kind);
	const int32 Row = FMath::Clamp(Difficulty + (Def ? Def->TierShift : 0), 1, 4);
	// 品级按难度加类型的修正掷；难度本身看离树几格（`LeafRings.csv`）
	return XWAppeasement::PickTier(Row, Fraction);
}

// --- 每回合 ---------------------------------------------------------------------

void TickTurn(FXWWorld& World)
{
	if (!World.Exploration.bSeeded) { Seed(World); }
	EnsureAdamSite(World);   // 救亚当那一处
	TickDiscovery(World);
	TickLeaves(World);
	DropYearlyLeaves(World);
	for (const FErrand& E : World.Errands.List)   // 敕令派的探索差事：接到它指的那一处
	{
		if (E.Status == EErrandStatus::Active && E.Kind == ExploreErrandKind) { BindErrand(World, E.Id); }
	}
	for (int32 I = 0; I < World.Exploration.Sites.Num(); ++I)   // 按生成序 —— 确定性
	{
		if (World.Exploration.Sites[I].Errand != INDEX_NONE) { TickRun(World, World.Exploration.Sites[I]); }
	}
}
}

namespace XWExploration
{

int32 PickFreeArena(const FXWWorld& World) { return PickArena(World); }

int32 AddWonderSite(FXWWorld& World, FName Landmark, int32 Tile)
{
	const FLandmarkDef* Def = XWLandmarks::Find(Landmark);
	const FExploreTemplateDef* Tpl = Def ? XWExploreContent::PickTemplate(EExploreSiteKind::Wonder, Landmark, FName(GetLandmarkClassId(Def->Class)), 0) : nullptr;
	if (!Tpl) { return INDEX_NONE; }
	const int32 Id = AddSite(World, EExploreSiteKind::Wonder, Tile, Tpl->Id);
	if (FExploreSite* S = FindSiteMutable(World, Id)) { S->Landmark = Landmark; }
	return Id;
}

bool IsInArena(const FXWWorld& World, int32 Arena, int32 Tile) { return InArena(World, Arena, Tile); }

bool PlaceInArena(FXWWorld& World, FPersonHandle Person, int32 Arena, int32 MinRadius)
{
	return PlaceAround(World, Person, Arena, MinRadius, ArenaReach - 1, [&World, Arena](int32 T) { return InArena(World, Arena, T); });
}

bool ReturnFromArena(FXWWorld& World, FPersonHandle Person, int32 Anchor, int32 Radius)
{
	const FWorldMap& Map = World.GetMap();
	auto Main = [&Map](int32 T) { return !Map.IsArenaTile(T); };
	return PlaceAround(World, Person, Anchor, 0, Radius, Main) || PlaceAround(World, Person, Anchor, 0, Radius + 4, Main);
}

} // namespace XWExploration
