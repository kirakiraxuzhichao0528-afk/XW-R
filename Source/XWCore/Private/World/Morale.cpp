// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Morale.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/Personality.h"
#include "Hex/HexGrid.h"
#include "World/Authority.h"
#include "World/BattleState.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/Errands.h"
#include "World/MoveOrders.h"
#include "World/Network.h"
#include "World/Serenity.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetMoraleBreakId(EMoraleBreak Kind)
{
	static const TCHAR* Ids[(int32)EMoraleBreak::Num] = { TEXT("None"), TEXT("Flee"), TEXT("Berserk"), TEXT("Freeze"), TEXT("Surrender") };
	return (int32)Kind < (int32)EMoraleBreak::Num ? Ids[(int32)Kind] : TEXT("None");
}

namespace
{
	const FMoraleParams& MP() { return XWParams::Get<FMoraleParams>(); }

	const FName TerrorKind(TEXT("Terror"));
	const FName AngerKind(TEXT("Anger"));
	const FName MoraleResentmentKind(TEXT("Resentment"));

	/** 散列出 [0, 1) 的数（不动随机流） */
	float MoraleHash(int32 A, int32 B, int32 C)
	{
		const uint32 H = HashCombine(HashCombine(::GetTypeHash(A * 2654435761u), ::GetTypeHash(B + 0x5BD1E995u)), ::GetTypeHash(C ^ 0x27D4EB2Fu));
		return (H % 1000000u) / 1000000.0f;
	}

	const FPerson* Standing(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->IsOnMap() && P->IsStanding() ? P : nullptr;
	}

	bool IsEngaged(const FXWWorld& World, const FPerson& P)
	{
		return P.LastEngagedTurn != INDEX_NONE && World.GetCurrentTurn() - P.LastEngagedTurn < FMath::Max(1, World.CombatParams.DisengageTurns);
	}

	/** 同一边：都有文明、彼此不敌对 */
	bool SameSide(const FXWWorld& World, const FPerson& A, const FPerson& B)
	{
		return A.Civilization.IsSet() && B.Civilization.IsSet() && !A.IsMonster() && !B.IsMonster() && !XWCombat::AreHostile(World, A, B);
	}

