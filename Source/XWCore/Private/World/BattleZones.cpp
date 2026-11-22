// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleZones.h"
#include "World/BattleState.h"
#include "World/Spatial.h"

#include "Entity/EntityRegistry.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"

namespace XWBattle
{

namespace
{
	/** 排序键：先攻组（先驱，d2-d 再接）→ 有效敏捷 → 序列 → 有效四维总和 → 随机（用户 2026-09-29 定） */
	struct FOrderKey
	{
		bool bFirst = false;
		float Agility = 0.0f;
		int32 Rank = 0;
		float Total = 0.0f;
		float Roll = 0.0f;
	};

	FOrderKey MakeKey(const FPerson& P, float Roll)
	{
		FOrderKey K;
		K.bFirst = false;   // 先攻组在 BeginRound 里按身上的「先手」掷
		K.Agility = P.GetEffectiveAttribute(EAttribute::Agility);
		K.Rank = (int32)P.Rank;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { K.Total += P.GetEffectiveAttribute((EAttribute)A); }
		K.Roll = Roll;
		return K;
	}

	/** A 排在 B 前面吗；bUseRoll = false 时相同就不分先后 */
	bool Before(const FOrderKey& A, const FOrderKey& B, bool bUseRoll = true)
	{
		if (A.bFirst != B.bFirst) { return A.bFirst; }
		if (A.Agility != B.Agility) { return A.Agility > B.Agility; }
		if (A.Rank != B.Rank) { return A.Rank > B.Rank; }
		if (A.Total != B.Total) { return A.Total > B.Total; }
		return bUseRoll && A.Roll < B.Roll;
	}

	/** 能不能排进 / 留在队列里：站在地图上、没倒下 */
	bool CanStand(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->IsOnMap() && P->IsStanding();
	}

	bool IsEngaged(const FXWWorld& World, const FPerson& P)
	{
		return P.LastEngagedTurn != INDEX_NONE
			&& World.GetCurrentTurn() - P.LastEngagedTurn < FMath::Max(1, World.CombatParams.DisengageTurns);
	}

	/** 这个人行动完：攻击次数与移动力清零（空过、怪物自动行动后都用它） */
	void MarkActed(FXWWorld& World, FPersonHandle H)
	{
		if (FPerson* P = World.GetEntities().FindPerson(H))
		{
			P->AttacksLeft = 0;
			P->MovementLeft = 0.0f;
		}
	}

	TArray<XWBattle::FAutoAct>& AutoActs() { static TArray<XWBattle::FAutoAct> A; return A; }
	TArray<XWBattle::FRoundListener>& RoundListeners() { static TArray<XWBattle::FRoundListener> V; return V; }   // 观战记录（C3 第 19 步）

	/** 登记方替他行动了没有（心气崩溃，L7b） */
	bool TryAutoAct(FXWWorld& World, FPersonHandle H)
	{
		for (XWBattle::FAutoAct Act : AutoActs()) { if (Act(World, H)) { return true; } }
		return false;
	}

	/** 推进一个区域一步；有变化返回 true。bForcePass：回合开始收尾时，要等命令的人直接空过 */
	bool StepZone(FXWWorld& World, int32 ZoneIndex, bool bForcePass)
	{
		if (!World.BattleZones.IsValidIndex(ZoneIndex)) { return false; }
		bool bChanged = false;
		while (World.BattleZones[ZoneIndex].Cursor < World.BattleZones[ZoneIndex].Order.Num())
		{
			FBattleZone& Z = World.BattleZones[ZoneIndex];
			if (const FCityHandle City = Z.CityAt(Z.Cursor); City.IsSet())
			{
				// 城（d3-b）：能出手就等命令（出手守军按当时的刷新）；不能出手就跳过；收尾时空过
				if (!XWCityDefense::CanShoot(World, City)) { ++Z.Cursor; bChanged = true; continue; }
				Z.Order[Z.Cursor] = XWCityDefense::GetShooter(World, City);
				if (bForcePass)
				{
					if (FCity* C = World.GetCities().Find(City)) { C->LastShotTurn = World.GetCurrentTurn(); }
					++Z.Cursor;
					bChanged = true;
					continue;
				}
				break;
			}
			const FPersonHandle H = World.BattleZones[ZoneIndex].Order[World.BattleZones[ZoneIndex].Cursor];
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !CanStand(World, H) || XWBattleState::HasActed(World, H))
			{
				++World.BattleZones[ZoneIndex].Cursor;
				bChanged = true;
				continue;
			}
			if (TryAutoAct(World, H))   // 心气崩溃的人轮到时由登记方替他行动（L7b）：不等命令，也不交给规则兜底
			{
				MarkActed(World, H);
				if (World.BattleZones.IsValidIndex(ZoneIndex)) { ++World.BattleZones[ZoneIndex].Cursor; }
				return true;
			}
			if (P->IsMonster())   // 怪物轮到时自动行动（d4-c）
			{
				XWCombat::MonsterAct(World, H);   // ⚠️ 可能新开区域（数组变长）——下面按下标重新取
				MarkActed(World, H);
				++World.BattleZones[ZoneIndex].Cursor;
				return true;
			}
			if (bForcePass)
			{
				MarkActed(World, H);
				++World.BattleZones[ZoneIndex].Cursor;
				bChanged = true;
				continue;
			}
			break;   // 等命令
		}
		return bChanged;
	}

