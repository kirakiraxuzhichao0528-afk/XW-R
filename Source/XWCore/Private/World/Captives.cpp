// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Captives.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/Personality.h"
#include "Hex/HexGrid.h"
#include "World/BattleZones.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Holdings.h"
#include "World/Interests.h"
#include "World/ImprovementTypes.h"
#include "World/WorldMap.h"
#include "World/Morale.h"
#include "World/MoveOrders.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/Disasters.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/Pantheon.h"
#include "Core/XWLog.h"

const TCHAR* GetCaptureResultId(ECaptureResult R)
{
	static const TCHAR* Ids[static_cast<int32>(ECaptureResult::Num)] = { TEXT("Ok"), TEXT("NoPerson"), TEXT("NotStanding"), TEXT("NotCapturable"), TEXT("TooFar"), TEXT("NotHostile"), TEXT("NoCity"), TEXT("NoAttacks") };
	return static_cast<int32>(R) < static_cast<int32>(ECaptureResult::Num) ? Ids[static_cast<int32>(R)] : TEXT("None");
}

const TCHAR* GetCaptureResultName(ECaptureResult R)
{
	return XWText::Ptr(*(FString(TEXT("Enum.ECaptureResult.")) + GetCaptureResultId(R)));
}

namespace
{
	const FCaptiveParams& CP() { return XWParams::Get<FCaptiveParams>(); }
	XWCaptives::FAggressionReader CaptiveAggressionReader = nullptr;

	const FName CaptiveKind(TEXT("Captive"));
	const FName FugitiveKind(TEXT("Fugitive"));

	/** 散列出 [0, 1) 的数（不动随机流） */
	float CaptiveHash(int32 A, int32 B, int32 C)
	{
		const uint32 H = HashCombine(HashCombine(::GetTypeHash(A * 2246822519u), ::GetTypeHash(B + 0x165667B1u)), ::GetTypeHash(C ^ 0x61C88647u));
		return (H % 1000000u) / 1000000.0f;
	}

	FCommandResult CapOk()
	{
		FCommandResult R;
		R.bOk = true;
		R.Code = TEXT("Ok");
		return R;
	}

	FCommandResult CapFail(const TCHAR* Code, const TCHAR* TextKey)
	{
		FCommandResult R;
		R.bOk = false;
		R.Code = Code;
		R.Text = XWText::Str(TextKey);
		return R;
	}

