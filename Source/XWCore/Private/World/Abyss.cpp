// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Abyss.h"
#include "Algo/Reverse.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MovementRules.h"
#include "World/Errands.h"
#include "World/LandmarkTypes.h"
#include "World/Network.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"

namespace
{
	const FName AdriftKind(TEXT("Adrift"));

	const FAbyssParams& AbP() { return XWParams::Get<FAbyssParams>(); }

	/** 能不能落在这一格的海上：深海、没结冰、没有神迹、不是隐藏带子、没人站、这个人站得上（领土、城中心） */
	bool IsSweepTarget(const FXWWorld& World, FPersonHandle Person, int32 Tile)
	{
		const FTile& T = World.GetMap().GetTile(Tile);
		if (T.Terrain != ETerrainType::Ocean || T.Feature == EFeatureType::Ice || T.Landmark.IsValid() || T.bVoid || T.bArena) { return false; }
		if (World.GetOccupancy().GetPeopleAt(Tile).Num() > 0) { return false; }
		return World.CanStandAt(Person, Tile);
	}

	/** 往最近的、站得上的陆地漂：只走海格（不进神迹格），返回从这一格出发的路（不含起点，最后一格是陆地）；找不到返回空 */
	TArray<int32> PathToShore(const FXWWorld& World, FPersonHandle Person, int32 From)
	{
		const FWorldMap& Map = World.GetMap();
		const FHexGrid& Grid = Map.GetGrid();
		const FMovementCostParams Params = World.GetMovementParamsFor(Person);
		TMap<int32, int32> Came;
		Came.Add(From, INDEX_NONE);
		TArray<int32> Queue;
		Queue.Add(From);
		TArray<int32> Neighbors;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Cur = Queue[Head];
			Grid.GetNeighbors(Cur, Neighbors);
			for (int32 N : Neighbors)
			{
				if (Came.Contains(N)) { continue; }
				const FTile& T = Map.GetTile(N);
				if (T.bVoid || T.bArena) { continue; }
				if (!T.IsWater())
				{
					if (!T.Landmark.IsValid() && XWMovement::IsStandable(Map, N, Params) && World.CanStandAt(Person, N))
					{
						TArray<int32> Path;
						Path.Add(N);
						for (int32 At = Cur; At != From && At != INDEX_NONE; At = Came[At]) { Path.Add(At); }
						Algo::Reverse(Path);
						return Path;
					}
					continue;
				}
				if (T.Landmark.IsValid()) { continue; }   // 不漂回吞舟渊这类神迹格
				Came.Add(N, Cur);
				Queue.Add(N);
			}
		}
		return {};
	}
}

namespace XWAbyss
{
	bool IsAbyssTile(const FTile& Tile)
	{
		if (!Tile.Landmark.IsValid()) { return false; }
		const FLandmarkDef* Def = XWLandmarks::Find(Tile.Landmark);
		return Def && Def->HasEffect(ELandmarkEffect::SweepAway);
	}

	bool SweepIfAbyss(FXWWorld& World, FPersonHandle Person)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		if (!P || !P->IsOnMap() || P->IsMonster()) { return false; }
		const int32 From = P->TileIndex;
		if (!IsAbyssTile(World.GetMap().GetTile(From))) { return false; }

		// 落点：按格子顺序列出能落的远海，用世界的「灾害」随机流挑一处（世界是确定的）
		const FHexGrid& Grid = World.GetGrid();
		const int32 MinDist = FMath::Max(1, AbP().SweepMinDistance);
		TArray<int32> Candidates;
		for (int32 I = 0; I < World.GetMap().GetTileCount(); ++I)
		{
			if (Grid.GetDistance(From, I) >= MinDist && IsSweepTarget(World, Person, I)) { Candidates.Add(I); }
		}
		if (Candidates.Num() == 0) { return false; }   // 没有能落的远海（地图太小）：留在原地
		const int32 To = Candidates[World.GetRandom(EXWRandom::Disaster).RandRange(0, Candidates.Num() - 1)];

		// 手上的事全放下：差事作罢（一直做的收尾）、外派工作撤掉
		if (const FErrand* Active = XWErrands::FindActiveOf(World, Person)) { XWErrands::Abandon(World, Active->Id); }
		if (const FErrand* Ongoing = XWErrands::FindOngoingOf(World, Person)) { XWErrands::Finish(World, Ongoing->Id, true); }
		World.Errands.Walks.Remove(Person);

		if (!World.PlacePersonAt(Person, To)) { return false; }
		if (FPerson* Moved = World.GetEntities().FindPerson(Person))
		{
			Moved->MovementLeft = 0.0f;
			Moved->MoveGoal = INDEX_NONE;
			UE_LOG(LogTemp, Log, TEXT("[XW] %s swept by the abyss from tile %d to %d"), *Moved->Name, From, To);
		}

		// 站不住（不会航海）：漂流
		if (!XWMovement::IsStandable(World.GetMap(), To, World.GetMovementParamsFor(Person)))
		{
			FErrandOrder Order;
			Order.Kind = AdriftKind;
			Order.Issuer = FNetNode::Of(Person);
			Order.Leader = Person;
			Order.TargetTile = To;
			Order.Turns = 2;
			XWErrands::Start(World, Order);
		}
		return true;
	}

	bool IsAdrift(const FXWWorld& World, FPersonHandle Person)
	{
		const FErrand* E = XWErrands::FindActiveOf(World, Person);
		return E && E->Kind == AdriftKind;
	}

	void TickAdrift(FXWWorld& World)
	{
		TArray<int32> Ids;
		for (const FErrand& E : World.Errands.List)
		{
			if (E.Status == EErrandStatus::Active && E.Kind == AdriftKind) { Ids.Add(E.Id); }
		}
		for (int32 Id : Ids)
		{
			const FErrand* E = XWErrands::Find(World, Id);
			if (!E || E->Status != EErrandStatus::Active) { continue; }
			const FPersonHandle H = E->Leader;
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsOnMap()) { XWErrands::Finish(World, Id, false); continue; }

			// 站得住了（本国点了航海）：不再困着
			if (XWMovement::IsStandable(World.GetMap(), P->TileIndex, World.GetMovementParamsFor(H))) { XWErrands::Finish(World, Id, true); continue; }

			// 往最近的陆地漂几格，不花移动力；挨到陆地就上岸
			const TArray<int32> Path = PathToShore(World, H, P->TileIndex);
			const int32 Steps = FMath::Min(FMath::Max(1, AbP().DriftPerYear), Path.Num());
			bool bLanded = false;
			for (int32 S = 0; S < Steps; ++S)
			{
				if (!World.PlacePersonAt(H, Path[S])) { break; }
				if (S == Path.Num() - 1) { bLanded = true; }
			}
			if (bLanded) { XWErrands::Finish(World, Id, true); continue; }

			XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), AbP().AdriftTerror, TEXT("Disaster"));
			XWErrands::SetDeadline(World, Id, World.GetCurrentTurn() + 2);   // 漂着就一直办着，没有到期
		}
	}
}
