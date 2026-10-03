// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Diplomacy.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Chronicle.h"
#include "World/TradeRoutes.h"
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
	case EDiploOrder::HolyWar:      return TEXT("圣战");
	case EDiploOrder::ProposePeace: return TEXT("提议议和");
	case EDiploOrder::AcceptPeace:  return TEXT("同意议和");
	case EDiploOrder::RejectPeace:  return TEXT("拒绝议和");
	case EDiploOrder::SendDelegation: return TEXT("派代表团");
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
	case EDiploOrderResult::FaithConflict:   return TEXT("FaithConflict");
	case EDiploOrderResult::FaithTooLow:     return TEXT("FaithTooLow");
	case EDiploOrderResult::NotExplored:     return TEXT("NotExplored");
	case EDiploOrderResult::NoGold:          return TEXT("NoGold");
	case EDiploOrderResult::AlreadySent:     return TEXT("AlreadySent");
	default:                                 return TEXT("?");
	}
}

const TCHAR* GetOpinionSourceName(EOpinionSource Source)
{
	switch (Source)
	{
	case EOpinionSource::WarOnUs:       return TEXT("对我宣战");
	case EOpinionSource::WarOnOthers:   return TEXT("对别国宣战");
	case EOpinionSource::TookOurCities: return TEXT("占了我的城");
	case EOpinionSource::MadePeace:     return TEXT("和我议和");
	case EOpinionSource::AtWar:         return TEXT("正在交战");
	case EOpinionSource::Delegation:    return TEXT("代表团");
	case EOpinionSource::TradeRoutes:   return TEXT("商路");
	case EOpinionSource::FaithFriction: return TEXT("信仰摩擦");
	default:                            return TEXT("?");
	}
}