	/** 本国离这一格最近的城（同距离取句柄小的） */
	FCityHandle NearestCity(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		FCityHandle Best;
		int32 BestD = MAX_int32;
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (!C) { continue; }
			const int32 D = Tile == INDEX_NONE ? 0 : World.GetGrid().GetDistance(C->CenterTile, Tile);
			if (D < BestD || (D == BestD && H < Best)) { BestD = D; Best = H; }
		}
		return Best;
	}

	void NoteCaptive(FXWWorld& World, EWorldEventKind Kind, FPersonHandle Person, FPersonHandle Other, FCityHandle City, FName Id)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		const FCity* C = World.GetCities().Find(City);
		FWorldEvent E;
		E.Kind = Kind;
		E.Person = Person;
		E.Other = Other;
		E.City = City;
		E.Civ = C ? C->Civilization : FCivilizationHandle();
		E.OtherCiv = P ? P->Civilization : FCivilizationHandle();
		E.Id = Id;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 本国一个人对王：在乎 Victim 的人（好感 ≥ 线、恋人、亲人……）怨恨王 */
	void CaredResent(FXWWorld& World, FPersonHandle Victim, FPersonHandle King, float Amount, FName Reason)
	{
		const FPerson* V = World.GetEntities().FindPerson(Victim);
		const FCivilization* Civ = V ? World.GetEntities().FindCivilization(V->Civilization) : nullptr;
		if (!Civ || !King.IsSet()) { return; }
		for (FPersonHandle H : Civ->People)
		{
			if (H == Victim || H == King) { continue; }
			if (XWNetwork::Cares(World, H, Victim, CP().CherishedLine)) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King), Amount, Reason); }
		}
	}

	/** 这位神爱杀戮带来的亲友悲痛（神所爱是关系变化）：规则兜底的王更会屠城 */
	bool LovesSlaughter(const FXWWorld& World, FGodHandle God)
	{
		for (const TCHAR* Desire : { TEXT("Change.Grief"), TEXT("Change.GriefForeign") })
		{
			const int32 I = XWInterests::Find(Desire);
			if (!ensureMsgf(I != INDEX_NONE, TEXT("[XW.Captives] unknown interest %s"), Desire)) { continue; }
			if (XWNetwork::Get(World, FNetNode::Of(God), TEXT("Desire"), FNetNode::OfInterest(I)) > 0.0f) { return true; }
		}
		return false;
	}

	// --- 城破那一刻：倒下的守军成了攻方的囚；关着的人回到了自己国的城就放出来 ---

	void OnCaptiveEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::Chronicle && static_cast<EChronicleKind>(Event.ChronicleKind) == EChronicleKind::CityRazed && World.GetCities().Find(Event.City))
		{
			// 城被摧毁：关在里面的人同城里的人一样，没了国籍、站到附近
			TArray<FPersonHandle> Held;
			XWCaptives::GetCaptivesIn(World, Event.City, Held);
			for (FPersonHandle H : Held) { World.GetEntities().ReassignPerson(H, FCivilizationHandle()); XWCaptives::Free(World, H, TEXT("CityRazed")); }
			return;
		}
		if (Event.Kind != EWorldEventKind::CityChangedHands || !Event.City.IsSet()) { return; }
		const FCity* City = World.GetCities().Find(Event.City);
		if (!City) { return; }
		TArray<FPersonHandle> Held;
		XWCaptives::GetCaptivesIn(World, Event.City, Held);
		for (FPersonHandle H : Held)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Civilization == City->Civilization) { XWCaptives::Free(World, H, TEXT("CityRetaken"), Event.City); }
		}
		if (Event.Count != 1) { return; }   // 只有攻下（解放、叛离、迁徙让出不算）
		World.Captives.Entrants.Add(Event.City, Event.Person);
		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsIncapacitated() || P->IsMonster()) { continue; }
			if (Event.OtherCiv.IsSet() && World.GetEntities().FindCivilization(Event.OtherCiv)) { World.GetEntities().ReassignPerson(H, Event.OtherCiv); }   // 不跟着城换主
			XWCaptives::Imprison(World, H, Event.City, TEXT("CityFell"), Event.Person);
		}
	}

	FXWEventListenerRegistrar GCaptiveListener(&OnCaptiveEvent, nullptr);
}

namespace XWCaptives
{

void SetAggressionReader(FAggressionReader Reader) { CaptiveAggressionReader = Reader; }

FCityHandle GetPrison(const FXWWorld& World, FPersonHandle Person)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	if (!Book) { return FCityHandle(); }
	for (const FRelationTie& T : Book->Ties)
	{
		if (T.Target.Kind == ENetNodeKind::City && T.HasLabel(CaptiveKind)) { return T.Target.AsCity(); }
	}
	return FCityHandle();
}

bool IsCaptive(const FXWWorld& World, FPersonHandle Person) { return GetPrison(World, Person).IsSet(); }

FCivilizationHandle GetCaptor(const FXWWorld& World, FPersonHandle Person)
{
	const FCity* C = World.GetCities().Find(GetPrison(World, Person));
	return C ? C->Civilization : FCivilizationHandle();
}

void GetCaptivesIn(const FXWWorld& World, FCityHandle City, TArray<FPersonHandle>& Out)
{
	TArray<FNetNode> Found;
	XWNetwork::FindSubjectsToward(World, FNetNode::Of(City), CaptiveKind, Found);
	for (const FNetNode& N : Found) { if (World.GetEntities().FindPerson(N.AsPerson())) { Out.AddUnique(N.AsPerson()); } }
	Out.Sort();
}

