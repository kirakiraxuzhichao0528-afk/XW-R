// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleZones.h"

#include "Entity/EntityRegistry.h"
#include "World/Combat.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"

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

	/** 这个人行动完：攻击次数与移动力清零（空过、失控者自动行动后都用它） */
	void MarkActed(FXWWorld& World, FPersonHandle H)
	{
		if (FPerson* P = World.GetEntities().FindPerson(H))
		{
			P->AttacksLeft = 0;
			P->MovementLeft = 0.0f;
		}
	}

	/** 推进一个区域一步；有变化返回 true。bForcePass：回合开始收尾时，要等命令的人直接空过 */
	bool StepZone(FXWWorld& World, int32 ZoneIndex, bool bForcePass)
	{
		if (!World.BattleZones.IsValidIndex(ZoneIndex)) { return false; }
		bool bChanged = false;
		while (World.BattleZones[ZoneIndex].Cursor < World.BattleZones[ZoneIndex].Order.Num())
		{
			const FPersonHandle H = World.BattleZones[ZoneIndex].Order[World.BattleZones[ZoneIndex].Cursor];
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !CanStand(World, H) || HasActed(World, H))
			{
				++World.BattleZones[ZoneIndex].Cursor;
				bChanged = true;
				continue;
			}
			if (P->bRogue)
			{
				XWCombat::RogueAct(World, H);   // ⚠️ 可能新开区域（数组变长）——下面按下标重新取
				MarkActed(World, H);
				++World.BattleZones[ZoneIndex].Cursor;
				return true;   // 交给外层循环重扫，别在这里连着走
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
		if (Advancing(World)) { return; }   // 失控者自动行动里又打了人：由最外层这一圈接着推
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
	}

	/** 把已行动的 H 记进区域（放在正轮到的人前面，只为显示） */
	void InsertActed(FXWWorld& World, int32 ZoneIndex, FPersonHandle H)
	{
		FBattleZone& Zone = World.BattleZones[ZoneIndex];
		Zone.Order.Insert(H, FMath::Min(Zone.Cursor, Zone.Order.Num()));
		++Zone.Cursor;
	}
}

bool HasActed(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return !P || P->AttacksLeft < World.CombatParams.AttacksPerTurn;
}

int32 FindZoneOf(const FXWWorld& World, FPersonHandle Person)
{
	for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
	{
		if (World.BattleZones[Z].Order.Contains(Person)) { return Z; }
	}
	return INDEX_NONE;
}

FPersonHandle GetCurrentActor(const FXWWorld& World, int32 Zone)
{
	if (!World.BattleZones.IsValidIndex(Zone)) { return FPersonHandle(); }
	const FBattleZone& Z = World.BattleZones[Zone];
	return Z.Order.IsValidIndex(Z.Cursor) ? Z.Order[Z.Cursor] : FPersonHandle();
}

bool IsTurnOf(const FXWWorld& World, FPersonHandle Person)
{
	const int32 Z = FindZoneOf(World, Person);
	return Z == INDEX_NONE || GetCurrentActor(World, Z) == Person;
}

void OnEngaged(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target)
{
	const int32 ZA = FindZoneOf(World, Attacker);
	const int32 ZT = FindZoneOf(World, Target);

	if (ZT == INDEX_NONE && CanStand(World, Target) && !HasActed(World, Target))
	{
		if (ZA != INDEX_NONE)
		{
			InsertPending(World, ZA, Target);
		}
		else
		{
			FBattleZone& Zone = World.BattleZones.AddDefaulted_GetRef();
			Zone.Order = { Attacker, Target };
			Zone.Cursor = 1;   // 攻击者已行动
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
	const int32 Z = FindZoneOf(World, Person);
	if (Z == INDEX_NONE || GetCurrentActor(World, Z) != Person) { return false; }
	MarkActed(World, Person);
	AdvanceAll(World);
	return true;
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

	// --- 交战中的人（注册表序）---
	TArray<FPersonHandle> Engaged;
	World.GetEntities().ForEachPerson([&World, &Engaged](FPersonHandle H, const FPerson& P)
	{
		if (P.IsOnMap() && P.IsStanding() && IsEngaged(World, P)) { Engaged.Add(H); }
	});

	// --- 相距 ≤ ZoneRadius 连成区域（并查集）---
	const int32 N = Engaged.Num();
	TArray<int32> Parent;
	Parent.SetNum(N);
	for (int32 I = 0; I < N; ++I) { Parent[I] = I; }
	auto Find = [&Parent](int32 X) { while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; } return X; };
	const int32 Radius = FMath::Max(0, World.CombatParams.ZoneRadius);
	for (int32 I = 0; I < N; ++I)
	{
		const int32 TI = World.GetEntities().FindPerson(Engaged[I])->TileIndex;
		for (int32 J = I + 1; J < N; ++J)
		{
			const int32 TJ = World.GetEntities().FindPerson(Engaged[J])->TileIndex;
			if (World.GetGrid().GetDistance(TI, TJ) <= Radius)
			{
				const int32 A = Find(I), B = Find(J);
				if (A != B) { Parent[FMath::Max(A, B)] = FMath::Min(A, B); }
			}
		}
	}

	// --- 每个区域排队（区域按最早登记的成员排；随机键按注册表序掷）---
	TMap<int32, int32> RootToZone;
	TArray<TArray<TPair<FPersonHandle, FOrderKey>>> Members;
	for (int32 I = 0; I < N; ++I)
	{
		const int32 Root = Find(I);
		int32* Z = RootToZone.Find(Root);
		if (!Z) { Z = &RootToZone.Add(Root, Members.Num()); Members.AddDefaulted(); }
		const FPerson* P = World.GetEntities().FindPerson(Engaged[I]);
		FOrderKey Key = MakeKey(*P, World.GetSimulationStream().FRand());
		// 先手（先驱）：按数值的几率进先攻组（d2-d）
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner == Engaged[I] && E.Tags.Contains(FName(TEXT("先手"))))
			{
				Key.bFirst = World.bDebugSkillsAlwaysFire || World.GetSimulationStream().FRand() < E.Magnitude;
				break;
			}
		}
		Members[*Z].Add({ Engaged[I], Key });
	}
	for (TArray<TPair<FPersonHandle, FOrderKey>>& List : Members)
	{
		List.Sort([](const TPair<FPersonHandle, FOrderKey>& A, const TPair<FPersonHandle, FOrderKey>& B) { return Before(A.Value, B.Value); });
		FBattleZone& Zone = World.BattleZones.AddDefaulted_GetRef();
		for (const TPair<FPersonHandle, FOrderKey>& M : List) { Zone.Order.Add(M.Key); }
	}

	if (World.BattleZones.Num() > 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[XW] 第 %d 回合：%d 个战斗区域、%d 个交战中的人"), World.GetCurrentTurn(), World.BattleZones.Num(), N);
	}
	AdvanceAll(World);

	// --- 不在区域里、还没行动的失控者自由行动（注册表序）---
	TArray<FPersonHandle> FreeRogues;
	World.GetEntities().ForEachPerson([&World, &FreeRogues](FPersonHandle H, const FPerson& P)
	{
		if (P.bRogue && P.IsOnMap() && P.IsStanding()) { FreeRogues.Add(H); }
	});
	for (FPersonHandle H : FreeRogues)
	{
		if (FindZoneOf(World, H) != INDEX_NONE || HasActed(World, H) || !CanStand(World, H)) { continue; }
		XWCombat::RogueAct(World, H);
		MarkActed(World, H);
	}
}

} // namespace XWBattle