	bool& Advancing(FXWWorld& World) { return World.bAdvancingBattleZones; }

	void AdvanceAllImpl(FXWWorld& World, bool bForcePass)
	{
		if (Advancing(World)) { return; }   // 怪物自动行动里又打了人：由最外层这一圈接着推
		Advancing(World) = true;
		bool bAny = true;
		while (bAny)
		{
			bAny = false;
			for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
			{
				bAny |= StepZone(World, Z, bForcePass);
			}
		}
		Advancing(World) = false;
	}

	/** 按排序把 H 插进区域里还没出手的那段（相同的排在后面，不掷随机） */
	void InsertPending(FXWWorld& World, int32 ZoneIndex, FPersonHandle H)
	{
		FBattleZone& Zone = World.BattleZones[ZoneIndex];
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return; }
		const FOrderKey Mine = MakeKey(*P, 0.0f);
		int32 At = Zone.Order.Num();
		for (int32 I = FMath::Max(Zone.Cursor + 1, 0); I < Zone.Order.Num(); ++I)   // 正轮到的那个人不让位
		{
			const FPerson* Other = World.GetEntities().FindPerson(Zone.Order[I]);
			if (Other && Before(Mine, MakeKey(*Other, 0.0f), /*bUseRoll*/ false)) { At = I; break; }
		}
		Zone.Order.Insert(H, At);
		if (Zone.Cities.Num() > 0 || At < Zone.Cities.Num()) { Zone.Cities.SetNum(FMath::Max(Zone.Cities.Num(), Zone.Order.Num() - 1)); Zone.Cities.Insert(FCityHandle(), At); }
	}

	/** 把已行动的 H 记进区域（放在正轮到的人前面，只为显示） */
	void InsertActed(FXWWorld& World, int32 ZoneIndex, FPersonHandle H)
	{
		FBattleZone& Zone = World.BattleZones[ZoneIndex];
		const int32 At = FMath::Min(Zone.Cursor, Zone.Order.Num());
		Zone.Order.Insert(H, At);
		if (Zone.Cities.Num() > 0) { Zone.Cities.SetNum(FMath::Max(Zone.Cities.Num(), Zone.Order.Num() - 1)); Zone.Cities.Insert(FCityHandle(), At); }
		++Zone.Cursor;
	}
}

FPersonHandle GetCurrentActor(const FXWWorld& World, int32 Zone)
{
	if (!World.BattleZones.IsValidIndex(Zone)) { return FPersonHandle(); }
	const FBattleZone& Z = World.BattleZones[Zone];
	return Z.Order.IsValidIndex(Z.Cursor) ? Z.Order[Z.Cursor] : FPersonHandle();
}

bool IsTurnOf(const FXWWorld& World, FPersonHandle Person)
{
	const int32 Z = XWBattleState::FindZoneOf(World, Person);
	return Z == INDEX_NONE || GetCurrentActor(World, Z) == Person;
}

void OnEngaged(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target)
{
	const int32 ZA = XWBattleState::FindZoneOf(World, Attacker);
	const int32 ZT = XWBattleState::FindZoneOf(World, Target);

	if (ZT == INDEX_NONE && CanStand(World, Target) && !XWBattleState::HasActed(World, Target))
	{
		if (ZA != INDEX_NONE)
		{
			InsertPending(World, ZA, Target);
		}
		else
		{
			FBattleZone& Zone = World.BattleZones.AddDefaulted_GetRef();
			Zone.Order = { Attacker, Target };
			Zone.Cursor = 1;   // 攻击者已行动（城出手时攻击者是出手守军，只为显示）
			AdvanceAll(World);
			return;
		}
	}
	else if (ZA == INDEX_NONE && ZT != INDEX_NONE)
	{
		InsertActed(World, ZT, Attacker);
	}
	AdvanceAll(World);
}

bool Pass(FXWWorld& World, FPersonHandle Person)
{
	const int32 Z = XWBattleState::FindZoneOf(World, Person);
	if (Z == INDEX_NONE || GetCurrentActor(World, Z) != Person) { return false; }
	if (const FCityHandle City = World.BattleZones[Z].CityAt(World.BattleZones[Z].Cursor); City.IsSet())
	{
		return PassCity(World, City);   // 轮到的是城：按城空过（d3-b）
	}
	MarkActed(World, Person);
	AdvanceAll(World);
	return true;
}

bool PassCity(FXWWorld& World, FCityHandle City)
{
	for (FBattleZone& Z : World.BattleZones)
	{
		if (Z.CityAt(Z.Cursor) == City)
		{
			if (FCity* C = World.GetCities().Find(City)) { C->LastShotTurn = World.GetCurrentTurn(); }
			AdvanceAll(World);
			return true;
		}
	}
	return false;
}

void AdvanceAll(FXWWorld& World)
{
	AdvanceAllImpl(World, /*bForcePass*/ false);
}