static_assert(FOpinionMemory::Num == (int32)EOpinionSource::AtWar, "记账部分的类数要和 EOpinionSource 前几项对上");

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
		if (State == EDiplomaticState::War)   // 开战：双方的代表团都撤回（w3）
		{
			CA->DelegationsSent.Remove(B);
			CB->DelegationsSent.Remove(A);
		}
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

	/** From 对 Toward 的关系值记一笔（w3） */
	void AddMemory(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, EOpinionSource Kind, float Value)
	{
		FCivilization* Civ = World.GetEntities().FindCivilization(From);
		if (!Civ || !Toward.IsSet() || From == Toward || (int32)Kind >= FOpinionMemory::Num) { return; }
		const float Limit = World.DiplomacyParams.OpinionLimit;
		float& Slot = Civ->OpinionMemory.FindOrAdd(Toward).Values[(int32)Kind];
		Slot = FMath::Clamp(Slot + Value, -Limit, Limit);
	}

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
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::WrongState; }
		// 信仰摩擦任一方向还在第一道线上：解不了（w2b）
		if (GetFaithFriction(Entities, By, Target) >= World.DiplomacyParams.FrictionGuardLine
			|| GetFaithFriction(Entities, Target, By) >= World.DiplomacyParams.FrictionGuardLine)
		{
			return EDiploOrderResult::FaithConflict;
		}
		return EDiploOrderResult::Ok;

	case EDiploOrder::FormalWar:
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::WrongState; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		if (!Civ->Progress.HasResearched(FName(TEXT("Civic.EarlyEmpire")))) { return EDiploOrderResult::NotUnlocked; }
		if (World.GetCurrentTurn() - Tie->SinceTurn < World.DiplomacyParams.GuardTurnsBeforeWar) { return EDiploOrderResult::GuardTooShort; }
		return EDiploOrderResult::Ok;

	case EDiploOrder::SurpriseWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return InTruce(Tie) ? EDiploOrderResult::InTruce : EDiploOrderResult::Ok;

	case EDiploOrder::HolyWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		return GetFaithFriction(Entities, By, Target) >= World.DiplomacyParams.FrictionHolyWarLine ? EDiploOrderResult::Ok : EDiploOrderResult::FaithTooLow;

	case EDiploOrder::ProposePeace:
		return State == EDiplomaticState::War ? EDiploOrderResult::Ok : EDiploOrderResult::WrongState;

	case EDiploOrder::AcceptPeace:
	case EDiploOrder::RejectPeace:
		if (State != EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return HasLiveOffer(World, Target, By) ? EDiploOrderResult::Ok : EDiploOrderResult::NoOffer;

	case EDiploOrder::SendDelegation:
	{
		if (State != EDiplomaticState::Peace) { return EDiploOrderResult::WrongState; }
		if (Civ->DelegationsSent.Contains(Target)) { return EDiploOrderResult::AlreadySent; }
		// 本作没有「遇见」：认知地图上探到过对方首都才派得出去
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Target));
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(By);
		if (!Capital || Capital->Civilization != Target || !Knowledge || !Knowledge->IsExplored(Capital->CenterTile)) { return EDiploOrderResult::NotExplored; }
		return Civ->GetTreasury(EYieldType::Gold) >= World.DiplomacyParams.DelegationGold ? EDiploOrderResult::Ok : EDiploOrderResult::NoGold;
	}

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
	case EDiploOrder::HolyWar:
	{
		const bool bSurprise = Order == EDiploOrder::SurpriseWar;
		const bool bHoly = Order == EDiploOrder::HolyWar;
		SetState(Entities, By, Target, EDiplomaticState::War, Turn);
		FindTieMutable(Entities, By, Target)->bDeclaredByUs = true;
		for (FDiplomaticTie* T : { FindTieMutable(Entities, By, Target), FindTieMutable(Entities, Target, By) })
		{
			T->bSurprise = bSurprise;
			T->bHolyWar = bHoly;
		}
		FCivilization* Civ = Entities.FindCivilization(By);
		const float Lump = bSurprise ? P.WearinessSurpriseWar : bHoly ? P.WearinessFormalWar * P.HolyWarWearinessScale : P.WearinessFormalWar;
		Civ->WarWeariness = FMath::Min(Civ->WarWeariness + Lump, P.WearinessMax);
		NoteChronicle(World, EChronicleKind::WarDeclared, By, Target, bSurprise ? 1 : bHoly ? 2 : 0);

		// 关系值（w3）：被宣战方记「对我宣战」；其余所有文明记「对别国宣战」——不分认不认识（H-152）
		AddMemory(World, Target, By, EOpinionSource::WarOnUs, bSurprise ? P.OpinionWarOnUsSurprise : bHoly ? P.OpinionWarOnUsHoly : P.OpinionWarOnUsFormal);
		TArray<FCivilizationHandle> Others;
		Entities.ForEachCivilization([&Others](FCivilizationHandle H, const FCivilization&) { Others.Add(H); });
		for (FCivilizationHandle Other : Others)
		{
			if (Other == By || Other == Target) { continue; }
			AddMemory(World, Other, By, EOpinionSource::WarOnOthers, bSurprise ? P.OpinionWarOnOthersSurprise : bHoly ? P.OpinionWarOnOthersHoly : P.OpinionWarOnOthersFormal);
		}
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
		AddMemory(World, By, Target, EOpinionSource::MadePeace, P.OpinionPeaceMade);
		AddMemory(World, Target, By, EOpinionSource::MadePeace, P.OpinionPeaceMade);
		break;

	case EDiploOrder::RejectPeace:
		FindTieMutable(Entities, Target, By)->PeaceOfferTurn = INDEX_NONE;
		break;

	case EDiploOrder::SendDelegation:
	{
		// 金币交给对方国库（照文明6）
		FCivilization* Civ = Entities.FindCivilization(By);
		FCivilization* Other = Entities.FindCivilization(Target);
		Civ->Treasury.Add(EYieldType::Gold, -P.DelegationGold);
		Other->Treasury.Add(EYieldType::Gold, P.DelegationGold);
		Civ->DelegationsSent.Add(Target);
		break;
	}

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

	// ① 议和提议过期、停战到点回和平
	TArray<TPair<FCivilizationHandle, FCivilizationHandle>> TrucesOver;
	for (FCivilizationHandle H : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		for (TPair<FCivilizationHandle, FDiplomaticTie>& Pair : Civ->Relations)
		{
			FDiplomaticTie& Tie = Pair.Value;
			if (Tie.PeaceOfferTurn != INDEX_NONE && Next - Tie.PeaceOfferTurn > P.PeaceOfferTurns) { Tie.PeaceOfferTurn = INDEX_NONE; }
			if (Tie.TruceUntil != INDEX_NONE && Next >= Tie.TruceUntil && !TrucesOver.Contains(TPair<FCivilizationHandle, FCivilizationHandle>(Pair.Key, H)))
			{
				TrucesOver.Add({ H, Pair.Key });
			}
		}
	}
	for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : TrucesOver)
	{
		SetState(Entities, Pair.Key, Pair.Value, EDiplomaticState::Peace, Next);
	}

	// ② 信仰摩擦（w2b）：这回合涨多少，按（被侵入方, 侵入方）记
	TMap<FGodHandle, FCivilizationHandle> CivOfGod;   // 单文明单神
	for (FCivilizationHandle H : Civs)
	{
		const FCivilization* Civ = Entities.FindCivilization(H);
		if (Civ && Civ->PrimaryGod.IsSet() && !CivOfGod.Contains(Civ->PrimaryGod)) { CivOfGod.Add(Civ->PrimaryGod, H); }
	}
	TMap<TPair<FCivilizationHandle, FCivilizationHandle>, float> Gain;
	auto AddGain = [&Gain](FCivilizationHandle Victim, FCivilizationHandle Source, float Value)
	{
		if (Victim.IsSet() && Source.IsSet() && Victim != Source) { Gain.FindOrAdd({ Victim, Source }) += Value; }
	};
	TArray<FCityHandle> AllCities;
	World.GetCities().GetAllCities(AllCities);
	for (FCityHandle CityHandle : AllCities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		for (FPersonHandle Citizen : City->Citizens)
		{
			const FPerson* Person = Entities.FindPerson(Citizen);
			const FCivilizationHandle* Source = Person && Person->BelievedGod.IsSet() ? CivOfGod.Find(Person->BelievedGod) : nullptr;
			if (Source) { AddGain(City->Civilization, *Source, P.FrictionPerBeliever); }
		}
		if (const FCivilizationHandle* Source = City->UnrestGod.IsSet() ? CivOfGod.Find(City->UnrestGod) : nullptr)
		{
			AddGain(City->Civilization, *Source, P.FrictionPerUnrestCity);
		}
	}
	for (FCivilizationHandle H : Civs)
	{
		const FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		for (FPersonHandle PersonHandle : Civ->People)
		{
			const FPerson* Person = Entities.FindPerson(PersonHandle);
			const FCity* Target = Person && Person->PreachCity.IsSet() && !Person->bPreachPaused ? World.GetCities().Find(Person->PreachCity) : nullptr;
			if (Target) { AddGain(Target->Civilization, H, P.FrictionPerPreacher); }
		}
	}

	// 先按比例回落再加这回合的；过第一道线的和平关系自动转戒备
	for (FCivilizationHandle Victim : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(Victim);
		if (!Civ) { continue; }
		TMap<FCivilizationHandle, float> Updated;
		for (FCivilizationHandle Source : Civs)
		{
			const float Value = Civ->FaithFriction.FindRef(Source) * P.FrictionRetain + Gain.FindRef({ Victim, Source });
			if (Source != Victim && Value >= 0.01f) { Updated.Add(Source, Value); }
		}
		Civ->FaithFriction = MoveTemp(Updated);   // 已覆灭的文明顺带清掉
	}
	for (FCivilizationHandle Victim : Civs)
	{
		for (FCivilizationHandle Source : Civs)
		{
			if (GetFaithFriction(Entities, Victim, Source) >= P.FrictionGuardLine && GetState(Entities, Victim, Source) == EDiplomaticState::Peace)
			{
				SetState(Entities, Victim, Source, EDiplomaticState::Guarded, Next);
				UE_LOG(LogTemp, Log, TEXT("[XW] 信仰冲突：「%s」对「%s」的信仰摩擦 %.1f 过线，自动转戒备"),
					*Entities.FindCivilization(Victim)->Name, *Entities.FindCivilization(Source)->Name, GetFaithFriction(Entities, Victim, Source));
			}
		}
	}

	// ③ 关系值记账：和平 / 戒备时回落，交战时不动；几项都接近 0 就清掉（w3）
	for (FCivilizationHandle H : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		TArray<FCivilizationHandle> Faded;
		for (TPair<FCivilizationHandle, FOpinionMemory>& Pair : Civ->OpinionMemory)
		{
			if (!Entities.FindCivilization(Pair.Key)) { Faded.Add(Pair.Key); continue; }
			if (GetState(Entities, H, Pair.Key) == EDiplomaticState::War) { continue; }
			bool bAnyLeft = false;
			for (float& V : Pair.Value.Values)
			{
				V *= P.OpinionRetain;
				if (FMath::Abs(V) < 0.01f) { V = 0.0f; } else { bAnyLeft = true; }
			}
			if (!bAnyLeft) { Faded.Add(Pair.Key); }
		}
		for (FCivilizationHandle Key : Faded) { Civ->OpinionMemory.Remove(Key); }
	}

	// ④ 厌战：自己宣的仗每回合涨（圣战按比例），没有就回落
	for (FCivilizationHandle H : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		float Growth = 0.0f;
		bool bOwnWar = false;
		for (const TPair<FCivilizationHandle, FDiplomaticTie>& Pair : Civ->Relations)
		{
			if (Pair.Value.State != (uint8)EDiplomaticState::War || !Pair.Value.bDeclaredByUs) { continue; }
			bOwnWar = true;
			Growth += P.WearinessPerWarTurn * (Pair.Value.bHolyWar ? P.HolyWarWearinessScale : 1.0f);
		}
		Civ->WarWeariness = bOwnWar
			? FMath::Min(Civ->WarWeariness + Growth, P.WearinessMax)
			: FMath::Max(Civ->WarWeariness - P.WearinessRecoveryPerTurn, 0.0f);
	}
}