bool IsFugitive(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && P->Civilization.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(Person), FugitiveKind, FNetNode::Of(P->Civilization));
}

ECaptureResult CanCapture(const FXWWorld& World, FPersonHandle Captor, FPersonHandle Target)
{
	const FPerson* A = World.GetEntities().FindPerson(Captor);
	const FPerson* B = World.GetEntities().FindPerson(Target);
	if (!A || !B || Captor == Target || B->IsMonster()) { return ECaptureResult::NoPerson; }
	if (!A->IsOnMap() || !A->IsStanding()) { return ECaptureResult::NotStanding; }
	if (A->AttacksLeft <= 0) { return ECaptureResult::NoAttacks; }
	if (!B->IsOnMap()) { return ECaptureResult::NotCapturable; }
	const int32 D = World.GetGrid().GetDistance(A->TileIndex, B->TileIndex);
	const bool bFugitive = IsFugitive(World, Target) && B->Civilization == A->Civilization;
	if (B->IsIncapacitated())
	{
		if (D > 0) { return ECaptureResult::TooFar; }
	}
	else if (XWMorale::IsSurrendered(World, Target) || bFugitive)
	{
		if (D > 1) { return ECaptureResult::TooFar; }
	}
	else { return ECaptureResult::NotCapturable; }
	if (!bFugitive && !XWRelations::AreHostile(World, *A, *B)) { return ECaptureResult::NotHostile; }
	if (!NearestCity(World, A->Civilization, B->TileIndex).IsSet()) { return ECaptureResult::NoCity; }
	return ECaptureResult::Ok;
}

ECaptureResult Capture(FXWWorld& World, FPersonHandle Captor, FPersonHandle Target, FCityHandle* OutCity)
{
	if (OutCity) { *OutCity = FCityHandle(); }
	const ECaptureResult R = CanCapture(World, Captor, Target);
	if (R != ECaptureResult::Ok) { return R; }
	FPerson* A = World.GetEntities().FindPerson(Captor);
	const FCityHandle Prison = NearestCity(World, A->Civilization, World.GetEntities().FindPerson(Target)->TileIndex);
	A->AttacksLeft = 0;   // 花掉这回合的出手、移动力清零（同处决、救助）
	A->MovementLeft = 0.0f;
	Imprison(World, Target, Prison, TEXT("Captured"), Captor);
	if (OutCity) { *OutCity = Prison; }
	XWBattle::AdvanceAll(World);
	return ECaptureResult::Ok;
}

bool GetCaptureRecord(const FXWWorld& World, FPersonHandle Person, int32& OutTurn, FPersonHandle& OutBy, FName& OutReason)
{
	const FCityHandle Prison = GetPrison(World, Person);
	const FRelationTie* Tie = Prison.IsSet() ? XWNetwork::FindTie(World, FNetNode::Of(Person), FNetNode::Of(Prison)) : nullptr;
	if (!Tie) { return false; }
	OutTurn = Tie->FirstTurn;
	OutBy = FPersonHandle();
	OutReason = NAME_None;
	for (int32 I = Tie->Recent.Num() - 1; I >= 0; --I)
	{
		const FRelationSource& S = Tie->Recent[I];
		if (S.Kind != CaptiveKind) { continue; }
		OutTurn = S.Turn;
		OutBy = S.By.AsPerson();
		OutReason = S.Reason;
		break;
	}
	return true;
}