void FinishRound(FXWWorld& World)
{
	AdvanceAllImpl(World, /*bForcePass*/ true);
	World.BattleZones.Reset();
}

void BeginRound(FXWWorld& World)
{
	World.BattleZones.Reset();

	// --- 交战中的人（注册表序），再加交战中、能出手的城（d3-b，位置按市中心）---
	TArray<FPersonHandle> Engaged;
	TArray<int32> Tiles;
	TArray<FCityHandle> EngagedCity;
	World.GetEntities().ForEachPerson([&World, &Engaged, &Tiles, &EngagedCity](FPersonHandle H, const FPerson& P)
	{
		if (P.IsOnMap() && P.IsStanding() && IsEngaged(World, P)) { Engaged.Add(H); Tiles.Add(P.TileIndex); EngagedCity.Add(FCityHandle()); }
	});
	{
		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);
		for (FCityHandle C : AllCities)
		{
			if (!XWCityDefense::IsEngaged(World, C) || !XWCityDefense::CanShoot(World, C)) { continue; }
			Engaged.Add(XWCityDefense::GetShooter(World, C));
			Tiles.Add(World.GetCities().Find(C)->CenterTile);
			EngagedCity.Add(C);
		}
	}

	// --- 相距 ≤ ZoneRadius 连成区域（并查集）---
	const int32 N = Engaged.Num();
	TArray<int32> Parent;
	Parent.SetNum(N);
	for (int32 I = 0; I < N; ++I) { Parent[I] = I; }
	auto Find = [&Parent](int32 X) { while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; } return X; };
	const int32 Radius = FMath::Max(0, World.CombatParams.ZoneRadius);
	for (int32 I = 0; I < N; ++I)
	{
		const int32 TI = Tiles[I];
		for (int32 J = I + 1; J < N; ++J)
		{
			const int32 TJ = Tiles[J];
			if (XWSpatial::GetDistance(World, TI, TJ, ESpatialDistance::Cliff) <= Radius)   // 和射程同一套断崖距离（第 4 步 4b）
			{
				const int32 A = Find(I), B = Find(J);
				if (A != B) { Parent[FMath::Max(A, B)] = FMath::Min(A, B); }
			}
		}
	}

	// --- 每个区域排队（区域按最早登记的成员排；随机键按注册表序掷）---
	TMap<int32, int32> RootToZone;
	struct FMember { FPersonHandle Person; FCityHandle City; FOrderKey Key; };
	TArray<TArray<FMember>> Members;
	for (int32 I = 0; I < N; ++I)
	{
		const int32 Root = Find(I);
		int32* Z = RootToZone.Find(Root);
		if (!Z) { Z = &RootToZone.Add(Root, Members.Num()); Members.AddDefaulted(); }
		const FPerson* P = World.GetEntities().FindPerson(Engaged[I]);
		FOrderKey Key = MakeKey(*P, World.GetRandom(EXWRandom::Combat).FRand());
		// 先手（先驱）：按数值的几率进先攻组（d2-d）
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner == Engaged[I] && E.Tags.Contains(FName(TEXT("Initiative"))))
			{
				Key.bFirst = World.bDebugSkillsAlwaysFire || World.GetRandom(EXWRandom::Combat).FRand() < E.Magnitude;
				break;
			}
		}
		Members[*Z].Add({ Engaged[I], EngagedCity[I], Key });
	}
	for (TArray<FMember>& List : Members)
	{
		List.Sort([](const FMember& A, const FMember& B) { return Before(A.Key, B.Key); });
		FBattleZone& Zone = World.BattleZones.AddDefaulted_GetRef();
		for (const FMember& M : List) { Zone.Order.Add(M.Person); Zone.Cities.Add(M.City); }
	}

	if (World.BattleZones.Num() > 0)
	{
		UE_LOG(LogXWCore, Log, TEXT("[XW.BattleZones] Turn %d: %d battle zones, %d people engaged"), World.GetCurrentTurn(), World.BattleZones.Num(), N);
	}
	for (FRoundListener Listener : RoundListeners()) { Listener(World); }   // 观战记录（C3 第 19 步）
	AdvanceAll(World);

	// --- 不在区域里、还没行动的怪物自由行动（注册表序）---
	TArray<FPersonHandle> FreeMonsters;
	World.GetEntities().ForEachPerson([&World, &FreeMonsters](FPersonHandle H, const FPerson& P)
	{
		if (P.IsMonster() && P.IsOnMap() && P.IsStanding()) { FreeMonsters.Add(H); }
	});
	for (FPersonHandle H : FreeMonsters)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || XWBattleState::FindZoneOf(World, H) != INDEX_NONE || XWBattleState::HasActed(World, H) || !CanStand(World, H)) { continue; }
		XWCombat::MonsterAct(World, H);
		if (World.GetEntities().FindPerson(H)) { MarkActed(World, H); }
	}
}

void AddRoundListener(FRoundListener Listener)
{
	if (Listener) { RoundListeners().AddUnique(Listener); }
}

void AddAutoAct(FAutoAct Act)
{
	if (Act) { AutoActs().AddUnique(Act); }
}

} // namespace XWBattle