	/** 他所在战斗区域里的人（不在区域里就取他身边 ZoneRadius 格内交战中的人），含他自己 */
	void PeopleAround(const FXWWorld& World, FPersonHandle Who, TArray<FPersonHandle>& Out)
	{
		const int32 Zone = XWBattleState::FindZoneOf(World, Who);
		if (World.BattleZones.IsValidIndex(Zone))
		{
			for (int32 I = 0; I < World.BattleZones[Zone].Order.Num(); ++I)
			{
				if (!World.BattleZones[Zone].CityAt(I).IsSet()) { Out.AddUnique(World.BattleZones[Zone].Order[I]); }
			}
			Out.AddUnique(Who);
			return;
		}
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		if (!Me || !Me->IsOnMap()) { return; }
		const int32 Radius = FMath::Max(1, (int32)World.CombatParams.ZoneRadius);
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (P.IsOnMap() && (H == Who || IsEngaged(World, P)) && World.GetGrid().GetDistance(P.TileIndex, Me->TileIndex) <= Radius) { Out.AddUnique(H); }
		});
		Out.Sort();
	}

	void Note(FXWWorld& World, EWorldEventKind Kind, FPersonHandle Person, FName Id, FPersonHandle Other = FPersonHandle())
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		FWorldEvent E;
		E.Kind = Kind;
		E.Person = Person;
		E.Other = Other;
		E.Civ = P ? P->Civilization : FCivilizationHandle();
		E.Id = Id;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 他所在的小队（差事）的其他人 */
	void Squadmates(const FXWWorld& World, FPersonHandle Who, TArray<FPersonHandle>& Out)
	{
		const FErrand* E = XWErrands::FindActiveOf(World, Who);
		if (!E) { return; }
		if (E->Leader != Who) { Out.AddUnique(E->Leader); }
		for (FPersonHandle M : E->Members) { if (M != Who) { Out.AddUnique(M); } }
	}

	void Inspire(FXWWorld& World, FPersonHandle Who)
	{
		const FMoraleParams& P = MP();
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		if (!Me) { return; }
		XWNetwork::SetValue(World, FNetNode::Of(Who), TerrorKind, FNetNode::MakeSelf(), 0.0f, TEXT("Inspired"));
		World.Morale.BattleTerror.Remove(Who);
		const int32 Until = World.GetCurrentTurn() + FMath::Max(1, P.InspireTurns) - 1;
		TArray<FPersonHandle> Near;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
		{
			if (O.IsOnMap() && O.IsStanding() && (H == Who || SameSide(World, *Me, O)) && Me->IsOnMap() && World.GetGrid().GetDistance(O.TileIndex, Me->TileIndex) <= P.InspireRadius) { Near.Add(H); }
		});
		for (FPersonHandle H : Near)
		{
			World.Morale.Inspired.Add(H, Until);
			if (H != Who) { XWNetwork::Add(World, FNetNode::Of(H), TerrorKind, FNetNode::MakeSelf(), -P.InspireTerrorRelief, TEXT("Inspired")); }
		}
		Note(World, EWorldEventKind::MoraleInspired, Who, NAME_None);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s is inspired"), *Me->Name);
	}

	/** 崩溃记成状态，连累同队、同区域本方的人 */
	void Break(FXWWorld& World, FPersonHandle Who, EMoraleBreak Kind)
	{
		const FMoraleParams& P = MP();
		const int32 Turn = World.GetCurrentTurn();
		FMoraleBreakState S;
		S.Kind = Kind;
		S.Until = Kind == EMoraleBreak::Freeze ? Turn + FMath::Max(1, P.FreezeTurns) - 1
			: Kind == EMoraleBreak::Berserk ? Turn + FMath::Max(1, P.BerserkTurns) - 1
			: MAX_int32;   // 逃离、投降：到脱离交战
		World.Morale.Breaks.Add(Who, S);
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s breaks (%s)"), Me ? *Me->Name : TEXT("?"), GetMoraleBreakId(Kind));
		Note(World, EWorldEventKind::MoraleBroke, Who, GetMoraleBreakId(Kind));
		if (!Me) { return; }

		TArray<FPersonHandle> Mates;
		Squadmates(World, Who, Mates);
		TArray<FPersonHandle> Around;
		PeopleAround(World, Who, Around);
		for (FPersonHandle H : Around)
		{
			const FPerson* O = Standing(World, H);
			if (O && H != Who && SameSide(World, *Me, *O)) { Mates.AddUnique(H); }
		}
		Mates.Sort();
		TArray<FPersonHandle> Hit;
		for (FPersonHandle H : Mates)
		{
			if (!Standing(World, H)) { continue; }
			XWNetwork::Add(World, FNetNode::Of(H), TerrorKind, FNetNode::MakeSelf(), P.ContagionTerror, TEXT("MoraleContagion"));
			World.Morale.BattleTerror.FindOrAdd(H) += P.ContagionTerror;
			const FErrand* E = XWErrands::FindActiveOf(World, H);
			if (E && E == XWErrands::FindActiveOf(World, Who)) { XWNetwork::Add(World, FNetNode::Of(H), MoraleResentmentKind, FNetNode::Of(Who), P.ContagionResentment, TEXT("MoraleBroke")); }   // 同队的人怨他（L6 的羁绊读怨恨）
			Hit.Add(H);
		}
		for (FPersonHandle H : Hit) { XWMorale::CheckBottom(World, H, /*bInBattle*/ true); }   // 连锁：每人每场仗最多判一次
	}

	// --- 崩溃的人轮到时替他行动 ---------------------------------------------

	FPersonHandle Nearest(const FXWWorld& World, FPersonHandle Who, bool bEnemyOnly)
	{
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		FPersonHandle Best;
		int32 BestD = MAX_int32;
		if (!Me) { return Best; }
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
		{
			if (H == Who || !O.IsOnMap() || !O.IsStanding()) { return; }
			if (bEnemyOnly && !XWCombat::AreHostile(World, *Me, O)) { return; }
			const int32 D = World.GetGrid().GetDistance(O.TileIndex, Me->TileIndex);
			if (D < BestD || (D == BestD && H < Best)) { BestD = D; Best = H; }
		});
		return Best;
	}

	void Flee(FXWWorld& World, FPersonHandle Who)
	{
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		const FPerson* Foe = World.GetEntities().FindPerson(Nearest(World, Who, /*bEnemyOnly*/ true));
		if (!Me || !Foe) { return; }
		TArray<int32> Tiles;
		World.GetGrid().GetSpiral(Me->TileIndex, FMath::Max(1, MP().FleeSearchRadius), Tiles);
		const int32 Here = World.GetGrid().GetDistance(Me->TileIndex, Foe->TileIndex);
		int32 Goal = INDEX_NONE, GoalD = Here;
		for (int32 T : Tiles)
		{
			const int32 D = World.GetGrid().GetDistance(T, Foe->TileIndex);
			if (D <= GoalD || T == Me->TileIndex) { continue; }
			if (!XWMoveOrders::Plan(World, Who, T).bOk) { continue; }
			Goal = T;
			GoalD = D;
		}
		if (Goal == INDEX_NONE) { return; }
		XWMoveOrders::GoTo(World, Who, Goal);
		if (FPerson* P = World.GetEntities().FindPerson(Who)) { P->MoveGoal = INDEX_NONE; }   // 只走这一回合，下回合再看敌人在哪
	}

	void Berserk(FXWWorld& World, FPersonHandle Who)
	{
		const FPersonHandle Target = Nearest(World, Who, /*bEnemyOnly*/ false);
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		const FPerson* T = World.GetEntities().FindPerson(Target);
		if (!Me || !T) { return; }
		if (World.GetGrid().GetDistance(Me->TileIndex, T->TileIndex) <= FMath::Max(1, XWCombat::GetAttackRange(World, Who)))
		{
			XWCombat::PerformBasicAttack(World, Who, Target);
			XWCombat::MarkEngaged(World, Who);
			XWCombat::MarkEngaged(World, Target);
			return;
		}
		const FMovePlan Plan = XWMoveOrders::Plan(World, Who, T->TileIndex);   // 够不着：朝他走
		for (int32 I = Plan.Tiles.Num() - 2; I > 0; --I)
		{
			if (Plan.TurnOf.IsValidIndex(I) && Plan.TurnOf[I] <= 1 && World.MovePersonTo(Who, Plan.Tiles[I])) { break; }
		}
	}

	bool AutoAct(FXWWorld& World, FPersonHandle Who)
	{
		const FMoraleBreakState* S = World.Morale.Breaks.Find(Who);
		if (!S || S->Kind == EMoraleBreak::None) { return false; }
		switch (S->Kind)
		{
		case EMoraleBreak::Flee:    Flee(World, Who); break;
		case EMoraleBreak::Berserk: Berserk(World, Who); break;
		default: break;   // 呆住、投降：空过
		}
		return true;
	}

	FXWBattleAutoActRegistrar GMoraleAutoAct(&AutoAct);

	/** 读心气的条件（术式）由这里登记读法：心气就是民心那边的个人心气 */
	struct FMoraleReaderHook { FMoraleReaderHook() { XWEffectExec::SetMoraleReader(&XWSerenity::GetPersonMorale); } } GMoraleReader;

	// --- 听倒下 ---------------------------------------------------------------

	/** 队长倒下：序列最高的站着的队员接（同序列取句柄小的） */
	void PassLeadership(FXWWorld& World, FPersonHandle Fallen)
	{
		const FErrand* E = XWErrands::FindActiveOf(World, Fallen);
		if (!E || E->Leader != Fallen) { return; }
		FPersonHandle Next;
		int32 Best = -1;
		for (FPersonHandle M : E->Members)
		{
			const FPerson* P = World.GetEntities().FindPerson(M);
			if (!P || !P->IsStanding()) { continue; }
			if ((int32)P->Rank > Best || ((int32)P->Rank == Best && M < Next)) { Best = (int32)P->Rank; Next = M; }
		}
		if (Next.IsSet()) { XWErrands::SetLeader(World, E->Id, Next); }
	}

	void OnMoraleEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::Attacked && Event.Other.IsSet()) { XWMorale::OnHit(World, Event.Other, Event.Person); return; }   // 一下打中（战斗记的「最近发生的事」）
		if (Event.Kind != EWorldEventKind::Downed) { return; }
		const FPerson* Fallen = World.GetEntities().FindPerson(Event.Person);
		if (!Fallen || Fallen->IsMonster()) { return; }
		PassLeadership(World, Event.Person);
		if (!Fallen->Civilization.IsSet()) { return; }
		const FMoraleParams& P = MP();
		TArray<FPersonHandle> Around;
		PeopleAround(World, Event.Person, Around);
		if (Around.Num() == 0 && Event.Other.IsSet()) { PeopleAround(World, Event.Other, Around); }
		int32 Side = 0, Down = 0;
		TArray<FPersonHandle> Mine;
		for (FPersonHandle H : Around)
		{
			const FPerson* O = World.GetEntities().FindPerson(H);
			if (!O || (H != Event.Person && !SameSide(World, *Fallen, *O))) { continue; }
			++Side;
			if (O->IsIncapacitated()) { ++Down; }
			else if (H != Event.Person) { Mine.Add(H); }
		}
		const bool bHalf = Side > 1 && Down * 2 >= Side && (Down - 1) * 2 < Side;   // 这一下过了一半
		for (FPersonHandle H : Mine)
		{
			const bool bCherished = XWNetwork::Cares(World, H, Event.Person, P.CherishedLine);
			float Terror = bCherished ? P.CherishedDownTerror : P.AllyDownTerror;
			if (bHalf) { Terror += P.HalfDownTerror; }
			if (bCherished) { XWNetwork::Add(World, FNetNode::Of(H), AngerKind, FNetNode::MakeSelf(), P.CherishedDownAnger, TEXT("CherishedDowned")); }
			XWMorale::AddBattleTerror(World, H, Terror, TEXT("AllyDowned"));
		}
	}

	FXWEventListenerRegistrar GMoraleListener(&OnMoraleEvent, nullptr);
}

