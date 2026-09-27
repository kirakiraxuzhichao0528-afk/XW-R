// 临时核对（ER-6-11d d1-c），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Combat.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"

static void Run()
{
	FMapGenParams Params; Params.Seed = 20260920; Params.HexWidth = 60; Params.HexHeight = 40;
	FMapGenContext Context; { const FMapGenerator G; G.Generate(Params, Context); }
	FXWWorld World;
	World.InitializeNewGame(Context);
	World.StartGame();

	// 敌对口径
	{
		FPerson A, B;
		FGodHandle G1; G1.Index = 1; G1.Generation = 1;
		FGodHandle G2; G2.Index = 2; G2.Generation = 1;
		A.BelievedGod = G1; B.BelievedGod = G1;
		const bool SameFaith = XWPeople::AreHostile(A, B);
		B.BelievedGod = G2;
		const bool DiffFaith = XWPeople::AreHostile(A, B);
		B.BelievedGod = FGodHandle();
		const bool NoFaith = XWPeople::AreHostile(A, B);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 都没文明：同信一位神 敌对=%d（应 0）；信不同的神 %d（应 1）；一个不信 %d（应 1）"), SameFaith, DiffFaith, NoFaith);
	}

	TArray<FPersonHandle> A, B;
	for (int32 Turn = 0; Turn < 300 && (A.Num() < 1 || B.Num() < 1); ++Turn)
	{
		World.AdvanceTurn();
		TArray<FCivilizationHandle> Civs; World.GetEntities().GetAllCivilizations(Civs);
		A.Reset(); B.Reset();
		for (int32 c = 0; c < Civs.Num() && c < 2; ++c)
		{
			for (FPersonHandle P : World.GetEntities().FindCivilization(Civs[c])->People)
			{
				if (World.GetCities().GetCityOf(P).IsSet()) { (c == 0 ? A : B).Add(P); }
			}
		}
	}
	if (A.Num() < 1 || B.Num() < 1) { UE_LOG(LogTemp, Error, TEXT("[TMP] 人不够")); return; }
	const FPersonHandle Me = A[0], Foe = B[0];
	for (FPersonHandle P : { Me, Foe }) { World.LeaveCity(P); World.TakePersonOffMap(P); }
	auto Get = [&](FPersonHandle P) { return World.GetEntities().FindPerson(P); };

	// 找一条同层平地直线：S0 - S1 - S2 - S3（S3 放敌人），S1、S2 都是平地、同一层
	const FHexGrid& Grid = World.GetGrid();
	auto Ok = [&](int32 T) { return T != INDEX_NONE && XWMovement::IsStandable(World.GetMap(), T, World.GetMovementParamsFor(Me)) && World.CanStandAt(Me, T)
		&& World.GetMap().GetTile(T).Feature == EFeatureType::None && !World.GetMap().GetTile(T).IsWater()
		&& World.GetMap().GetTile(T).Elevation == EElevationType::Flat; };
	auto Tier = [&](int32 T) { return World.GetMap().GetTerrace(T).Tier; };
	int32 S0 = INDEX_NONE, S1 = INDEX_NONE, S2 = INDEX_NONE, S3 = INDEX_NONE;
	for (int32 T = 0; T < Grid.GetTileCount() && S3 == INDEX_NONE; ++T)
	{
		for (int32 D = 0; D < 6 && S3 == INDEX_NONE; ++D)
		{
			const EHexDirection Dir = (EHexDirection)D;
			const int32 a = T, b = Grid.GetNeighbor(a, Dir), c = b == INDEX_NONE ? INDEX_NONE : Grid.GetNeighbor(b, Dir), d = c == INDEX_NONE ? INDEX_NONE : Grid.GetNeighbor(c, Dir);
			if (!(Ok(a) && Ok(b) && Ok(c) && Ok(d) && Grid.GetDistance(a, d) == 3 && Tier(a) == Tier(b) && Tier(b) == Tier(c) && Tier(c) == Tier(d))) { continue; }
			const int32 e = Grid.GetNeighbor(d, Dir);
			if (!Ok(e) || Tier(e) != Tier(d)) { continue; }
			// 摆上去按控制区本身筛：S0、S1 不在任何人的控制区，S2 在（只因为挨着这个敌人）
			World.PlacePersonAt(Me, a); World.PlacePersonAt(Foe, d);
			const FPerson* Mp = World.GetEntities().FindPerson(Me);
			auto Z = [&](int32 T) { return World.GetOccupancy().IsInHostileZoneOfControl(T, *Mp, World.GetEntities(), Grid); };
			const bool bGood = !Z(a) && !Z(b) && Z(c);
			World.TakePersonOffMap(Me); World.TakePersonOffMap(Foe);
			if (bGood) { S0 = a; S1 = b; S2 = c; S3 = d; }
		}
	}
	if (S3 == INDEX_NONE) { UE_LOG(LogTemp, Error, TEXT("[TMP] 找不到直线")); return; }
	World.PlacePersonAt(Me, S0); World.PlacePersonAt(Foe, S3);
	Get(Me)->MovementLeft = 2.0f;

	auto InZoC = [&](int32 T) { return World.GetOccupancy().IsInHostileZoneOfControl(T, *Get(Me), World.GetEntities(), Grid); };
	UE_LOG(LogTemp, Display, TEXT("[TMP] 控制区：S1 %d（应 0）S2 %d（应 1，挨着敌人）｜本回合规划 S0→S2 花费 %.1f"), InZoC(S1), InZoC(S2), World.PlanPath(Me, S2, true).TotalCost);

	// 1. 走进控制区：清零
	{
		const bool bMoved = World.MovePersonTo(Me, S2);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 甲从 S0 走两格到 S2（挨敌）：成功 %d，在 %s，剩余移动力 %.1f（应 0）"), bMoved, Get(Me)->TileIndex == S2 ? TEXT("S2") : TEXT("别处"), Get(Me)->MovementLeft);
	}
	// 2. 从控制区往外走：不受限
	{
		Get(Me)->MovementLeft = 2.0f;
		const bool bMoved = World.MovePersonTo(Me, S1);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 甲从 S2 退回 S1（出控制区）：成功 %d，剩余移动力 %.1f（应 1，不清零）"), bMoved, Get(Me)->MovementLeft);
	}
	// 3. 敌人倒下不施加
	{
		Get(Foe)->bIncapacitated = true;
		Get(Me)->MovementLeft = 2.0f;
		const bool bMoved = World.MovePersonTo(Me, S2);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 敌人倒下后甲走到 S2：成功 %d，S2 在控制区 %d（应 0），剩余移动力 %.1f（应 1）"), bMoved, InZoC(S2), Get(Me)->MovementLeft);
		Get(Foe)->bIncapacitated = false;
		World.MovePersonTo(Me, S1);
	}
	// 4. 多回合规划不被控制区挡：从 S0 规划到敌人背后某格
	{
		World.PlacePersonAt(Me, S0);
		TArray<int32> Behind; Grid.GetNeighbors(S3, Behind);
		int32 Goal = INDEX_NONE;
		for (int32 T : Behind) { if (Grid.GetDistance(S0, T) == 4 && Ok(T)) { Goal = T; break; } }
		const FPathResult Full = World.PlanPath(Me, Goal, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);
		const FPathResult ThisTurn = World.PlanPath(Me, Goal, /*bRespectMovementBudget*/ true);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 规划到敌人背后（距 4）：整条路 %d（应 1）；只看本回合 %d（应 0）"), Full.bSuccess, ThisTurn.bSuccess);
	}
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
