// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Relocation.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "World/Aging.h"
#include "World/BuildingTiles.h"
#include "World/CityYields.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/MoveOrders.h"
#include "World/Offices.h"
#include "World/ProductionQueue.h"
#include "World/XWWorld.h"

namespace
{
	const FName RelocateKind(TEXT("Relocate"));

	const FRelocationParams& RelP() { return XWParams::Get<FRelocationParams>(); }

	/** 能搬的成年人（方案：「没事做」= 不是官、没在办差）：不是王 / 城主 / 官 / 主角、没神授、不在楼里工作、没在办差事、没被规则兜底派着工作；耕地的可以搬 */
	bool IsMovable(const FXWWorld& World, FPersonHandle King, FPersonHandle Governor, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->bProtagonist || P->IsIncapacitated() || !XWLifeStage::IsAdult(*P)) { return false; }
		if (H == King || H == Governor) { return false; }
		if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || XWOffices::GetOffice(World, H)) { return false; }
		const bool bGranted = P->bGranted && !World.bAutopilot && World.IsPlayerControlled(P->Civilization);   // 神授的人归玩家（同 XWCommand::IsGranted；城市层不往上调指令层）
		return !bGranted && !XWErrands::IsBusy(World, H) && !World.Errands.Walks.Contains(H);
	}

	/** 能搬的人，先没分到活的（市民数组序），再耕地的（新来的先走：市民数组从后往前）；OutIdle = 没分到活的有几个 */
	void GetMovable(const FXWWorld& World, const FCity& City, TArray<FPersonHandle>& Out, int32& OutIdle)
	{
		Out.Reset();
		const FPersonHandle King = World.GetKingOf(City.Civilization);
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, City);
		TArray<FPersonHandle> Working;
		for (FPersonHandle H : City.Citizens)   // 市民数组序：确定
		{
			if (!IsMovable(World, King, Governor, H)) { continue; }
			if (City.WorkAssignments.Contains(H)) { Working.Insert(H, 0); } else { Out.Add(H); }
		}
		OutIdle = Out.Num();
		Out.Append(Working);
	}

	/** 空活：能耕、没人耕的格 + 楼里空的工作位（和自动派工同一套条件，`CheckWorkTile`） */
	int32 CountFreeWork(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const TSet<int32>& Reserved)
	{
		const FDistrictRegistry& Districts = World.GetDistricts();
		TSet<int32> Worked;
		for (const TPair<FPersonHandle, int32>& A : City.WorkAssignments) { Worked.Add(A.Value); }
		const bool bWater = Districts.CityHasBuildingTag(CityHandle, TEXT("WaterWork"));
		TArray<int32> Workable;
		World.GetCities().GetWorkableTiles(CityHandle, World.GetGrid(), World.CityParams, Workable);
		int32 Free = 0;
		for (int32 Tile : Workable)
		{
			if (Tile == City.CenterTile || Worked.Contains(Tile) || Reserved.Contains(Tile)) { continue; }
			if (World.GetCities().GetTileOwner(Tile) != CityHandle || (!XWCityYields::IsTileWorkable(World.GetMap().GetTile(Tile), bWater) && !XWBuildingTiles::IsHomeWorkable(World, CityHandle, Tile))) { continue; }
			if (World.GetMap().HasConstructedWonder(Tile) || Districts.HasDistrictAt(Tile)) { continue; }
			++Free;
		}
		TArray<FDistrictHandle> Buildings;
		Districts.GetDistrictsOf(CityHandle, Buildings);
		for (FDistrictHandle D : Buildings)
		{
			const FDistrict* Def = Districts.Find(D);
			if (Def) { Free += FMath::Max(0, Districts.GetSpecialistSlots(D) - Def->Workers.Num()); }
		}
		return Free;
	}

	int32 RoomOf(const FXWWorld& World, FCityHandle CityHandle, int32 Incoming, const TSet<int32>& Reserved)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return 0; }
		TArray<FPersonHandle> Movable;
		int32 Idle = 0;
		GetMovable(World, *City, Movable, Idle);
		const int32 Housing = FMath::FloorToInt(City->Housing) - City->GetPopulation() - Incoming;
		const int32 Work = CountFreeWork(World, CityHandle, *City, Reserved) - Idle - Incoming;
		return FMath::Min(Housing, Work);
	}

	/** 目标城旁边一格：他走得到的里离他最近的（市中心格不站人，进城站在周围一格就行） */
	bool GoNextTo(FXWWorld& World, FPersonHandle H, const FCity& Target)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap()) { return false; }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(Target.CenterTile, Around);
		Around.Sort([&World, P](int32 A, int32 B)
		{
			const int32 DA = World.GetGrid().GetDistance(P->TileIndex, A), DB = World.GetGrid().GetDistance(P->TileIndex, B);
			return DA != DB ? DA < DB : A < B;
		});
		for (int32 Tile : Around)
		{
			if (XWMoveOrders::GoTo(World, H, Tile)) { return true; }
		}
		return false;
	}

	/** 站在目标城周围一格就进城；进了返回 true */
	bool TryArrive(FXWWorld& World, FPersonHandle H, const FCity& Target)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsOnMap() || World.GetGrid().GetDistance(P->TileIndex, Target.CenterTile) > 1) { return false; }
		return World.EnterCity(H) == ECityPassResult::Ok;
	}

	/** 路上的人：到了进城、差事办成；前往令停了接着走；目标城没了或不归本国了就作罢 */
	void TickTravelers(FXWWorld& World, TMap<FCityHandle, int32>& Incoming)
	{
		TArray<int32> Ids;
		for (const FErrand& E : World.Errands.List)   // 派出的先后：确定
		{
			if (E.Status == EErrandStatus::Active && E.Kind == RelocateKind) { Ids.Add(E.Id); }
		}
		for (int32 Id : Ids)
		{
			const FErrand* E = XWErrands::Find(World, Id);
			if (!E) { continue; }
			const FPersonHandle H = E->Leader;
			const FCityHandle TargetHandle = E->Target.AsCity();
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCity* Target = World.GetCities().Find(TargetHandle);
			if (!P || !Target || Target->Civilization != P->Civilization) { XWErrands::Abandon(World, Id); continue; }
			if (!P->IsOnMap())   // 已经进了城（别的规则把他送进去了）：进的就是目标城算办成
			{
				XWErrands::Finish(World, Id, World.GetCities().GetCityOf(H) == TargetHandle);
				continue;
			}
			if (!TryArrive(World, H, *Target) && P->MoveGoal == INDEX_NONE)
			{
				GoNextTo(World, H, *Target);   // 被挡了（看见敌人、进了交战）：接着走
				TryArrive(World, H, *Target);
			}
			if (World.GetCities().GetCityOf(H) == TargetHandle) { XWErrands::Finish(World, Id, true); }
			else { ++Incoming.FindOrAdd(TargetHandle); }
		}
	}

	/** 新的一年：住房满了或没空活的城挑几个没事做的成年人，搬去本国走得最近、有住房有空活的城 */
	void Dispatch(FXWWorld& World, TMap<FCityHandle, int32>& Incoming)
	{
		const FRelocationParams& Params = RelP();
		if (Params.MaxPerCityPerYear <= 0) { return; }
		TSet<int32> Reserved;
		XWProduction::GetReservedTiles(World.GetCities(), Reserved);
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);   // 注册表序：确定
		TMap<FCityHandle, int32> RoomCache;   // 这一年里算过的城还能接几个（接了一个减一）
		auto RoomOfCached = [&World, &Incoming, &Reserved, &RoomCache](FCityHandle C) -> int32&
		{
			if (int32* Found = RoomCache.Find(C)) { return *Found; }
			return RoomCache.Add(C, RoomOf(World, C, Incoming.FindRef(C), Reserved));
		};
		TArray<FPersonHandle> Movable;
		for (FCityHandle FromHandle : All)
		{
			const FCity* From = World.GetCities().Find(FromHandle);
			if (!From || !From->Civilization.IsSet()) { continue; }
			int32 Idle = 0;
			GetMovable(World, *From, Movable, Idle);
			if (Movable.Num() == 0) { continue; }
			// 住房满了：能搬的都可以走（先没活的）；住房没满：只搬空活不够的那几个没活的
			const bool bCrowded = From->GetPopulation() >= FMath::FloorToInt(From->Housing);
			const int32 JobShort = Idle - CountFreeWork(World, FromHandle, *From, Reserved);
			const int32 Want = FMath::Min(Params.MaxPerCityPerYear, bCrowded ? Movable.Num() : JobShort);
			if (Want <= 0) { continue; }

			// 本国别的城，按离这座城的格数排（一样近按注册表序）
			TArray<FCityHandle> Targets;
			for (FCityHandle T : All)
			{
				const FCity* C = World.GetCities().Find(T);
				if (!C || T == FromHandle || C->Civilization != From->Civilization) { continue; }
				if (Params.SearchRadius > 0 && World.GetGrid().GetDistance(From->CenterTile, C->CenterTile) > Params.SearchRadius) { continue; }
				Targets.Add(T);
			}
			if (Targets.Num() == 0) { continue; }
			const int32 FromCenter = From->CenterTile;
			Targets.StableSort([&World, FromCenter](const FCityHandle& A, const FCityHandle& B)
			{
				return World.GetGrid().GetDistance(FromCenter, World.GetCities().Find(A)->CenterTile) < World.GetGrid().GetDistance(FromCenter, World.GetCities().Find(B)->CenterTile);
			});

			int32 Sent = 0;
			const TArray<FPersonHandle> Candidates = Movable;
			for (FPersonHandle H : Candidates)
			{
				if (Sent >= Want) { break; }
				FCityHandle Picked;
				for (FCityHandle T : Targets) { if (RoomOfCached(T) > 0) { Picked = T; break; } }
				if (!Picked.IsSet()) { break; }   // 本国都满了：留着（城主派人建城，规则兜底 DispatchSettler）
				if (World.LeaveCity(H) != ECityPassResult::Ok) { continue; }
				const FCity* Target = World.GetCities().Find(Picked);
				if (!GoNextTo(World, H, *Target))   // 走不到：回城
				{
					World.EnterCity(H);
					continue;
				}
				const int32 Goal = World.GetEntities().FindPerson(H)->MoveGoal;   // 这一年就走到了的已经清掉
				const FMovePlan Plan = Goal != INDEX_NONE ? XWMoveOrders::Plan(World, H, Goal) : FMovePlan();
				FErrandOrder Order;
				Order.Kind = RelocateKind;
				Order.Issuer = FNetNode::Of(H);   // 自己搬
				Order.Leader = H;
				Order.Target = FNetNode::Of(Picked);
				Order.TargetTile = Target->CenterTile;
				Order.Turns = FMath::Max(1, Plan.Turns) + 2;   // 一年走不到分几年；再多两年被挡的余量，过了作罢
				if (XWErrands::Start(World, Order) == INDEX_NONE)
				{
					if (FPerson* Back = World.GetEntities().FindPerson(H)) { Back->MoveGoal = INDEX_NONE; }
					World.EnterCity(H);   // 开不了差事（不该发生）：回城
					continue;
				}
				UE_LOG(LogTemp, Log, TEXT("[XW] %s relocates from %s to %s"), *World.GetEntities().FindPerson(H)->Name, *From->Name, *Target->Name);
				++Sent;
				--RoomOfCached(Picked);
				if (TryArrive(World, H, *Target))
				{
					if (const FErrand* E = XWErrands::FindActiveOf(World, H); E && E->Kind == RelocateKind) { XWErrands::Finish(World, E->Id, true); }
				}
				else { ++Incoming.FindOrAdd(Picked); }
				From = World.GetCities().Find(FromHandle);   // 出城改了注册表里的市民
				if (!From) { break; }
			}
		}
	}
}

