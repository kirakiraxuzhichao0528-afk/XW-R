// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/MoveOrders.h"
#include "World/BattleState.h"

#include "Entity/EntityRegistry.h"
#include "Movement/MovementRules.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "Movement/MapOccupancy.h"
#include "World/Relations.h"
#include "World/Modifiers.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

namespace XWMoveOrders
{

namespace
{
	/** 相邻两格之间的方向（不相邻返回 Num） */
	EHexDirection DirectionBetween(const FHexGrid& Grid, int32 From, int32 To)
	{
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			if (Grid.GetNeighbor(From, (EHexDirection)D) == To) { return (EHexDirection)D; }
		}
		return EHexDirection::Num;
	}
}

FMovePlan Plan(const FXWWorld& World, FPersonHandle Handle, int32 Goal)
{
	FMovePlan Out;
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || !P->IsOnMap()) { Out.WhyNot = XWText::Str(TEXT("Move.NotOnMap")); return Out; }
	if (P->IsIncapacitated()) { Out.WhyNot = XWText::Str(TEXT("Move.Downed")); return Out; }
	if (!World.GetGrid().IsValidIndex(Goal)) { Out.WhyNot = XWText::Str(TEXT("Move.NoTile")); return Out; }
	if (P->TileIndex == Goal) { Out.WhyNot = XWText::Str(TEXT("Move.Already")); return Out; }
	const FMovementCostParams Move = XWMovement::GetMovementParamsFor(World, Handle);
	if (!XWMovement::IsStandable(World.GetMap(), Goal, Move)) { Out.WhyNot = XWText::Str(TEXT("Move.Unstandable")); return Out; }
	if (!XWMovement::CanStandAt(World, Handle, Goal))
	{
		Out.WhyNot = World.GetOccupancy().IsOccupied(Goal) ? XWText::Str(TEXT("Move.Occupied")) : XWText::Str(TEXT("Move.Blocked"));
		return Out;
	}
	const FPathResult Path = XWMovement::PlanPath(World, Handle, Goal, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);
	if (!Path.bSuccess || Path.Tiles.Num() < 2) { Out.WhyNot = XWText::Str(TEXT("Move.NoPath")); return Out; }

	// 切成一回合一回合（同 `MovePersonToInternal`：进水格、进控制区这回合就停；一步比整回合还贵时整回合只走这一步）
	const float Full = XWMovement::GetTurnMovement(World, Handle);   // 同回合开始时的移动力（平时一年的路程、交战里战斗移动力，2.0 落地 B5）
	const bool bZocApplies = !XWBattleState::IsNonCombatant(World, Handle);
	float Left = P->MovementLeft;
	int32 Turn = 1;
	bool bMovedThisTurn = false;
	Out.Tiles = Path.Tiles;
	Out.TurnOf.Init(0, Path.Tiles.Num());
	for (int32 I = 1; I < Path.Tiles.Num(); ++I)
	{
		const int32 From = Path.Tiles[I - 1], To = Path.Tiles[I];
		const bool bLinked = World.GetGrid().GetDistance(From, To) > 1;   // 门扉互通（神的专属区域）：寻路给的一步跨了门，按名义消耗
		const float Cost = bLinked ? Move.FlatCost : XWMovement::GetMapStepCost(World.GetMap(), From, To, DirectionBetween(World.GetGrid(), From, To), Move);
		if (Cost > Left && bMovedThisTurn)   // 这回合走不动了：下回合从这里接着走
		{
			++Turn;
			Left = Full;
			bMovedThisTurn = false;
		}
		Out.TurnOf[I] = Turn;
		Left = Cost > Left ? 0.0f : Left - Cost;   // 一步比剩下的还贵：整回合只走这一步
		bMovedThisTurn = true;
		const bool bWater = XWMovement::StopsOnEnter(World.GetMap().GetTile(To), Move);   // 航海不停（2.0 落地 B2）
		const bool bZoc = bZocApplies && IsInHostileZoneOfControl(World, To, *P);   // 含登记的来源（哨堡，L2a-5b）
		if (bZoc && Out.ZocStop == INDEX_NONE) { Out.ZocStop = I; }
		const bool bClimb = XWMovement::IsClimbStep(World.GetMap(), From, To, Move);   // 攀岩同样用光这回合的移动力（同寻路与 `MovePersonToInternal`，L2a-3）；漏了的话停脚点算到断崖那头，一走就失败、前往令被清掉，人卡在原地（11-15 主教搬家）
		if (bWater || bZoc || bClimb) { Left = 0.0f; }
	}
	Out.Turns = Turn;
	Out.bOk = true;
	return Out;
}

