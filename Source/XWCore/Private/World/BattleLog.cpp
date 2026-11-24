// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleLog.h"

#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/Diplomacy.h"
#include "World/GodWar.h"
#include "World/Pacts.h"
#include "World/Serenity.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/CombatStats.h"

namespace XWBattleLog
{
	struct FLog
	{
		TArray<FBattleRecord> Records;
		int32 Turn = INDEX_NONE;
		int32 Round = 0;
		bool bActSince = true;
		/** 这一年里人在哪一场（记录序号） */
		TMap<FPersonHandle, int32> Where;
	};
}

namespace
{
	using XWBattleLog::FLog;

	/** 只在内存：放在世界临时块（测试一个进程开很多个世界，换世界就是新的一份；读档清空） */
	FLog& LogOf(const FXWWorld& World)
	{
		TSharedPtr<FLog>& Log = World.Scratch.BattleLog.Log;
		if (!Log.IsValid()) { Log = MakeShared<FLog>(); }
		return *Log;
	}

	FLog* FindLog(const FXWWorld& World) { return World.Scratch.BattleLog.Log.Get(); }

	/** 换年：只留这一年与上一年；回合倒退了（读档、换局）就整个清掉 */
	void Roll(FLog& L, int32 Turn)
	{
		if (L.Turn == Turn) { return; }
		if (L.Turn != INDEX_NONE && Turn < L.Turn) { L.Records.Reset(); }
		L.Records.RemoveAll([Turn](const FBattleRecord& R) { return R.Turn < Turn - 1; });
		L.Turn = Turn;
		L.Round = 0;
		L.bActSince = true;
		L.Where.Reset();
	}