namespace XWRelocation
{
bool CivHasRoom(const FXWWorld& World, FCivilizationHandle Civ)
{
	TMap<FCityHandle, int32> Incoming;
	for (const FErrand& E : World.Errands.List)
	{
		if (E.Status == EErrandStatus::Active && E.Kind == RelocateKind) { ++Incoming.FindOrAdd(E.Target.AsCity()); }
	}
	TSet<int32> Reserved;
	XWProduction::GetReservedTiles(World.GetCities(), Reserved);
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle C : Cities)
	{
		if (RoomOf(World, C, Incoming.FindRef(C), Reserved) > 0) { return true; }
	}
	return false;
}

void TickTurn(FXWWorld& World)
{
	TMap<FCityHandle, int32> Incoming;   // 在路上要去各城的人数
	TickTravelers(World, Incoming);
	if (XWAging::IsNewYear(World)) { Dispatch(World, Incoming); }
}

bool SendTo(FXWWorld& World, FPersonHandle H, FCityHandle To, int32 ExitTile)
{
	const FCity* Target = World.GetCities().Find(To);
	const FCityHandle From = World.GetCities().GetCityOf(H);
	if (!Target || !From.IsSet() || From == To || XWErrands::FindActiveOf(World, H)) { return false; }
	if (World.LeaveCity(H, ExitTile) != ECityPassResult::Ok) { return false; }
	Target = World.GetCities().Find(To);
	if (!Target || !GoNextTo(World, H, *Target)) { World.EnterCity(H); return false; }
	const int32 Goal = World.GetEntities().FindPerson(H)->MoveGoal;
	const FMovePlan Plan = Goal != INDEX_NONE ? XWMoveOrders::Plan(World, H, Goal) : FMovePlan();
	FErrandOrder Order;
	Order.Kind = RelocateKind;
	Order.Issuer = FNetNode::Of(H);
	Order.Leader = H;
	Order.Target = FNetNode::Of(To);
	Order.TargetTile = Target->CenterTile;
	Order.Turns = FMath::Max(1, Plan.Turns) + 2;
	if (XWErrands::Start(World, Order) == INDEX_NONE)
	{
		if (FPerson* Back = World.GetEntities().FindPerson(H)) { Back->MoveGoal = INDEX_NONE; }
		World.EnterCity(H);
		return false;
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s relocates to %s"), *World.GetEntities().FindPerson(H)->Name, *Target->Name);
	if (TryArrive(World, H, *Target))
	{
		if (const FErrand* E = XWErrands::FindActiveOf(World, H); E && E->Kind == RelocateKind) { XWErrands::Finish(World, E->Id, true); }
	}
	return true;
}
}
