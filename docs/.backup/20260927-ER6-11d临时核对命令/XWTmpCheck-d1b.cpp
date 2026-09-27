// 临时核对（ER-6-11d d1-b），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Combat.h"
#include "World/Equipping.h"
#include "World/Items.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"

static void Run()
{
	FMapGenParams Params; Params.Seed = 20260920; Params.HexWidth = 60; Params.HexHeight = 40;
	FMapGenContext Context; { const FMapGenerator G; G.Generate(Params, Context); }
	FXWWorld World;
	World.InitializeNewGame(Context);
	World.StartGame();

	// 两个文明，各取城里两个人
	TArray<FPersonHandle> A, B;
	for (int32 Turn = 0; Turn < 300 && (A.Num() < 2 || B.Num() < 1); ++Turn)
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
	if (A.Num() < 2 || B.Num() < 1) { UE_LOG(LogTemp, Error, TEXT("[TMP] 人不够")); return; }
	const FPersonHandle Me = A[0], Friend = A[1], Foe = B[0];
	for (FPersonHandle P : { Me, Friend, Foe }) { World.LeaveCity(P); World.TakePersonOffMap(P); }

	// 找一段平地：Me 在 X，Foe 在相邻的 Y，Friend 在 X 的另一邻格
	const FHexGrid& Grid = World.GetGrid();
	int32 X = INDEX_NONE, Y = INDEX_NONE, Z = INDEX_NONE, Far = INDEX_NONE;
	auto Free = [&](int32 T, FPersonHandle P) { return XWMovement::IsStandable(World.GetMap(), T, World.GetMovementParamsFor(P)) && World.CanStandAt(P, T); };
	TArray<int32> N, N2;
	for (int32 T = 0; T < Grid.GetTileCount() && Far == INDEX_NONE; ++T)
	{
		if (!Free(T, Me)) { continue; }
		Grid.GetNeighbors(T, N);
		int32 y = INDEX_NONE, z = INDEX_NONE;
		for (int32 M : N) { if (Free(M, Me) && World.GetMap().GetTerrace(M).Tier == World.GetMap().GetTerrace(T).Tier) { if (y == INDEX_NONE) { y = M; } else if (z == INDEX_NONE) { z = M; } } }
		if (y == INDEX_NONE || z == INDEX_NONE) { continue; }
		Grid.GetNeighbors(y, N2);
		for (int32 M : N2) { if (M != T && M != z && Grid.GetDistance(T, M) == 2 && Free(M, Me)) { Far = M; break; } }
		if (Far != INDEX_NONE) { X = T; Y = y; Z = z; }
	}
	World.PlacePersonAt(Me, X); World.PlacePersonAt(Foe, Y); World.PlacePersonAt(Friend, Z);
	World.AdvanceTurn();   // 让攻击次数按回合重置
	auto R = [](EAttackResult E) { return XWCombat::GetAttackResultName(E); };
	auto Get = [&](FPersonHandle P) { return World.GetEntities().FindPerson(P); };
	UE_LOG(LogTemp, Display, TEXT("[TMP] 甲在 %d，敌在 %d（邻），友在 %d（邻），远格 %d（距 2）｜甲次数 %d 移动力 %.1f"), Get(Me)->TileIndex, Get(Foe)->TileIndex, Get(Friend)->TileIndex, Far, Get(Me)->AttacksLeft, Get(Me)->MovementLeft);

	{ const EAttackResult E = XWCombat::Attack(World, Me, Get(Friend)->TileIndex); UE_LOG(LogTemp, Display, TEXT("[TMP] 打友方 → %s"), R(E)); }
	{ const EAttackResult E = XWCombat::Attack(World, Me, Far); UE_LOG(LogTemp, Display, TEXT("[TMP] 打空格 → %s"), R(E)); }
	{
		World.PlacePersonAt(Foe, Far);
		const EAttackResult E = XWCombat::Attack(World, Me, Far);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 空手打距离 %d 的敌人 → %s"), Grid.GetDistance(Get(Me)->TileIndex, Far), R(E));
		World.PlacePersonAt(Foe, Y);
	}
	const float W0 = Get(Foe)->WoundedTroops, H0 = Get(Foe)->GetHeldDivinity();
	FAttackReport Rep;
	{ const EAttackResult E = XWCombat::Attack(World, Me, Get(Foe)->TileIndex, &Rep);
	  UE_LOG(LogTemp, Display, TEXT("[TMP] 空手打相邻的敌人 → %s，伤害 %.2f，敌神性 %.1f → %.1f，伤兵池 %.2f → %.2f（应 +92%%），甲次数 %d 移动力 %.1f"),
		R(E), Rep.Damage, H0, Get(Foe)->GetHeldDivinity(), W0, Get(Foe)->WoundedTroops, Get(Me)->AttacksLeft, Get(Me)->MovementLeft); }
	{ const EAttackResult E = XWCombat::Attack(World, Me, Get(Foe)->TileIndex); UE_LOG(LogTemp, Display, TEXT("[TMP] 再打 → %s"), R(E)); }

	// 交战衰减：之后几回合伤兵池
	const int32 T0 = World.GetCurrentTurn();
	for (int32 i = 1; i <= 5; ++i)
	{
		World.AdvanceTurn();
		UE_LOG(LogTemp, Display, TEXT("[TMP] 交手后第 %d 回合（回合 %d，最后交手 %d）：敌伤兵池 %.3f"), i, World.GetCurrentTurn(), Get(Foe)->LastEngagedTurn, Get(Foe)->WoundedTroops);
	}

	// 远程：给甲一把弓（直接挂上，只测射程）
	{
		FItemInstance It; It.DefId = TEXT("Bow"); It.Tier = 0;
		const FItemHandle BowH = XWItems::PlaceInstance(World, MoveTemp(It), FItemLocation::EquippedBy(Me));
		Get(Me)->EquipSlots[(int32)EEquipSlot::MainHand] = BowH;
		const EAttackResult E = XWCombat::Attack(World, Me, Get(Foe)->TileIndex);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 拿弓（射程 %d）打距离 %d 的敌人 → %s"), XWEquip::GetWeaponRange(World, Me), Grid.GetDistance(Get(Me)->TileIndex, Get(Foe)->TileIndex), R(E));
	}

	// 倒下的人不能再打
	Get(Foe)->bIncapacitated = true;
	World.AdvanceTurn();
	{ const EAttackResult E = XWCombat::Attack(World, Me, Get(Foe)->TileIndex); UE_LOG(LogTemp, Display, TEXT("[TMP] 打倒下的人 → %s"), R(E)); }
	Get(Foe)->bIncapacitated = false;

	// 断崖：找一对相邻、高度差 ≥ 2 的能站格
	{
		int32 Lo = INDEX_NONE, Hi = INDEX_NONE;
		for (int32 T = 0; T < Grid.GetTileCount() && Hi == INDEX_NONE; ++T)
		{
			if (!Free(T, Me)) { continue; }
			Grid.GetNeighbors(T, N);
			for (int32 M : N) { if (Free(M, Foe) && World.GetMap().GetTerrace(M).Tier - World.GetMap().GetTerrace(T).Tier >= 2) { Lo = T; Hi = M; break; } }
		}
		if (Hi == INDEX_NONE) { UE_LOG(LogTemp, Display, TEXT("[TMP] 这张图没有相邻断崖，断崖未测")); }
		else
		{
			World.PlacePersonAt(Me, Lo); World.PlacePersonAt(Foe, Hi);
			const EAttackResult E1 = XWCombat::Attack(World, Me, Hi);
			Get(Me)->EquipSlots[(int32)EEquipSlot::MainHand] = FItemHandle();   // 空手
			Get(Me)->AttacksLeft = 1;   // 上一下用掉了次数，补回来只测断崖
			const EAttackResult E2 = XWCombat::Attack(World, Me, Hi);
			UE_LOG(LogTemp, Display, TEXT("[TMP] 断崖（高差 %d）：拿弓 → %s；空手 → %s"),
				World.GetMap().GetTerrace(Hi).Tier - World.GetMap().GetTerrace(Lo).Tier, R(E1), R(E2));
		}
	}

	// 存档往返
	{
		TArray<uint8> Bytes; { FMemoryWriter Wr(Bytes); World.SerializeState(Wr); }
		FXWWorld W2; FMemoryReader Rd(Bytes); const bool bOk = W2.SerializeState(Rd);
		const FPerson* P2 = W2.GetEntities().FindPerson(Foe);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 读档 %d：敌最后交手 %d（原 %d）"), bOk, P2 ? P2->LastEngagedTurn : -9, Get(Foe)->LastEngagedTurn);
	}
	UE_LOG(LogTemp, Display, TEXT("[TMP] 守恒误差 %.4f"), World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items));
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