	FBattleUnit Snap(const FXWWorld& World, FPersonHandle H, FCityHandle City)
	{
		FBattleUnit U;
		U.Person = H;
		U.City = City;
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return U; }
		U.Name = P->Name;
		U.Civ = P->Civilization;
		if (City.IsSet()) { if (const FCity* C = World.GetCities().Find(City)) { U.Civ = C->Civilization; } }
		U.bMonster = P->IsMonster();
		U.Health = XWCombat::GetHealth(*P, World.CombatParams);
		U.MaxHealth = FMath::Max(U.Health, XWCombat::GetStatsIn(World, H, *P).MaxHealth);
		U.Morale = U.bMonster ? 0.0f : XWSerenity::GetPersonMorale(World, H);
		U.bStanding = P->IsStanding();
		const int32* Until = World.Morale.Inspired.Find(H);
		U.bInspired = Until && *Until >= World.GetCurrentTurn();
		U.Break = XWMorale::GetBreak(World, H);
		U.Tile = P->IsOnMap() ? P->TileIndex : INDEX_NONE;
		return U;
	}

	void OnRound(const FXWWorld& World)
	{
		FLog& L = LogOf(World);
		Roll(L, World.GetCurrentTurn());
		if (World.BattleZones.Num() == 0) { return; }
		const int32 Turn = L.Turn;
		if (L.bActSince || L.Round == 0)
		{
			++L.Round;
			L.bActSince = false;
		}
		else
		{
			// 同一轮里又排了一次（补满之后重排）：这一轮的快照换成新的
			for (FBattleRecord& R : L.Records) { if (R.Turn == Turn && R.Rounds.Num() > 0 && R.Rounds.Last().Round == L.Round) { R.Rounds.Pop(); } }
		}
		for (const FBattleZone& Z : World.BattleZones)
		{
			TArray<FBattleUnit> Units;
			FCivilizationHandle A, B;
			FCityHandle City;
			FGodHandle God;
			bool bGodWar = false, bShub = false;
			for (int32 I = 0; I < Z.Order.Num(); ++I)
			{
				const FBattleUnit U = Snap(World, Z.Order[I], Z.CityAt(I));
				if (!City.IsSet() && U.City.IsSet()) { City = U.City; }
				if (U.Civ.IsSet() && !U.bMonster)
				{
					if (!A.IsSet()) { A = U.Civ; }
					else if (U.Civ != A && !B.IsSet()) { B = U.Civ; }
				}
				for (const FGodWar& Gw : World.GodWars.Active)
				{
					if (Gw.Unit == Z.Order[I]) { bGodWar = !Gw.bShub; bShub = Gw.bShub; God = Gw.God; A = Gw.Civ; }
				}
				Units.Add(U);
			}
			if (Units.Num() == 0) { continue; }
			// 并进已有的一场：同一年、同一对交战方；对怪物的还要和上一轮有同一个人
			int32 Found = INDEX_NONE;
			for (int32 R = 0; R < L.Records.Num() && Found == INDEX_NONE; ++R)
			{
				const FBattleRecord& Rec = L.Records[R];
				if (Rec.Turn != Turn || Rec.bGodWar != bGodWar || Rec.bShub != bShub || Rec.God != God) { continue; }
				const bool bPair = (Rec.CivA == A && Rec.CivB == B) || (Rec.CivA == B && Rec.CivB == A);
				if (!bPair) { continue; }
				if (B.IsSet() || bGodWar || bShub) { Found = R; break; }
				for (const FBattleUnit& U : Units) { if (const int32* At = L.Where.Find(U.Person); At && *At == R) { Found = R; break; } }
			}
			if (Found == INDEX_NONE)
			{
				FBattleRecord Rec;
				Rec.Turn = Turn;
				Rec.CivA = A;
				Rec.CivB = B;
				Rec.God = God;
				Rec.bGodWar = bGodWar;
				Rec.bShub = bShub;
				Rec.City = City;
				Rec.Tile = Units[0].Tile;
				if (City.IsSet()) { if (const FCity* C = World.GetCities().Find(City)) { Rec.Tile = C->CenterTile; } }
				if (A.IsSet() && B.IsSet() && (XWPacts::FindWar(World, A, B) || XWPacts::FindWar(World, B, A)))
				{
					Rec.ScoreA = XWPacts::GetWarScore(World, A, B);
					Rec.ScoreB = XWPacts::GetWarScore(World, B, A);
					Rec.bScore = true;
				}
				Found = L.Records.Add(MoveTemp(Rec));
			}
			FBattleRecord& Rec = L.Records[Found];
			if (!Rec.City.IsSet() && City.IsSet()) { Rec.City = City; }
			if (Rec.Rounds.Num() == 0 || Rec.Rounds.Last().Round != L.Round)
			{
				FBattleRound& Round = Rec.Rounds.AddDefaulted_GetRef();
				Round.Round = L.Round;
			}
			FBattleRound& Round = Rec.Rounds.Last();
			for (const FBattleUnit& U : Units)
			{
				Round.Order.Add(U.Person);
				Round.Units.Add(U);
				L.Where.Add(U.Person, Found);
			}
		}
	}

	void OnEvent(FXWWorld& World, const FWorldEvent& E)
	{
		EBattleActKind Kind;
		switch (E.Kind)
		{
		case EWorldEventKind::Attacked:
		case EWorldEventKind::CityAttacked:   Kind = EBattleActKind::Hit; break;
		case EWorldEventKind::Evaded:         Kind = EBattleActKind::Evade; break;
		case EWorldEventKind::Downed:         Kind = EBattleActKind::Downed; break;
		case EWorldEventKind::MoraleBroke:    Kind = EBattleActKind::Broke; break;
		case EWorldEventKind::MoraleInspired: Kind = EBattleActKind::Inspired; break;
		case EWorldEventKind::Captured:       Kind = EBattleActKind::Captured; break;
		default: return;
		}
		FLog* L = FindLog(World);
		if (!L || L->Turn != World.GetCurrentTurn()) { return; }
		const int32* At = L->Where.Find(E.Person);
		if (!At) { At = L->Where.Find(E.Other); }
		if (!At || !L->Records.IsValidIndex(*At)) { return; }
		FBattleAct Act;
		Act.Round = FMath::Max(1, L->Round);
		Act.Kind = Kind;
		Act.Actor = E.Other;
		Act.Target = E.Person;
		Act.City = E.City;
		Act.Amount = E.Amount;
		Act.Id = E.Id;
		L->Records[*At].Acts.Add(Act);
		L->bActSince = true;
	}

	struct FRegister
	{
		FRegister()
		{
			XWEvents::AddRawListener(&OnEvent);
			XWBattle::AddRoundListener(&OnRound);
		}
	};
	FRegister GRegister;
}

