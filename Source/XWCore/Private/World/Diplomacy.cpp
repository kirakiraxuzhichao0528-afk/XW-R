// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Diplomacy.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

const TCHAR* GetDiplomaticStateName(EDiplomaticState State)
{
	switch (State)
	{
	case EDiplomaticState::Peace:   return TEXT("和平");
	case EDiplomaticState::Guarded: return TEXT("戒备");
	case EDiplomaticState::War:     return TEXT("交战");
	default:                        return TEXT("?");
	}
}

const TCHAR* GetDiploOrderName(EDiploOrder Order)
{
	switch (Order)
	{
	case EDiploOrder::Guard:        return TEXT("宣布戒备");
	case EDiploOrder::LiftGuard:    return TEXT("解除戒备");
	case EDiploOrder::FormalWar:    return TEXT("正式宣战");
	case EDiploOrder::SurpriseWar:  return TEXT("突袭宣战");
	case EDiploOrder::ProposePeace: return TEXT("提议议和");
	case EDiploOrder::AcceptPeace:  return TEXT("同意议和");
	case EDiploOrder::RejectPeace:  return TEXT("拒绝议和");
	default:                        return TEXT("?");
	}
}

const TCHAR* GetDiploOrderResultName(EDiploOrderResult Result)
{
	switch (Result)
	{
	case EDiploOrderResult::Ok:              return TEXT("Ok");
	case EDiploOrderResult::BadCivilization: return TEXT("BadCivilization");
	case EDiploOrderResult::NoKing:          return TEXT("NoKing");
	case EDiploOrderResult::KingAway:        return TEXT("KingAway");
	case EDiploOrderResult::WrongState:      return TEXT("WrongState");
	case EDiploOrderResult::InTruce:         return TEXT("InTruce");
	case EDiploOrderResult::GuardTooShort:   return TEXT("GuardTooShort");
	case EDiploOrderResult::NotUnlocked:     return TEXT("NotUnlocked");
	case EDiploOrderResult::NoOffer:         return TEXT("NoOffer");
	default:                                 return TEXT("?");
	}
}

namespace XWDiplomacy
{

namespace
{
	/** 不看文明关系的那部分敌我（怪物、失控者、无文明的人）；返回 true 表示已经有结论 */
	bool ResolveWithoutRelations(const FPerson& A, const FPerson& B, bool& bOutHostile)
	{
		if (A.IsMonster() || B.IsMonster()) { bOutHostile = !(A.IsMonster() && B.IsMonster()); return true; }
		if (A.bRogue || B.bRogue) { bOutHostile = true; return true; }
		if (A.Civilization.IsSet() && B.Civilization.IsSet())
		{
			if (A.Civilization == B.Civilization) { bOutHostile = false; return true; }
			return false;   // 不同文明：看关系
		}
		if (A.Civilization.IsSet() || B.Civilization.IsSet()) { bOutHostile = true; return true; }   // 有文明对无文明：照旧敌对
		bOutHostile = !(A.BelievedGod.IsSet() && A.BelievedGod == B.BelievedGod);
		return true;
	}
}

EDiplomaticState GetState(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	if (!A.IsSet() || !B.IsSet() || A == B) { return EDiplomaticState::Peace; }
	const FDiplomaticTie* Tie = FindTie(Entities, A, B);
	return Tie && Tie->State < (uint8)EDiplomaticState::Num ? (EDiplomaticState)Tie->State : EDiplomaticState::Peace;
}

const FDiplomaticTie* FindTie(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	if (!A.IsSet() || !B.IsSet() || A == B) { return nullptr; }
	const FCivilization* Civ = Entities.FindCivilization(A);
	return Civ ? Civ->Relations.Find(B) : nullptr;
}

EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(World.GetEntities(), A, B);
}

bool SetState(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State, int32 Turn)
{
	if (!A.IsSet() || !B.IsSet() || A == B || State == EDiplomaticState::Num) { return false; }
	FCivilization* CA = Entities.FindCivilization(A);
	FCivilization* CB = Entities.FindCivilization(B);
	if (!CA || !CB) { return false; }
	if (State == EDiplomaticState::Peace)   // 和平就是「没记」
	{
		CA->Relations.Remove(B);
		CB->Relations.Remove(A);
	}
	else
	{
		FDiplomaticTie Tie;
		Tie.State = (uint8)State;
		Tie.SinceTurn = Turn;
		CA->Relations.Add(B, Tie);
		CB->Relations.Add(A, Tie);
	}
	return true;
}