namespace XWMorale
{

bool IsPlayerDirected(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet() || !World.IsPlayerControlled(P->Civilization) || World.bAutopilot) { return false; }   // 托管长跑（L8c5b）：交战照规则兜底
	if (P->bProtagonist) { return true; }
	const FPersonHandle Hero = World.GetProtagonist();
	const FPerson* H = World.GetEntities().FindPerson(Hero);
	auto HomeOf = [&World](FPersonHandle X, const FPerson& Q)
	{
		const FCityHandle In = World.GetCities().GetCityOf(X);
		return In.IsSet() ? In : Q.FromCity;
	};
	const FCityHandle Home = HomeOf(Person, *P);
	const FCityHandle HeroHome = H ? HomeOf(Hero, *H) : World.GetCities().GetCapitalOf(P->Civilization);   // 还没有主角（犹格开局前）：按首都
	if (Home.IsSet() && Home == HeroHome) { return true; }
	if (!H) { return false; }
	const FErrand* E = XWErrands::FindActiveOf(World, Person);
	return E && E == XWErrands::FindActiveOf(World, Hero);
}

EMoraleBreak GetBreak(const FXWWorld& World, FPersonHandle Person)
{
	const FMoraleBreakState* S = World.Morale.Breaks.Find(Person);
	return S ? S->Kind : EMoraleBreak::None;
}