void Imprison(FXWWorld& World, FPersonHandle Person, FCityHandle Prison, FName Reason, FPersonHandle By)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !World.GetCities().Find(Prison)) { return; }
	if (XWOffices::GetOffice(World, Person)) { XWOffices::Dismiss(World, Person, TEXT("Imprisoned")); }
	if (const FCityHandle In = World.GetCities().GetCityOf(Person); In.IsSet()) { World.GetCities().RemoveCitizen(In, Person); }
	else if (P->IsOnMap()) { XWMovement::TakePersonOffMap(World, Person); }
	P = World.GetEntities().FindPerson(Person);
	P->State = EPersonState::OnMap;   // 撤下地图、不在任何城的名单里（同排队的人）
	P->TileIndex = INDEX_NONE;
	P->bIncapacitated = false;
	P->DownedTurn = INDEX_NONE;
	P->BoundReason = FMath::Max(P->BoundReason, 1.0f);
	P->MoveGoal = INDEX_NONE;
	World.Errands.Walks.Remove(Person);
	World.Morale.Breaks.Remove(Person);
	if (P->Civilization.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Person), FugitiveKind, FNetNode::Of(P->Civilization), false, Reason); }
	XWNetwork::SetLabel(World, FNetNode::Of(Person), CaptiveKind, FNetNode::Of(Prison), true, Reason, FNetNode::Of(By));
	UE_LOG(LogXWCore, Log, TEXT("[XW.Captives] %s is held in %s (%s)"), *P->Name, *World.GetCities().Find(Prison)->Name, *Reason.ToString());
	NoteCaptive(World, EWorldEventKind::Captured, Person, By, Prison, Reason);
}

void Free(FXWWorld& World, FPersonHandle Person, FName Reason, FCityHandle City)
{
	const FCityHandle Prison = GetPrison(World, Person);
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !Prison.IsSet()) { return; }
	XWNetwork::SetLabel(World, FNetNode::Of(Person), CaptiveKind, FNetNode::Of(Prison), false, Reason);
	const FCity* Jail = World.GetCities().Find(Prison);
	FCityHandle To = City;
	if (!To.IsSet() && P->Civilization.IsSet()) { To = NearestCity(World, P->Civilization, Jail ? Jail->CenterTile : INDEX_NONE); }
	if (To.IsSet()) { World.GetCities().AddCitizen(To, Person, World.GetEntities()); }
	else if (Jail)   // 没有城可回：站到关他的城旁边
	{
		TArray<int32> Ring;
		World.GetGrid().GetNeighbors(Jail->CenterTile, Ring);
		for (int32 T : Ring) { if (XWMovement::PlacePersonAt(World, Person, T)) { break; } }
	}
	NoteCaptive(World, EWorldEventKind::CaptiveFreed, Person, FPersonHandle(), Prison, Reason);
}

bool TryFlee(FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->bProtagonist || IsCaptive(World, Person)) { return false; }
	const float Roll = World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : CaptiveHash(Person.Index, World.GetCurrentTurn(), 7);   // 场景可固定（`OpRoll`）
	if (Roll * 100.0f >= CP().FleeChance) { return false; }
	if (World.GetCities().GetCityOf(Person).IsSet() && XWMovement::LeaveCity(World, Person) != ECityPassResult::Ok) { return false; }
	P = World.GetEntities().FindPerson(Person);
	if (!P || !P->IsOnMap()) { return false; }
	World.Errands.Walks.Remove(Person);
	XWNetwork::SetLabel(World, FNetNode::Of(Person), FugitiveKind, FNetNode::Of(Civ), true, TEXT("FledSacrifice"));
	UE_LOG(LogXWCore, Log, TEXT("[XW.Captives] %s flees rather than be offered"), *P->Name);
	NoteCaptive(World, EWorldEventKind::FledSacrifice, Person, FPersonHandle(), World.GetCities().GetCapitalOf(Civ), NAME_None);
	return true;
}

float GetRansom(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P ? CP().RansomBase + CP().RansomPerRank * static_cast<int32>(P->Rank) : 0.0f;
}

// --- 敕令 -----------------------------------------------------------------

bool Handles(FName EdictId)
{
	static const TSet<FName> Ids = { TEXT("ReleaseCaptive"), TEXT("RansomCaptive"), TEXT("RecruitCaptive"), TEXT("ExecuteCaptive"), TEXT("Imprison"), TEXT("Pillage"), TEXT("Massacre") };
	return Ids.Contains(EdictId);
}