namespace
{
	TArray<FZoneOfControlSource>& ZocSources() { static TArray<FZoneOfControlSource> List; return List; }
}

void AddZoneOfControlSource(FZoneOfControlSource Source)
{
	if (Source) { ZocSources().Add(Source); }
}

bool IsInHostileZoneOfControl(const FXWWorld& World, int32 TileIndex, const FPerson& Viewer)
{
	if (World.GetOccupancy().IsInHostileZoneOfControl(TileIndex, Viewer, World.GetEntities(), World.GetGrid())) { return true; }
	for (FZoneOfControlSource Source : ZocSources()) { if (Source(World, TileIndex, Viewer)) { return true; } }
	return false;
}

FString CheckGoTo(const FXWWorld& World, FPersonHandle Person, int32 Goal)
{
	return Plan(World, Person, Goal).WhyNot;
}

bool GoTo(FXWWorld& World, FPersonHandle Handle, int32 Goal)
{
	FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || !CheckGoTo(World, Handle, Goal).IsEmpty()) { return false; }
	P->MoveGoal = Goal;
	Advance(World, Handle);
	return true;
}

bool Advance(FXWWorld& World, FPersonHandle Handle)
{
	FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || P->MoveGoal == INDEX_NONE) { return false; }
	const int32 Goal = P->MoveGoal;
	const FMovePlan MovePlan = Plan(World, Handle, Goal);
	if (!MovePlan.bOk)   // 到了（站在目的地）或走不了：清掉
	{
		P->MoveGoal = INDEX_NONE;
		return false;
	}
	// 这回合能走到的最远一格（路上第一回合的最后一格）
	int32 Stop = INDEX_NONE;
	for (int32 I = 1; I < MovePlan.Tiles.Num() && MovePlan.TurnOf[I] == 1; ++I) { Stop = MovePlan.Tiles[I]; }
	if (Stop == INDEX_NONE) { return false; }   // 这回合一步都走不动（移动力用完了）：下回合再走
	const bool bMoved = XWMovement::MovePersonTo(World, Handle, Stop);
	if (FPerson* After = World.GetEntities().FindPerson(Handle); After && (After->TileIndex == Goal || !bMoved))
	{
		After->MoveGoal = INDEX_NONE;   // 到了，或这一段没走成（不该发生，别卡住）
	}
	return bMoved;
}

bool SeesEnemy(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	const FCivilizationKnowledge* Knowledge = P ? World.GetKnowledge(P->Civilization) : nullptr;
	if (!P || !Knowledge || !P->IsOnMap()) { return false; }
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(P->TileIndex, FMath::Max(1, World.VisionParams.BaseSightRadius), Disk);
	for (int32 Tile : Disk)
	{
		if (!World.GetGrid().IsValidIndex(Tile) || !Knowledge->IsVisible(Tile)) { continue; }
		for (FPersonHandle Other : World.GetOccupancy().GetPeopleAt(Tile))
		{
			const FPerson* O = World.GetEntities().FindPerson(Other);
			if (O && O->IsStanding() && XWRelations::AreHostile(World, *P, *O)) { return true; }
		}
	}
	return false;
}

int32 TickGoals(FXWWorld& World)
{
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	int32 Moved = 0;
	for (FPersonHandle H : People)
	{
		FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		// 待命（A-7c）：倒下、不在地图上、进了交战、看见敌人就解除，回到待办
		if (P->bStandby && (!P->IsOnMap() || P->IsIncapacitated() || XWBattleState::FindZoneOf(World, H) != INDEX_NONE || SeesEnemy(World, H)))
		{
			UE_LOG(LogXWCore, Log, TEXT("[XW.MoveOrders] %s no longer on standby"), *P->Name);
			P->bStandby = false;
		}
		if (P->MoveGoal == INDEX_NONE) { continue; }
		// 停下：倒下、不在地图上、进了交战、视野里有敌人（用户 2026-10-09 定甲）
		if (!P->IsOnMap() || P->IsIncapacitated() || XWBattleState::FindZoneOf(World, H) != INDEX_NONE || SeesEnemy(World, H))
		{
			UE_LOG(LogXWCore, Log, TEXT("[XW.MoveOrders] %s stopped, no longer heading to tile %d"), *P->Name, P->MoveGoal);
			P->MoveGoal = INDEX_NONE;
			continue;
		}
		if (Advance(World, H)) { ++Moved; }
	}
	return Moved;
}

} // namespace XWMoveOrders