bool IsSurrendered(const FXWWorld& World, FPersonHandle Person)
{
	return GetBreak(World, Person) == EMoraleBreak::Surrender;
}

float GetInspireChance(const FXWWorld& World, FPersonHandle Person)
{
	const FMoraleParams& P = MP();
	const FPerson* Me = World.GetEntities().FindPerson(Person);
	const float Grace = Me && Me->Civilization.IsSet() ? XWAuthority::GetAverageRegard(World, Me->Civilization).Grace : P.InspireGracePivot;
	return FMath::Clamp(P.InspireBase + (Grace - P.InspireGracePivot) * P.InspirePerGrace, P.InspireMin, P.InspireMax);
}

EMoraleBreak PickBreak(const FPerson& Person)
{
	ECognitiveFunction Inferior = ECognitiveFunction::Ni;
	if (const FPersonalityTypeDef* Type = XWPersonality::FindType(Person.Personality.Type)) { Inferior = Type->Stack[3]; }
	else
	{
		float Low = TNumericLimits<float>::Max();
		for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F)
		{
			if (Person.Personality.Functions[F] < Low) { Low = Person.Personality.Functions[F]; Inferior = (ECognitiveFunction)F; }
		}
	}
	switch (Inferior)
	{
	case ECognitiveFunction::Se:
	case ECognitiveFunction::Fe: return EMoraleBreak::Berserk;
	case ECognitiveFunction::Ne:
	case ECognitiveFunction::Fi: return EMoraleBreak::Flee;
	case ECognitiveFunction::Si:
	case ECognitiveFunction::Ti: return EMoraleBreak::Freeze;
	default:                     return EMoraleBreak::Surrender;
	}
}