namespace
{
	bool CanRecruit(const FXWWorld& World, FPersonHandle Target, FCivilizationHandle Civ)
	{
		const FPerson* T = World.GetEntities().FindPerson(Target);
		if (!T) { return false; }
		const float Identity = XWNetwork::Get(World, FNetNode::Of(Target), TEXT("Identification"), FNetNode::Of(Civ));
		const FPersonHandle OldKing = World.GetRulerOf(T->Civilization);
		const float Loyalty = OldKing.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Target), TEXT("Loyalty"), FNetNode::Of(OldKing)) : 0.0f;
		return Identity >= CP().RecruitIdentity || Loyalty < CP().RecruitLoyalty;
	}

	void Recruit(FXWWorld& World, FPersonHandle Target, FCivilizationHandle Civ)
	{
		const FCityHandle Prison = GetPrison(World, Target);
		World.GetEntities().ReassignPerson(Target, Civ);
		Free(World, Target, TEXT("Recruited"), Prison);
	}
}

FCommandResult Check(const FXWWorld& World, FName Id, const FXWCommand& C, FCivilizationHandle Civ)
{
	if (Id == TEXT("Pillage") || Id == TEXT("Massacre"))
	{
		return CanSack(World, C.TargetCity, Civ) ? CapOk() : CapFail(TEXT("NotJustCaptured"), TEXT("Command.SackNotJustCaptured"));
	}
	const FPerson* T = World.GetEntities().FindPerson(C.Target);
	if (!T) { return CapFail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
	if (Id == TEXT("Imprison"))
	{
		if (T->Civilization != Civ || T->bProtagonist || C.Target == World.GetRulerOf(Civ) || IsCaptive(World, C.Target)) { return CapFail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		if (!World.GetCities().GetCapitalOf(Civ).IsSet()) { return CapFail(TEXT("NoCity"), TEXT("Command.CaptiveNoCity")); }
		return CapOk();
	}
	const FCivilizationHandle Captor = GetCaptor(World, C.Target);
	if (Id == TEXT("RansomCaptive"))
	{
		if (!Captor.IsSet() || T->Civilization == Captor) { return CapFail(TEXT("NotCaptive"), TEXT("Command.CaptiveNotHeld")); }
		const float Price = GetRansom(World, C.Target);
		if (Captor == Civ)   // 我关着他：叫原国出钱
		{
			const FCivilizationHandle Orig = T->Civilization;
			if (!Orig.IsSet() || World.IsPlayerControlled(Orig)) { return CapFail(TEXT("ForeignRefused"), TEXT("Command.RansomRefused")); }
			if (XWHoldings::Get(World, FHolder::Treasury(Orig), EYieldType::Gold) < Price || XWDiplomacy::GetOpinion(World, Orig, Civ) < CP().RansomOpinionLine) { return CapFail(TEXT("ForeignRefused"), TEXT("Command.RansomRefused")); }
			return CapOk();
		}
		if (T->Civilization != Civ || World.IsPlayerControlled(Captor)) { return CapFail(TEXT("NotCaptive"), TEXT("Command.CaptiveNotHeld")); }   // 别国关着我的人：我出钱
		if (XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < Price) { return CapFail(TEXT("NoGold"), TEXT("Command.EdictNoGold")); }
		return CapOk();
	}
	if (Captor != Civ) { return CapFail(TEXT("NotCaptive"), TEXT("Command.CaptiveNotHeld")); }
	if (Id == TEXT("RecruitCaptive"))
	{
		if (T->Civilization == Civ) { return CapFail(TEXT("NoTarget"), TEXT("Command.EdictNoTarget")); }
		if (!CanRecruit(World, C.Target, Civ)) { return CapFail(TEXT("WontJoin"), TEXT("Command.RecruitRefused")); }
	}
	return CapOk();   // 释放、处死：关在本国就行
}

int32 Execute(FXWWorld& World, FName Id, const FXWCommand& C, FCivilizationHandle Civ)
{
	const FCaptiveParams& P = CP();
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (Id == TEXT("Pillage")) { Pillage(World, C.TargetCity, World.Captives.Entrants.FindRef(C.TargetCity).IsSet() ? World.Captives.Entrants.FindRef(C.TargetCity) : King); return 1; }
	if (Id == TEXT("Massacre")) { Massacre(World, C.TargetCity, World.Captives.Entrants.FindRef(C.TargetCity).IsSet() ? World.Captives.Entrants.FindRef(C.TargetCity) : King); return 1; }
	const FPerson* T = World.GetEntities().FindPerson(C.Target);
	if (!T) { return 0; }
	if (Id == TEXT("Imprison"))
	{
		Imprison(World, C.Target, World.GetCities().GetCapitalOf(Civ), TEXT("Imprisoned"), King);
		CaredResent(World, C.Target, King, P.ImprisonResentment, TEXT("Imprisoned"));
		return 1;
	}
	if (Id == TEXT("ReleaseCaptive"))
	{
		const bool bOwn = T->Civilization == Civ;
		if (bOwn) { XWNetwork::Add(World, FNetNode::Of(C.Target), TEXT("Hatred"), FNetNode::Of(King), P.ImprisonReleaseResentment, TEXT("Imprisoned")); }   // 放出来还记着这一回
		else { XWNetwork::Add(World, FNetNode::Of(C.Target), TEXT("Gratitude"), FNetNode::Of(King), P.ReleaseGratitude, TEXT("Released")); }
		Free(World, C.Target, TEXT("Released"), bOwn ? GetPrison(World, C.Target) : FCityHandle());
		return 1;
	}
	if (Id == TEXT("RansomCaptive"))
	{
		const FCivilizationHandle Captor = GetCaptor(World, C.Target);
		const FCivilizationHandle Payer = Captor == Civ ? T->Civilization : Civ;
		XWHoldings::Transfer(World, FHolder::Treasury(Payer), FHolder::Treasury(Captor), EYieldType::Gold, GetRansom(World, C.Target), TEXT("Ransom"));
		Free(World, C.Target, TEXT("Ransomed"));
		return 1;
	}
	if (Id == TEXT("RecruitCaptive")) { Recruit(World, C.Target, Civ); return 1; }
	if (Id == TEXT("ExecuteCaptive"))
	{
		World.KillPerson(C.Target, King, TEXT("Executed"));
		return 1;
	}
	return 0;
}

// --- 城破处置 ---------------------------------------------------------------

bool CanSack(const FXWWorld& World, FCityHandle City, FCivilizationHandle Civ)
{
	const FCity* C = World.GetCities().Find(City);
	if (!C || C->Civilization != Civ || C->CapturedTurn != World.GetCurrentTurn()) { return false; }
	const int32* Done = World.Captives.Disposed.Find(City);
	return !Done || *Done != World.GetCurrentTurn();
}

void Pillage(FXWWorld& World, FCityHandle CityHandle, FPersonHandle By)
{
	const FCaptiveParams& P = CP();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	World.Captives.Disposed.Add(CityHandle, World.GetCurrentTurn());
	const FCivilizationHandle Captor = City->Civilization;
	const TArray<FPersonHandle> People = City->Citizens;
	for (FPersonHandle H : People)
	{
		const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold) * P.PillagePersonalShare;
		if (Gold > 0.0f) { XWHoldings::Transfer(World, FHolder::OfPerson(H), FHolder::Treasury(Captor), EYieldType::Gold, Gold, TEXT("Pillage"), By); }
		XWNetwork::Add(World, FNetNode::Of(H), TEXT("Anger"), FNetNode::MakeSelf(), P.PillageAnger, TEXT("Pillaged"), FNetNode::Of(By));   // 谁造成的：进城的人（神注视读）
	}
	const TArray<int32> Tiles = City->OwnedTiles;
	for (int32 T : Tiles)
	{
		if (CaptiveHash(T, World.GetCurrentTurn(), 11) >= P.PillageImprovementChance) { continue; }
		const FTile& Tile = World.GetMap().GetTile(T);
		if (!Tile.GetWorkingImprovement().IsValid()) { continue; }
		World.GetMapMutable().SetImprovementPillaged(T, true);   // 破坏了要修（同怪物破坏改良）
		const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement);
		FWorldEvent E;
		E.Kind = EWorldEventKind::ImprovementPillaged;
		E.Other = By;
		E.Tile = T;
		E.City = CityHandle;
		E.Id = Def ? Def->Id : NAME_None;
		XWEvents::Note(World, MoveTemp(E));
	}
	if (City->CapturedFrom.IsSet()) { XWRelations::AddOpinion(World, City->CapturedFrom, Captor, EOpinionSource::Pillaged, P.PillageOpinion); }
	NoteCaptive(World, EWorldEventKind::CitySacked, By, FPersonHandle(), CityHandle, TEXT("Pillage"));
	UE_LOG(LogXWCore, Log, TEXT("[XW.Captives] %s pillaged"), *City->Name);
}