bool IsAtWar(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
{
	return GetState(Entities, A, B) == EDiplomaticState::War;
}

bool AreHostile(const FEntityRegistry& Entities, const FPerson& A, const FPerson& B)
{
	bool bHostile = false;
	if (ResolveWithoutRelations(A, B, bHostile)) { return bHostile; }
	return IsAtWar(Entities, A.Civilization, B.Civilization);
}

bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B)
{
	return AreHostile(World.GetEntities(), A, B);
}

bool BlocksZoneOfControl(const FEntityRegistry& Entities, const FPerson& Viewer, const FPerson& Other)
{
	bool bHostile = false;
	if (ResolveWithoutRelations(Viewer, Other, bHostile)) { return bHostile; }
	return GetState(Entities, Viewer.Civilization, Other.Civilization) != EDiplomaticState::Peace;   // 交战与戒备都挡
}


// --- 宣战与议和（w2）---------------------------------------------------------

FPersonHandle GetKing(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
	return Capital && Capital->Civilization == Civ ? Capital->Governor : FPersonHandle();
}

namespace
{
	FDiplomaticTie* FindTieMutable(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
	{
		FCivilization* Civ = Entities.FindCivilization(A);
		return Civ ? Civ->Relations.Find(B) : nullptr;
	}

	bool InTruce(const FDiplomaticTie* Tie) { return Tie && Tie->TruceUntil != INDEX_NONE; }

	/** Proposer 提的议和还在不在（没过期） */
	bool HasLiveOffer(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Answerer)
	{
		const FDiplomaticTie* Tie = FindTie(World.GetEntities(), Proposer, Answerer);
		return Tie && Tie->State == (uint8)EDiplomaticState::War && Tie->PeaceOfferTurn != INDEX_NONE
			&& World.GetCurrentTurn() - Tie->PeaceOfferTurn <= World.DiplomacyParams.PeaceOfferTurns;
	}

	void NoteChronicle(FXWWorld& World, EChronicleKind Kind, FCivilizationHandle Civ, FCivilizationHandle Other, int32 Count)
	{
		const FCivilization* A = World.GetEntities().FindCivilization(Civ);
		const FCivilization* B = World.GetEntities().FindCivilization(Other);
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Civ = Civ;
		Entry.OtherCiv = Other;
		Entry.SubjectName = A ? A->Name : FString();
		Entry.OtherName = B ? B->Name : FString();
		Entry.Count = Count;
		XWChronicle::Note(World, MoveTemp(Entry));
	}
}

EDiploOrderResult CanIssue(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(By);
	if (!Civ || !Entities.FindCivilization(Target) || By == Target || Order >= EDiploOrder::Num) { return EDiploOrderResult::BadCivilization; }

	// 王要在首都城里、站着
	const FPersonHandle KingHandle = GetKing(World, By);
	const FPerson* King = Entities.FindPerson(KingHandle);
	if (!King) { return EDiploOrderResult::NoKing; }
	if (King->State != EPersonState::InCity || !King->IsStanding() || World.GetCities().GetCityOf(KingHandle) != World.GetCities().GetCapitalOf(By))
	{
		return EDiploOrderResult::KingAway;
	}

	const EDiplomaticState State = GetState(Entities, By, Target);
	const FDiplomaticTie* Tie = FindTie(Entities, By, Target);
	switch (Order)
	{
	case EDiploOrder::Guard:
		return State == EDiplomaticState::Peace ? EDiploOrderResult::Ok : EDiploOrderResult::WrongState;

	case EDiploOrder::LiftGuard:
		return State == EDiplomaticState::Guarded ? EDiploOrderResult::Ok : EDiploOrderResult::WrongState;

	case EDiploOrder::FormalWar:
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::WrongState; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		if (!Civ->Progress.HasResearched(FName(TEXT("Civic.EarlyEmpire")))) { return EDiploOrderResult::NotUnlocked; }
		if (World.GetCurrentTurn() - Tie->SinceTurn < World.DiplomacyParams.GuardTurnsBeforeWar) { return EDiploOrderResult::GuardTooShort; }
		return EDiploOrderResult::Ok;

	case EDiploOrder::SurpriseWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return InTruce(Tie) ? EDiploOrderResult::InTruce : EDiploOrderResult::Ok;

	case EDiploOrder::ProposePeace:
		return State == EDiplomaticState::War ? EDiploOrderResult::Ok : EDiploOrderResult::WrongState;

	case EDiploOrder::AcceptPeace:
	case EDiploOrder::RejectPeace:
		if (State != EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return HasLiveOffer(World, Target, By) ? EDiploOrderResult::Ok : EDiploOrderResult::NoOffer;

	default:
		return EDiploOrderResult::BadCivilization;
	}
}

EDiploOrderResult Issue(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order)
{
	const EDiploOrderResult Result = CanIssue(World, By, Target, Order);
	if (Result != EDiploOrderResult::Ok) { return Result; }

	FEntityRegistry& Entities = World.GetEntities();
	const int32 Turn = World.GetCurrentTurn();
	const FDiplomacyParams& P = World.DiplomacyParams;
	switch (Order)
	{
	case EDiploOrder::Guard:
		SetState(Entities, By, Target, EDiplomaticState::Guarded, Turn);
		break;

	case EDiploOrder::LiftGuard:
		SetState(Entities, By, Target, EDiplomaticState::Peace, Turn);
		break;

	case EDiploOrder::FormalWar:
	case EDiploOrder::SurpriseWar:
	{
		const bool bSurprise = Order == EDiploOrder::SurpriseWar;
		SetState(Entities, By, Target, EDiplomaticState::War, Turn);
		FindTieMutable(Entities, By, Target)->bDeclaredByUs = true;
		FindTieMutable(Entities, By, Target)->bSurprise = bSurprise;
		FindTieMutable(Entities, Target, By)->bSurprise = bSurprise;
		FCivilization* Civ = Entities.FindCivilization(By);
		Civ->WarWeariness = FMath::Min(Civ->WarWeariness + (bSurprise ? P.WearinessSurpriseWar : P.WearinessFormalWar), P.WearinessMax);
		NoteChronicle(World, EChronicleKind::WarDeclared, By, Target, bSurprise ? 1 : 0);
		break;
	}

	case EDiploOrder::ProposePeace:
		FindTieMutable(Entities, By, Target)->PeaceOfferTurn = Turn;
		break;

	case EDiploOrder::AcceptPeace:
		// 停战：戒备 N 回合，期间谁都不能宣战，到了自动回和平
		SetState(Entities, By, Target, EDiplomaticState::Guarded, Turn);
		FindTieMutable(Entities, By, Target)->TruceUntil = Turn + P.TruceTurns;
		FindTieMutable(Entities, Target, By)->TruceUntil = Turn + P.TruceTurns;
		NoteChronicle(World, EChronicleKind::PeaceMade, Target, By, 0);
		break;

	case EDiploOrder::RejectPeace:
		FindTieMutable(Entities, Target, By)->PeaceOfferTurn = INDEX_NONE;
		break;

	default:
		break;
	}
	return EDiploOrderResult::Ok;
}

void TickDiplomacy(FXWWorld& World)
{
	FEntityRegistry& Entities = World.GetEntities();
	const FDiplomacyParams& P = World.DiplomacyParams;
	// 这里在回合结算里跑，回合号还没 +1：按「下一回合」判过期，下一回合一开始就已经是新状态
	const int32 Next = World.GetCurrentTurn() + 1;

	TArray<FCivilizationHandle> Civs;
	Entities.ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });   // 槽位序 —— 确定性