EMoraleBreak CheckBottom(FXWWorld& World, FPersonHandle Person, bool bInBattle, bool* bOutInspired)
{
	if (bOutInspired) { *bOutInspired = false; }
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || !P->IsStanding() || GetBreak(World, Person) != EMoraleBreak::None) { return EMoraleBreak::None; }
	if (bInBattle && World.Morale.Checked.Contains(Person)) { return EMoraleBreak::None; }
	if (XWSerenity::GetPersonMorale(World, Person) > MP().BreakLine) { return EMoraleBreak::None; }
	const int32 Turn = World.GetCurrentTurn();
	if (bInBattle) { World.Morale.Checked.Add(Person, Turn); }
	const float Roll = (World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : MoraleHash(Person.Index, Turn, bInBattle ? 1 : 2)) * 100.0f;   // 场景可固定（`OpRoll`）
	if (Roll < GetInspireChance(World, Person))
	{
		if (bOutInspired) { *bOutInspired = true; }
		Inspire(World, Person);
		return EMoraleBreak::None;
	}
	const EMoraleBreak Kind = PickBreak(*P);
	if (bInBattle) { Break(World, Person, Kind); }
	else { Note(World, EWorldEventKind::MoraleBroke, Person, GetMoraleBreakId(Kind)); }
	return Kind;
}

void AddBattleTerror(FXWWorld& World, FPersonHandle Person, float Amount, FName Reason)
{
	if (Amount <= 0.0f || !World.GetEntities().FindPerson(Person)) { return; }
	const float Before = XWNetwork::Get(World, FNetNode::Of(Person), TerrorKind, FNetNode::MakeSelf());
	XWNetwork::Add(World, FNetNode::Of(Person), TerrorKind, FNetNode::MakeSelf(), Amount, Reason);
	const float Added = XWNetwork::Get(World, FNetNode::Of(Person), TerrorKind, FNetNode::MakeSelf()) - Before;
	if (Added > 0.0f) { World.Morale.BattleTerror.FindOrAdd(Person) += Added; }
	CheckBottom(World, Person, /*bInBattle*/ true);
}

float GetDamageFactor(const FXWWorld& World, FPersonHandle Attacker)
{
	const int32* Until = World.Morale.Inspired.Find(Attacker);
	return Until && *Until >= World.GetCurrentTurn() ? 1.0f + MP().InspireDamagePct / 100.0f : 1.0f;
}

void OnHit(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target)
{
	const FPerson* A = World.GetEntities().FindPerson(Attacker);
	const FPerson* B = World.GetEntities().FindPerson(Target);
	if (!A || !B || Attacker == Target) { return; }
	if (const FErrand* E = XWErrands::FindActiveOf(World, Attacker); E && E->Leader == Attacker) { World.Morale.Focus.Add(Attacker, Target); }
	if (!B->IsMonster() && B->Civilization.IsSet() && B->IsStanding() && (int32)A->Rank > (int32)B->Rank)
	{
		AddBattleTerror(World, Target, MP().HitByHigherTerror, TEXT("HitByHigher"));
	}
	else if (!B->IsMonster() && B->Civilization.IsSet()) { CheckBottom(World, Target, /*bInBattle*/ true); }   // 术式加的恐惧在打中时一起判
}