void Massacre(FXWWorld& World, FCityHandle CityHandle, FPersonHandle By)
{
	const FCaptiveParams& P = CP();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	World.Captives.Disposed.Add(CityHandle, World.GetCurrentTurn());
	const FCivilizationHandle Captor = City->Civilization;
	const FCivilizationHandle Victim = City->CapturedFrom;
	const FString Name = City->Name;
	// 倒下的守军（城破时成了这座城的囚）全处决
	TArray<FPersonHandle> Held;
	GetCaptivesIn(World, CityHandle, Held);
	for (FPersonHandle H : Held)
	{
		const FPerson* Q = World.GetEntities().FindPerson(H);
		if (Q && Q->Civilization == Victim) { World.KillPerson(H, By, TEXT("Massacre")); }
	}
	// 城里的凡人按散列排序，死三成（凶手是攻下城的人）
	City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	TArray<TPair<float, FPersonHandle>> Mortals;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* Q = World.GetEntities().FindPerson(H);
		if (Q && !Q->IsMonster() && Q->Rank == ESequenceRank::Mortal && !Q->bProtagonist) { Mortals.Add(TPair<float, FPersonHandle>(CaptiveHash(H.Index, World.GetCurrentTurn(), 13), H)); }
	}
	Mortals.Sort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
	const int32 Dead = FMath::RoundToInt(Mortals.Num() * P.MassacreShare);
	for (int32 I = 0; I < Dead; ++I) { World.KillPerson(Mortals[I].Value, By, TEXT("Massacre")); }
	City = World.GetCities().Find(CityHandle);
	if (City)
	{
		for (FPersonHandle H : City->Citizens)
		{
			XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), P.MassacreTerror, TEXT("Massacre"), FNetNode::Of(By));   // 谁造成的：进城的人（神注视读）
			XWNetwork::Add(World, FNetNode::Of(H), TEXT("Identification"), FNetNode::Of(Captor), P.MassacreIdentity, TEXT("Massacre"));
		}
	}
	if (Victim.IsSet()) { XWRelations::AddOpinion(World, Victim, Captor, EOpinionSource::Massacred, P.MassacreOpinion); }
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle O : Civs)
	{
		if (O == Captor || O == Victim || !XWNetwork::HasLabel(World, FNetNode::Of(O), TEXT("Met"), FNetNode::Of(Captor))) { continue; }
		XWRelations::AddOpinion(World, O, Captor, EOpinionSource::Massacred, P.MassacreWitnessOpinion);
	}
	NoteCaptive(World, EWorldEventKind::CitySacked, By, FPersonHandle(), CityHandle, TEXT("Massacre"));
	UE_LOG(LogXWCore, Log, TEXT("[XW.Captives] %s massacred: %d died"), *Name, Dead);
}

