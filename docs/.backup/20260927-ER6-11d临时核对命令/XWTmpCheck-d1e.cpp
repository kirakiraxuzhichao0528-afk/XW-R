// 临时核对（ER-6-11d d1-e），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Combat.h"
#include "World/Equipping.h"
#include "World/Items.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"

static void Run()
{
	FMapGenParams Params; Params.Seed = 20260920; Params.HexWidth = 60; Params.HexHeight = 40;
	FMapGenContext Context; { const FMapGenerator G; G.Generate(Params, Context); }
	FXWWorld World;
	World.InitializeNewGame(Context);
	World.StartGame();

	TArray<FCivilizationHandle> Civs;
	TArray<FPersonHandle> A, B;
	for (int32 Turn = 0; Turn < 300 && (A.Num() < 6 || B.Num() < 2); ++Turn)
	{
		World.AdvanceTurn();
		World.GetEntities().GetAllCivilizations(Civs);
		A.Reset(); B.Reset();
		for (int32 c = 0; c < Civs.Num() && c < 2; ++c)
		{
			for (FPersonHandle P : World.GetEntities().FindCivilization(Civs[c])->People)
			{
				if (World.GetCities().GetCityOf(P).IsSet()) { (c == 0 ? A : B).Add(P); }
			}
		}
	}
	if (A.Num() < 6 || B.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("[TMP] 人不够 %d %d"), A.Num(), B.Num()); return; }
	auto Get = [&](FPersonHandle P) { return World.GetEntities().FindPerson(P); };
	auto R = [](EFallenActionResult E) { return XWCombat::GetFallenActionResultName(E); };
	for (FPersonHandle P : A) { World.LeaveCity(P); World.TakePersonOffMap(P); }
	for (FPersonHandle P : B) { World.LeaveCity(P); World.TakePersonOffMap(P); }
	const FHexGrid& Grid = World.GetGrid();
	auto Free = [&](int32 T, FPersonHandle P) { return XWMovement::IsStandable(World.GetMap(), T, World.GetMovementParamsFor(P)) && World.CanStandAt(P, T); };
	int32 Next = 0;
	auto PlaceFree = [&](FPersonHandle P) -> int32 { for (; Next < Grid.GetTileCount(); ++Next) { if (Free(Next, P) && World.PlacePersonAt(P, Next)) { return Next++; } } return INDEX_NONE; };
	auto Down = [&](FPersonHandle P) { FPerson* X = Get(P); X->bIncapacitated = true; X->DownedTurn = World.GetCurrentTurn(); X->BoundReason = 0.0f; X->WoundedTroops = 50.0f; };
	auto Fresh = [&](FPersonHandle P) { Get(P)->AttacksLeft = 1; Get(P)->MovementLeft = 2.0f; };

	// --- 处决 ---
	{
		const FPersonHandle Killer = A[0], Victim = B[0];
		const int32 TV = PlaceFree(Victim);
		TArray<int32> N; Grid.GetNeighbors(TV, N);
		for (int32 T : N) { if (Free(T, Killer) && World.PlacePersonAt(Killer, T)) { break; } }
		// 给受害者挂一把弓
		FItemInstance It; It.DefId = TEXT("Bow"); It.Tier = 0;
		const FItemHandle Bow = XWItems::PlaceInstance(World, MoveTemp(It), FItemLocation::EquippedBy(Victim));
		Get(Victim)->EquipSlots[0] = Bow;
		Down(Victim);
		Fresh(Killer);
		const EFallenActionResult R1 = XWCombat::ExecuteFallen(World, Killer, Victim);
		const bool bStep = World.PlacePersonAt(Killer, TV);   // 倒下的人不占格，能走上去
		const EFallenActionResult R2 = XWCombat::RescueFallen(World, Killer, Victim);
		const EFallenActionResult R3 = XWCombat::ExecuteFallen(World, Killer, Victim);
		const bool bDead = Get(Victim) == nullptr;
		const EFallenActionResult R4 = XWCombat::ExecuteFallen(World, Killer, Victim);
		const TCHAR* BowAt = World.Items.Find(Bow) ? GetItemPlaceName(World.Items.Find(Bow)->Where.Place) : TEXT("没了");
		const int32 Picked = XWEquip::TickPickup(World);
		const FItemInstance* BowIt = World.Items.Find(Bow);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 处决：隔一格 → %s；走上同一格 %d；救敌人 → %s；处决 → %s，死了 %d；再处决 → %s｜弓 %s，捡拾 %d 件后在 %s（甲的城 %d）｜甲次数 %d 移动力 %.1f"),
			R(R1), bStep, R(R2), R(R3), bDead, R(R4), BowAt, Picked, BowIt ? GetItemPlaceName(BowIt->Where.Place) : TEXT("没了"),
			BowIt && World.GetCities().Find(BowIt->Where.City) ? (int32)(World.GetCities().Find(BowIt->Where.City)->Civilization == Civs[0]) : -1,
			Get(Killer)->AttacksLeft, Get(Killer)->MovementLeft);
	}

	// --- 救助（同文明）---
	{
		const FPersonHandle Saver = A[1], Hurt = A[2];
		const int32 T = PlaceFree(Hurt);
		Down(Hurt);
		World.PlacePersonAt(Saver, T);
		Fresh(Saver);
		FCityHandle To;
		const EFallenActionResult R1 = XWCombat::RescueFallen(World, Saver, Hurt, &To);
		const FPerson* H = Get(Hurt);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 救同文明的人 → %s：进城 %d（在城 %s）、站起来 %d、神性 %.1f、倒下回合 %d｜救的人次数 %d"),
			R(R1), World.GetCities().GetCityOf(Hurt) == To, To.IsSet() ? *World.GetCities().Find(To)->Name : TEXT("-"), H->IsStanding(), H->GetHeldDivinity(), H->DownedTurn, Get(Saver)->AttacksLeft);
	}

	// --- 没文明的人：信的神有文明 → 入籍；没有 → 救不了 ---
	{
		const FPersonHandle Saver = A[3], Hurt = A[4];
		const FGodHandle CivGod = World.GetEntities().FindCivilization(Civs[0])->PrimaryGod;
		for (FPersonHandle P : { Saver, Hurt }) { World.GetEntities().ReassignPerson(P, FCivilizationHandle()); Get(P)->BelievedGod = CivGod; }
		const int32 T = PlaceFree(Hurt);
		Down(Hurt);
		World.PlacePersonAt(Saver, T);
		Fresh(Saver);
		const EFallenActionResult R1 = XWCombat::RescueFallen(World, Saver, Hurt);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 没文明、信的神有文明 → %s：入籍 %d、在城里 %d"), R(R1), Get(Hurt)->Civilization == Civs[0], World.GetCities().GetCityOf(Hurt).IsSet());

		FGodHandle Homeless;
		World.GetGods().ForEachGod([&Homeless](FGodHandle H, const FGod& G) { if (!Homeless.IsSet() && !G.PrimaryBeliever.IsSet() && G.IsAlive()) { Homeless = H; } });
		if (!Homeless.IsSet()) { Homeless = FGodHandle(999, 1); }   // 这张图 9 位神都有文明：用一个查不到的神，只测「送不回去」这条路
		const FPersonHandle Hurt2 = A[5];
		World.GetEntities().ReassignPerson(Hurt2, FCivilizationHandle());
		Get(Hurt2)->BelievedGod = Homeless; Get(Saver)->BelievedGod = Homeless;
		const int32 T2 = PlaceFree(Hurt2);
		Down(Hurt2);
		World.PlacePersonAt(Saver, T2);
		Fresh(Saver);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 没文明、信的神没文明（找到这样的神 %d）→ %s"), Homeless.IsSet(), R(XWCombat::RescueFallen(World, Saver, Hurt2)));
	}

	// --- 倒下满 5 回合直接死 ---
	{
		const FPersonHandle Hurt = B[1];
		PlaceFree(Hurt);
		Down(Hurt);
		const float W0 = Get(Hurt)->WoundedTroops;
		for (int32 i = 1; i <= 7; ++i)
		{
			World.AdvanceTurn();
			const FPerson* P = Get(Hurt);
			UE_LOG(LogTemp, Display, TEXT("[TMP] 倒下后推进第 %d 回合：%s，伤兵池 %.2f（起始 %.0f）"), i,
				P ? TEXT("还活着") : TEXT("死了"), P ? P->WoundedTroops : -1.0f, W0);
			if (!P) { break; }
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[TMP] 守恒误差 %.4f"), World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items));
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