	TArray<TPair<FCivilizationHandle, FCivilizationHandle>> TrucesOver;
	for (FCivilizationHandle H : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		int32 OwnWars = 0;
		for (TPair<FCivilizationHandle, FDiplomaticTie>& Pair : Civ->Relations)
		{
			FDiplomaticTie& Tie = Pair.Value;
			if (Tie.PeaceOfferTurn != INDEX_NONE && Next - Tie.PeaceOfferTurn > P.PeaceOfferTurns) { Tie.PeaceOfferTurn = INDEX_NONE; }
			if (Tie.TruceUntil != INDEX_NONE && Next >= Tie.TruceUntil && !TrucesOver.Contains(TPair<FCivilizationHandle, FCivilizationHandle>(Pair.Key, H)))
			{
				TrucesOver.Add({ H, Pair.Key });
			}
			if (Tie.State == (uint8)EDiplomaticState::War && Tie.bDeclaredByUs) { ++OwnWars; }
		}
		Civ->WarWeariness = OwnWars > 0
			? FMath::Min(Civ->WarWeariness + P.WearinessPerWarTurn * OwnWars, P.WearinessMax)
			: FMath::Max(Civ->WarWeariness - P.WearinessRecoveryPerTurn, 0.0f);
	}
	for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : TrucesOver)
	{
		SetState(Entities, Pair.Key, Pair.Value, EDiplomaticState::Peace, Next);
	}
}

float GetWearinessLoyalty(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return C ? -FMath::Min(C->WarWeariness, World.DiplomacyParams.WearinessMax) : 0.0f;
}

} // namespace XWDiplomacy