float GetFaithFriction(const FEntityRegistry& Entities, FCivilizationHandle From, FCivilizationHandle Toward)
{
	const FCivilization* Civ = Entities.FindCivilization(From);
	return Civ ? Civ->FaithFriction.FindRef(Toward) : 0.0f;
}

float GetWearinessLoyalty(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return C ? -FMath::Min(C->WarWeariness, World.DiplomacyParams.WearinessMax) : 0.0f;
}


// --- 关系值（w3）---------------------------------------------------------------

FOpinionBreakdown ComputeOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	FOpinionBreakdown Out;
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(From);
	const FCivilization* Other = Entities.FindCivilization(Toward);
	if (!Civ || !Other || From == Toward) { return Out; }
	const FDiplomacyParams& P = World.DiplomacyParams;

	// 记账
	if (const FOpinionMemory* Memory = Civ->OpinionMemory.Find(Toward))
	{
		for (int32 I = 0; I < FOpinionMemory::Num; ++I) { Out.Contributions[I] = Memory->Values[I]; }
	}

	// 现状
	Out.Contributions[(int32)EOpinionSource::AtWar] = IsAtWar(Entities, From, Toward) ? P.OpinionAtWar : 0.0f;
	Out.Contributions[(int32)EOpinionSource::Delegation] = Other->DelegationsSent.Contains(From) ? P.OpinionDelegation : 0.0f;
	int32 Routes = 0;
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Target = World.GetCities().Find(Route.TargetCity);
		if (Home && Target && Home->Civilization == Toward && Target->Civilization == From) { ++Routes; }
	}
	Out.Contributions[(int32)EOpinionSource::TradeRoutes] = FMath::Min(Routes * P.OpinionPerTradeRoute, P.OpinionTradeRouteMax);
	Out.Contributions[(int32)EOpinionSource::FaithFriction] = GetFaithFriction(Entities, From, Toward) * P.OpinionPerFriction;

	float Sum = 0.0f;
	for (float V : Out.Contributions) { Sum += V; }
	Out.Total = FMath::Clamp(Sum, -P.OpinionLimit, P.OpinionLimit);
	return Out;
}

float GetOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	return ComputeOpinion(World, From, Toward).Total;
}

const TCHAR* GetOpinionLevelName(const FXWWorld& World, float Opinion)
{
	if (Opinion >= World.DiplomacyParams.OpinionFriendlyLine) { return TEXT("友好"); }
	if (Opinion <= World.DiplomacyParams.OpinionHostileLine) { return TEXT("敌视"); }
	return TEXT("中立");
}

EIntelLayer GetIntelLevel(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(Viewer);
	if (!Civ || !Entities.FindCivilization(Target)) { return EIntelLayer::Geography; }
	if (Viewer == Target) { return EIntelLayer::Omen; }

	// 外交算出来的：每个来源 +1 层，最高 L3 内政（L4、L5 留给犹格和间谍，用户 2026-10-03 定甲）
	int32 Sources = 0;
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewer);
	const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Target));
	if (Knowledge && Capital && Capital->Civilization == Target && Knowledge->IsExplored(Capital->CenterTile)) { ++Sources; }
	if (Civ->DelegationsSent.Contains(Target)) { ++Sources; }
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Dest = World.GetCities().Find(Route.TargetCity);
		if (Home && Dest && Home->Civilization == Viewer && Dest->Civilization == Target) { ++Sources; break; }
	}
	const int32 Diplomatic = FMath::Min((int32)EIntelLayer::Geography + Sources, (int32)EIntelLayer::Domestic);

	const int32 Granted = Knowledge ? (int32)Knowledge->GetIntelGrant(Target) : (int32)EIntelLayer::Geography;
	return (EIntelLayer)FMath::Max(Diplomatic, Granted);
}

void OnCityConquered(FXWWorld& World, FCivilizationHandle Conqueror, FCivilizationHandle Loser)
{
	AddMemory(World, Loser, Conqueror, EOpinionSource::TookOurCities, World.DiplomacyParams.OpinionCityTaken);
}

} // namespace XWDiplomacy