FPersonHandle GetFocus(const FXWWorld& World, FPersonHandle Person)
{
	const FErrand* E = XWErrands::FindActiveOf(World, Person);
	if (!E || E->Leader == Person) { return FPersonHandle(); }
	const FPersonHandle* T = World.Morale.Focus.Find(E->Leader);
	return T && Standing(World, *T) ? *T : FPersonHandle();
}

void FollowLeaders(FXWWorld& World)
{
	for (int32 I = 0; I < World.Errands.List.Num(); ++I)   // 按派出的先后 —— 确定性
	{
		const FErrand E = World.Errands.List[I];
		if (E.Status != EErrandStatus::Active || E.Kind == TEXT("Explore")) { continue; }   // 探索的队由探索带着走（L5d）
		const FPerson* L = Standing(World, E.Leader);
		if (!L) { continue; }
		const int32 LeaderTile = L->TileIndex;
		for (FPersonHandle M : E.Members)
		{
			const FPerson* P = Standing(World, M);
			if (!P || XWBattleState::FindZoneOf(World, M) != INDEX_NONE || World.GetGrid().GetDistance(P->TileIndex, LeaderTile) <= 1) { continue; }
			TArray<int32> Ring;
			World.GetGrid().GetNeighbors(LeaderTile, Ring);
			int32 Goal = INDEX_NONE, GoalD = MAX_int32;
			for (int32 T : Ring)
			{
				const int32 D = World.GetGrid().GetDistance(T, P->TileIndex);
				if (D < GoalD && XWMoveOrders::Plan(World, M, T).bOk) { GoalD = D; Goal = T; }
			}
			if (Goal == INDEX_NONE) { continue; }
			XWMoveOrders::GoTo(World, M, Goal);
			if (FPerson* Q = World.GetEntities().FindPerson(M)) { Q->MoveGoal = INDEX_NONE; }   // 跟的是队长，不记目的地
		}
	}
}

void TickTurn(FXWWorld& World)
{
	const FMoraleParams& P = MP();
	const int32 Turn = World.GetCurrentTurn();
	auto Engaged = [&World](FPersonHandle H)
	{
		const FPerson* Q = World.GetEntities().FindPerson(H);
		return Q && IsEngaged(World, *Q);
	};
	for (auto It = World.Morale.Breaks.CreateIterator(); It; ++It)
	{
		if (!World.GetEntities().FindPerson(It.Key()) || It.Value().Until < Turn || !Engaged(It.Key())) { It.RemoveCurrent(); }
	}
	for (auto It = World.Morale.Checked.CreateIterator(); It; ++It) { if (!Engaged(It.Key())) { It.RemoveCurrent(); } }
	for (auto It = World.Morale.Inspired.CreateIterator(); It; ++It) { if (It.Value() < Turn || !World.GetEntities().FindPerson(It.Key())) { It.RemoveCurrent(); } }
	for (auto It = World.Morale.Focus.CreateIterator(); It; ++It) { if (!Engaged(It.Key())) { It.RemoveCurrent(); } }
	TArray<FPersonHandle> Keys;
	World.Morale.BattleTerror.GetKeys(Keys);
	Keys.Sort();
	for (FPersonHandle H : Keys)
	{
		if (!World.GetEntities().FindPerson(H)) { World.Morale.BattleTerror.Remove(H); continue; }
		if (Engaged(H)) { continue; }
		float& Left = World.Morale.BattleTerror[H];
		const float Step = FMath::Min(Left, P.DisengagedTerrorDecay);
		if (Step > 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TerrorKind, FNetNode::MakeSelf(), -Step, TEXT("BattleOver")); }
		Left -= Step;
		if (Left <= 0.01f) { World.Morale.BattleTerror.Remove(H); }
	}
}

} // namespace XWMorale