// --- 每年、每回合 ----------------------------------------------------------

namespace
{
	/** 外交、盟约要关人（开战扣使节、战争目标交出来的人）：照常关进那座城 */
	void HoldFor(FXWWorld& World, FPersonHandle Person, FCityHandle Prison, FPersonHandle By, FName Reason) { Imprison(World, Person, Prison, Reason, By); }
	struct FHoldRegistrar { FHoldRegistrar() { XWDiplomacy::SetHoldHandler(&HoldFor); } } GHold;
}

void TickYear(FXWWorld& World)
{
	TArray<FPersonHandle> Held;
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson&) { if (IsCaptive(World, H)) { Held.Add(H); } });
	Held.Sort();
	for (FPersonHandle H : Held)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FCivilizationHandle Captor = GetCaptor(World, H);
		if (!P || !Captor.IsSet() || P->Civilization == Captor) { continue; }
		if (P->Civilization.IsSet()) { XWRelations::AddOpinion(World, P->Civilization, Captor, EOpinionSource::HeldCaptives, CP().HeldOpinionPerYear); }
		if (!World.IsPlayerControlled(Captor) && CanRecruit(World, H, Captor)) { Recruit(World, H, Captor); }   // 规则兜底：招得降就招
	}
}

void TickTurn(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	for (auto It = World.Captives.Disposed.CreateIterator(); It; ++It) { if (It.Value() < Turn) { It.RemoveCurrent(); } }
	// 规则兜底的国：刚攻下的城按王的性格与神挑劫掠、屠城（玩家的国弹三选一）
	TArray<FCityHandle> Fresh;
	World.Captives.Entrants.GetKeys(Fresh);
	Fresh.Sort();
	for (FCityHandle H : Fresh)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || City->CapturedTurn != Turn) { World.Captives.Entrants.Remove(H); continue; }
		const FCivilizationHandle Civ = City->Civilization;
		if (World.IsPlayerControlled(Civ) || !CanSack(World, H, Civ)) { continue; }
		const FPerson* King = World.GetEntities().FindPerson(World.GetRulerOf(Civ));
		if (!King) { continue; }
		const FPersonHandle By = World.Captives.Entrants.FindRef(H);
		const FGodHandle God = XWPantheon::FindGodOf(World, Civ);
		const float Agg = CaptiveAggressionReader ? FMath::Max(0.1f, CaptiveAggressionReader(World, Civ)) : 1.0f;   // 好战的国门槛低
		if (XWPersonality::GetTrait(King->Personality, ETendency::Vengeance) >= CP().AIMassacreGrudge / Agg && God.IsSet() && LovesSlaughter(World, God)) { Massacre(World, H, By); }
		else if (XWPersonality::GetTrait(King->Personality, ETendency::Greed) >= CP().AIPillageGreed / Agg) { Pillage(World, H, By); }
	}
	// 逃犯：出了本国国境就脱籍；不然接着往外走
	TArray<FPersonHandle> Runners;
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P) { if (P.IsOnMap() && IsFugitive(World, H)) { Runners.Add(H); } });
	Runners.Sort();
	for (FPersonHandle H : Runners)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FCivilizationHandle Civ = P->Civilization;
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(P->TileIndex));
		if (!Owner || Owner->Civilization != Civ)
		{
			XWNetwork::SetLabel(World, FNetNode::Of(H), FugitiveKind, FNetNode::Of(Civ), false, TEXT("Escaped"));
			World.GetEntities().ReassignPerson(H, FCivilizationHandle());
			NoteCaptive(World, EWorldEventKind::FledSacrifice, H, FPersonHandle(), FCityHandle(), TEXT("Escaped"));
			continue;
		}
		TArray<int32> Tiles;
		World.GetGrid().GetSpiral(P->TileIndex, 8, Tiles);
		for (int32 T : Tiles)
		{
			const FCity* O = World.GetCities().Find(World.GetCities().GetTileOwner(T));
			if ((O && O->Civilization == Civ) || !XWMoveOrders::Plan(World, H, T).bOk) { continue; }
			XWMoveOrders::GoTo(World, H, T);
			break;
		}
	}
}

} // namespace XWCaptives