namespace XWBattleLog
{
	const TArray<FBattleRecord>& GetAll(const FXWWorld& World)
	{
		return LogOf(World).Records;
	}

	int32 GetLatestTurn(const FXWWorld& World)
	{
		int32 Best = INDEX_NONE;
		for (const FBattleRecord& R : LogOf(World).Records) { Best = FMath::Max(Best, R.Turn); }
		return Best;
	}

	void AddSample(FXWWorld& World, FPersonHandle Ours, FPersonHandle Foe)
	{
		const FPerson* A = World.GetEntities().FindPerson(Ours);
		const FPerson* B = World.GetEntities().FindPerson(Foe);
		if (!A || !B) { return; }
		FLog& L = LogOf(World);
		Roll(L, World.GetCurrentTurn());
		FBattleRecord& R = L.Records.AddDefaulted_GetRef();
		R.Turn = World.GetCurrentTurn();
		R.CivA = A->Civilization;
		R.CivB = B->IsMonster() ? FCivilizationHandle() : B->Civilization;
		R.Tile = A->TileIndex;
		auto Unit = [](FPersonHandle H, const FPerson& P, float Health)
		{
			FBattleUnit U;
			U.Person = H; U.Civ = P.Civilization; U.Name = P.Name; U.Tile = P.TileIndex; U.bMonster = P.IsMonster();
			U.MaxHealth = FMath::Max(1.0f, P.GetHeldDivinity()); U.Health = FMath::Clamp(Health, 0.0f, U.MaxHealth); U.Morale = 60.0f; U.bStanding = U.Health > 0.0f;
			return U;
		};
		const float HA = FMath::Max(1.0f, A->GetHeldDivinity()), HB = FMath::Max(1.0f, B->GetHeldDivinity());
		for (int32 Round = 1; Round <= 2; ++Round)
		{
			FBattleRound& Rd = R.Rounds.AddDefaulted_GetRef();
			Rd.Round = Round;
			Rd.Order = { Ours, Foe };
			Rd.Units = { Unit(Ours, *A, Round == 1 ? HA : HA * 0.8f), Unit(Foe, *B, Round == 1 ? HB : HB * 0.5f) };
		}
		auto Act = [&R](int32 Round, EBattleActKind Kind, FPersonHandle Actor, FPersonHandle Target, float Amount)
		{
			FBattleAct& X = R.Acts.AddDefaulted_GetRef();
			X.Round = Round; X.Kind = Kind; X.Actor = Actor; X.Target = Target; X.Amount = Amount;
		};
		Act(1, EBattleActKind::Hit, Ours, Foe, HB * 0.5f);
		Act(1, EBattleActKind::Hit, Foe, Ours, HA * 0.2f);
		Act(2, EBattleActKind::Hit, Ours, Foe, HB * 0.5f);
		Act(2, EBattleActKind::Downed, Ours, Foe, 0.0f);
	}

	void GetVisible(const FXWWorld& World, FCivilizationHandle Viewer, int32 Turn, TArray<const FBattleRecord*>& Out)
	{
		Out.Reset();
		if (Turn == INDEX_NONE) { Turn = GetLatestTurn(World); }
		TArray<const FBattleRecord*> Others;
		for (const FBattleRecord& R : LogOf(World).Records)
		{
			if (R.Turn != Turn) { continue; }
			const bool bOurs = !Viewer.IsSet() || R.CivA == Viewer || R.CivB == Viewer;
			const bool bKnown = R.CivA.IsSet() && XWDiplomacy::Knows(World, Viewer, R.CivA) && (!R.CivB.IsSet() || XWDiplomacy::Knows(World, Viewer, R.CivB));
			if (bOurs) { Out.Add(&R); }
			else if (bKnown) { Others.Add(&R); }
		}
		Out.Append(Others);
	}
}
