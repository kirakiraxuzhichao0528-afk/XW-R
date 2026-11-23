// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/YogAbilities.h"
#include "World/GodKingdom.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Holdings.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Movement/MovementRules.h"
#include "World/Adam.h"
#include "World/Bonds.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Errands.h"
#include "World/Nyarlathotep.h"
#include "World/BattleState.h"
#include "World/Sequence.h"
#include "World/Spatial.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/CityDefense.h"
#include "World/WorldMovement.h"
#include "World/Pantheon.h"
#include "World/WorldVision.h"
#include "World/Network.h"
#include "Entity/PersonTypes.h"
#include "Core/XWLog.h"

const TCHAR* GetYogAbilityId(EYogAbility Ability)
{
	switch (Ability)
	{
	case EYogAbility::Omniscience:  return TEXT("Omniscience");
	case EYogAbility::Omnipresence: return TEXT("Omnipresence");
	case EYogAbility::AllGates:     return TEXT("AllGates");
	case EYogAbility::KinSense:     return TEXT("KinSense");
	case EYogAbility::BloodPull:    return TEXT("BloodPull");
	case EYogAbility::Unused5:      return TEXT("Unused5");
	case EYogAbility::LookPerson:   return TEXT("LookPerson");
	default:                        return TEXT("?");
	}
}

const TCHAR* GetYogAbilityName(EYogAbility Ability)
{
	return XWText::Ptr(*FString::Printf(TEXT("Enum.EYogAbility.%s"), GetYogAbilityId(Ability)));
}

const TCHAR* GetYogAbilityOwnerId(EYogAbilityOwner Owner)
{
	switch (Owner)
	{
	case EYogAbilityOwner::Hero: return TEXT("Hero");
	case EYogAbilityOwner::Adam: return TEXT("Adam");
	default:                     return TEXT("?");
	}
}

namespace XWYogAbilities
{
namespace
{
	const FYogAbilityParams& Params() { return XWParams::Get<FYogAbilityParams>(); }

	// --- 表 -------------------------------------------------------------------

	TArray<FYogAbilityDef>& Storage() { static TArray<FYogAbilityDef> List; return List; }
	bool& Loaded() { static bool bValue = false; return bValue; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Owner"), TEXT("Cooldown"), TEXT("Terror"), TEXT("Divinity"), TEXT("Later") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("YogAbilities.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FYogAbilityDef> Out;
		TSet<EYogAbility> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FYogAbilityDef D;
			XWData::ParseEnumCell(T, Row, TEXT("Id"), &GetYogAbilityId, D.Ability, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Owner"), &GetYogAbilityOwnerId, D.Owner, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Cooldown")), D.Cooldown, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Terror")), D.Terror, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Divinity")), D.Divinity, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Later")), D.bLater, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Escalate")), D.bEscalate, OutErrors);   // 同一回合连用加价
			if (OutErrors.Num() != Before) { continue; }
			if (Seen.Contains(D.Ability)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate")); continue; }
			if (D.Cooldown < 0) { OutErrors.Add(T.Where(Row, TEXT("Cooldown")) + TEXT(" Cooldown must not be negative")); continue; }
			D.DisplayName = GetYogAbilityName(D.Ability);
			Seen.Add(D.Ability);
			Out.Add(MoveTemp(D));
		}
		for (int32 A = 0; A < static_cast<int32>(EYogAbility::Num); ++A)
		{
			if (static_cast<EYogAbility>(A) == EYogAbility::Unused5) { continue; }   // 空位，表里没有这一行
			if (!Seen.Contains(static_cast<EYogAbility>(A))) { OutErrors.Add(FString::Printf(TEXT("YogAbilities.csv: missing ability %s"), GetYogAbilityId(static_cast<EYogAbility>(A)))); }
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("YogAbilities"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FYogAbilityDef& D : Storage()) { D.DisplayName = GetYogAbilityName(D.Ability); } });

	const TArray<FYogAbilityDef>& Defs()
	{
		if (!Loaded()) { TArray<FString> Errors; Load(Errors); XWData::LogErrors(TEXT("YogAbilities"), Errors); }
		return Storage();
	}

	// --- 小工具 ---------------------------------------------------------------

	const FPerson* Hero(const FXWWorld& World) { return World.GetEntities().FindPerson(World.GetProtagonist()); }
	FCivilizationHandle HeroCiv(const FXWWorld& World) { const FPerson* P = Hero(World); return P ? P->Civilization : FCivilizationHandle(); }

	FCommandResult Make(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}
	FCommandResult Fail(const TCHAR* Code, const TCHAR* Key) { return Make(false, Code, XWText::Str(Key)); }
	FCommandResult Ok() { return Make(true, TEXT("Ok"), XWText::Str(TEXT("Command.Ok"))); }

	/** 指令 → 权能（心声并进无所不知、万子同感） */
	EYogAbility AbilityOf(ECommandVerb Verb)
	{
		switch (Verb)
		{
		case ECommandVerb::YogPresence:     return EYogAbility::Omniscience;
		case ECommandVerb::YogOmnipresence: return EYogAbility::Omnipresence;
		case ECommandVerb::YogPanel:        return EYogAbility::KinSense;
		case ECommandVerb::YogFate:         return EYogAbility::BloodPull;
		case ECommandVerb::YogLook:         return EYogAbility::LookPerson;
		default:                            return EYogAbility::Num;
		}
	}

	/** 这一格在无所不知的那一片里 */
	bool WithinPresence(const FXWWorld& World, int32 Tile)
	{
		const int32 Center = World.YogAbilities.PresenceTile;
		if (Center == INDEX_NONE || Tile == INDEX_NONE) { return false; }
		return World.GetGrid().GetDistance(Center, Tile) <= FMath::Max(0, Params().PresenceRadius);
	}

	/** 一个人此刻在哪一格：地图上的格，或他所在那座城的市中心 */
	int32 TileOf(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return INDEX_NONE; }
		if (P->IsOnMap()) { return P->TileIndex; }
		const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(H));
		return City ? City->CenterTile : INDEX_NONE;
	}

	/** 本国在这一格的城（没有返回空） */
	FCityHandle OwnCityAt(const FXWWorld& World, int32 Tile)
	{
		const FCivilizationHandle Civ = HeroCiv(World);
		TArray<FCityHandle> Own;
		World.GetCities().GetCitiesOf(Civ, Own);
		for (FCityHandle H : Own)
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && C->CenterTile == Tile) { return H; }
		}
		return FCityHandle();
	}

	/** 主角受损：心境恐惧（心气现算，跟着恐惧降；`C0-01` 不碰理性） */
	void Harm(FXWWorld& World, const FYogAbilityDef& D)
	{
		if (D.Terror > 0.0f && World.GetEntities().FindPerson(World.GetProtagonist()))
		{
			XWNetwork::Add(World, FNetNode::Of(World.GetProtagonist()), TEXT("Terror"), FNetNode::MakeSelf(), D.Terror, TEXT("YogAbility"));
		}
	}

	void StartCooldown(FXWWorld& World, const FYogAbilityDef& D)
	{
		if (D.Cooldown <= 0) { return; }
		TArray<int32>& Ready = World.YogAbilities.ReadyTurn;
		if (Ready.Num() < static_cast<int32>(EYogAbility::Num)) { Ready.SetNumZeroed(static_cast<int32>(EYogAbility::Num)); }
		Ready[static_cast<int32>(D.Ability)] = World.GetCurrentTurn() + D.Cooldown;
	}

	/** 那一片主流信仰的神（城按城里多数信的、地图上的人按各自主信的，一人一票；本国的神不算） */
	FGodHandle LocalGod(const FXWWorld& World, int32 Center)
	{
		const int32 Radius = FMath::Max(0, Params().PresenceRadius);
		TMap<FGodHandle, int32> Votes;
		TArray<FSpatialCityHit> Cities;
		XWSpatial::GetCitiesWithin(World, Center, Radius, ESpatialDistance::Hex, Cities);
		for (const FSpatialCityHit& H : Cities)
		{
			const FGodHandle G = XWStances::GetCityMajorityGod(World, H.City);
			if (G.IsSet()) { Votes.FindOrAdd(G) += 1; }
		}
		TArray<FSpatialPersonHit> People;
		XWSpatial::GetPeopleWithin(World, Center, Radius, ESpatialDistance::Hex, People);
		for (const FSpatialPersonHit& H : People)
		{
			const FGodHandle G = XWStances::GetMainGod(World, H.Person);
			if (G.IsSet()) { Votes.FindOrAdd(G) += 1; }
		}
		const FGodHandle Own = XWPantheon::FindGodOf(World, HeroCiv(World));
		FGodHandle Best;
		int32 Top = 0;
		for (const TPair<FGodHandle, int32>& V : Votes)
		{
			const FGod* God = World.GetGods().Find(V.Key);
			if (!God || God->bIsPlayerGod || V.Key == Own) { continue; }
			if (V.Value > Top || (V.Value == Top && V.Key < Best)) { Best = V.Key; Top = V.Value; }   // 平票取句柄小的 —— 确定性
		}
		return Best;
	}

	/** 无处不在：真身落在哪一格（这一格站得住就这一格，不然挨着的、站得住的格里格号最小的；城的市中心落在城边、再进城） */
	int32 LandingTile(const FXWWorld& World, FPersonHandle HeroHandle, int32 Tile)
	{
		const FMovementCostParams Move = XWMovement::GetMovementParamsFor(World, HeroHandle);
		auto Good = [&](int32 T) { return World.GetGrid().IsValidIndex(T) && !XWCityDefense::IsCityCenter(World, T) && XWMovement::IsStandable(World.GetMap(), T, Move) && XWMovement::CanStandAt(World, HeroHandle, T); };
		if (Good(Tile)) { return Tile; }
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Tile, Neighbors);
		Neighbors.Sort();
		for (int32 T : Neighbors) { if (Good(T)) { return T; } }
		return INDEX_NONE;
	}

	/** 血脉牵引能拨这一桩吗：主角的文明的人在办、还有能判的（自己涨进度的、暗中的、探索） */
	bool CanFate(const FXWWorld& World, int32 ErrandId, FString& OutWhyKey)
	{
		const FErrand* E = XWErrands::Find(World, ErrandId);
		const FPerson* Leader = E ? World.GetEntities().FindPerson(E->Leader) : nullptr;
		if (!E || E->Status != EErrandStatus::Active || !Leader || Leader->Civilization != HeroCiv(World)) { OutWhyKey = TEXT("Yog.NoErrand"); return false; }
		if (!XWErrands::CanNudge(World, ErrandId)) { OutWhyKey = TEXT("Yog.NothingToNudge"); return false; }
		if (XWErrands::IsNudged(World, ErrandId)) { OutWhyKey = TEXT("Yog.AlreadyNudged"); return false; }
		return true;
	}

}

// --- 表与开放 -----------------------------------------------------------------

const TArray<FYogAbilityDef>& GetAll() { return Defs(); }

const FYogAbilityDef* Find(EYogAbility Ability)
{
	return Defs().FindByPredicate([Ability](const FYogAbilityDef& D) { return D.Ability == Ability; });
}

bool IsUnlocked(const FXWWorld& World, EYogAbility Ability)
{
	const FYogAbilityDef* D = Find(Ability);
	if (!D || D->bLater || !Hero(World)) { return false; }
	return D->Owner == EYogAbilityOwner::Hero || XWAdam::IsCaged(World);   // 亚当的：在囚时借给主角
}

int32 GetCooldownLeft(const FXWWorld& World, EYogAbility Ability)
{
	const TArray<int32>& Ready = World.YogAbilities.ReadyTurn;
	return Ready.IsValidIndex(static_cast<int32>(Ability)) ? FMath::Max(0, Ready[static_cast<int32>(Ability)] - World.GetCurrentTurn()) : 0;
}

bool HasSubjectAt(const FXWWorld& World, int32 Tile)
{
	const FCivilizationHandle Civ = HeroCiv(World);
	if (!Civ.IsSet() || !World.GetGrid().IsValidIndex(Tile)) { return false; }
	if (OwnCityAt(World, Tile).IsSet()) { return true; }
	TArray<FSpatialPersonHit> People;
	XWSpatial::GetPeopleWithin(World, Tile, 0, ESpatialDistance::Hex, People);
	for (const FSpatialPersonHit& H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H.Person);
		if (P && P->Civilization == Civ && !P->bProtagonist) { return true; }
	}
	return false;
}


// --- 指令 ---------------------------------------------------------------------

namespace { XWYogAbilities::FPowerListener& PowerListener() { static XWYogAbilities::FPowerListener L = nullptr; return L; } }

void SetPowerListener(FPowerListener Listener) { PowerListener() = Listener; }

FHolder PurseOf(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && P->Civilization.IsSet() ? FHolder::Treasury(P->Civilization) : FHolder();   // 权能花本国国库（首都的库）的神性
}

float GetCost(const FXWWorld& World, EYogAbility Ability)
{
	const FYogAbilityDef* D = Find(Ability);
	if (!D) { return 0.0f; }
	if (!D->bEscalate) { return D->Divinity; }
	const FWorldYogAbilities& S = World.YogAbilities;
	const int32 Used = S.EscalateTurn == World.GetCurrentTurn() ? S.EscalateUses : 0;   // 同一回合第一次不花，之后加价、封顶
	return Used == 0 ? 0.0f : D->Divinity * FMath::Min(Used, FMath::Max(1, Params().EscalateCap));
}

/** 现身被看见（知道是主角，写进他对主角的情感）：那一片（无所不知的半径）里站在地图上或住在城里的人，心里向着王的敬 +，不向着的怕 + */
void Witness(FXWWorld& World, FPersonHandle Hero, int32 Land)
{
	const int32 Radius = FMath::Max(0, Params().PresenceRadius);
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || H == Hero || P->IsMonster()) { continue; }
		const int32 At = TileOf(World, H);
		if (At == INDEX_NONE || World.GetGrid().GetDistance(At, Land) > Radius) { continue; }
		const FKingRegard R = XWAuthority::GetRegard(World, H, Hero);
		const bool bFond = R.Grace + R.Dread * 0.5f - R.Hate >= 0.0f;
		XWNetwork::Add(World, FNetNode::Of(H), bFond ? TEXT("Respect") : TEXT("Fear"), FNetNode::Of(Hero), bFond ? Params().AppearAwe : Params().AppearFear, TEXT("YogAppeared"));
	}
}

FCommandResult Check(const FXWWorld& World, const FXWCommand& C)
{
	const EYogAbility A = AbilityOf(C.Verb);
	if (A == EYogAbility::Num) { return Fail(TEXT("BadVerb"), TEXT("Command.BadVerb")); }
	if (!C.Issuer.IsSet() || C.Issuer != World.GetProtagonist()) { return Fail(TEXT("NotProtagonist"), TEXT("Command.NotProtagonist")); }
	const FYogAbilityDef* D = Find(A);
	if (!IsUnlocked(World, A))
	{
		return D && D->Owner == EYogAbilityOwner::Adam && !D->bLater ? Fail(TEXT("YogNotLent"), TEXT("Yog.NotLent")) : Fail(TEXT("YogLocked"), TEXT("Yog.Later"));
	}
	if (const int32 Left = GetCooldownLeft(World, A); Left > 0) { return Make(false, TEXT("YogCooldown"), XWText::Fmt(TEXT("Yog.Cooldown"), TEXT("Turns"), XWText::Int(Left))); }
	if (const float Cost = GetCost(World, A); Cost > 0.0f && XWHoldings::Get(World, PurseOf(World, C.Issuer), EYieldType::Divinity) < Cost)   // 花本国国库的神性（含加价）
	{
		return Make(false, TEXT("YogNoDivinity"), XWText::Fmt(TEXT("Yog.NoDivinity"), TEXT("Need"), XWText::Num(Cost)));
	}
	const FWorldYogAbilities& S = World.YogAbilities;
	switch (A)
	{
	case EYogAbility::Omniscience:
		if (C.Tile < 0 || C.Tile >= World.GetMap().GetTileCount()) { return Fail(TEXT("BadTile"), TEXT("Yog.BadTile")); }
		if (!HasSubjectAt(World, C.Tile)) { return Fail(TEXT("NoSubject"), TEXT("Yog.NoSubject")); }
		return S.PresenceTile != INDEX_NONE ? Fail(TEXT("AlreadyPresent"), TEXT("Yog.AlreadyPresent")) : Ok();
	case EYogAbility::Omnipresence:
	{
		if (C.Tile < 0 || C.Tile >= World.GetMap().GetTileCount()) { return Fail(TEXT("BadTile"), TEXT("Yog.BadTile")); }
		if (!HasSubjectAt(World, C.Tile)) { return Fail(TEXT("NoSubject"), TEXT("Yog.NoSubject")); }
		const FPerson* P = Hero(World);
		if (P && P->IsOnMap() && World.GetGrid().GetDistance(P->TileIndex, C.Tile) <= 1) { return Fail(TEXT("AlreadyThere"), TEXT("Yog.AlreadyThere")); }
		if (P && !P->IsOnMap() && World.GetCities().GetCityOf(C.Issuer) == OwnCityAt(World, C.Tile) && OwnCityAt(World, C.Tile).IsSet()) { return Fail(TEXT("AlreadyThere"), TEXT("Yog.AlreadyThere")); }
		if (XWBattleState::FindZoneOf(World, C.Issuer) != INDEX_NONE) { return Fail(TEXT("InBattle"), TEXT("Yog.InBattle")); }
		if (P && !P->IsOnMap() && XWMovement::CanLeaveCity(World, C.Issuer) != ECityPassResult::Ok) { return Fail(TEXT("NoLanding"), TEXT("Yog.NoLanding")); }
		return LandingTile(World, C.Issuer, C.Tile) != INDEX_NONE ? Ok() : Fail(TEXT("NoLanding"), TEXT("Yog.NoLanding"));
	}
	case EYogAbility::KinSense:
	case EYogAbility::LookPerson:   // 看这个人：同万子同感，是主角自己的、加价
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Target);
		if (!P) { return Fail(TEXT("NoPerson"), TEXT("Yog.NoPerson")); }
		return S.Panels.Contains(C.Target) ? Fail(TEXT("AlreadyOpen"), TEXT("Yog.PanelAlreadyOpen")) : Ok();
	}
	case EYogAbility::BloodPull:
	{
		FString WhyKey;
		return CanFate(World, C.Slot, WhyKey) ? Ok() : Fail(TEXT("CannotNudge"), *WhyKey);
	}
	default: return Fail(TEXT("YogLocked"), TEXT("Yog.Later"));
	}
}

FCommandResult Execute(FXWWorld& World, const FXWCommand& C)
{
	const EYogAbility A = AbilityOf(C.Verb);
	const FYogAbilityDef* D = Find(A);
	if (!D) { return Fail(TEXT("BadVerb"), TEXT("Command.BadVerb")); }
	FWorldYogAbilities& S = World.YogAbilities;
	FCommandResult R = Ok();
	if (const float Cost = GetCost(World, A); Cost > 0.0f) { XWHoldings::Spend(World, PurseOf(World, C.Issuer), EYieldType::Divinity, Cost, TEXT("YogAbility")); }   // 花本国国库的神性（含加价）
	if (D->bEscalate)   // 加价的计数（看这个人、现身共用）
	{
		if (S.EscalateTurn != World.GetCurrentTurn()) { S.EscalateTurn = World.GetCurrentTurn(); S.EscalateUses = 0; }
		++S.EscalateUses;
	}
	switch (A)
	{
	case EYogAbility::Omniscience:   // 只是视角，不动世界：这一年那一片全开、那里的人看得到心声
		S.PresenceTile = C.Tile;
		XWVision::RefreshKnowledge(World, HeroCiv(World));
		break;
	case EYogAbility::Omnipresence:   // 真身瞬移过去：有人看见，那一片主流信仰的神注视他
	{
		const int32 Land = LandingTile(World, C.Issuer, C.Tile);
		const FPerson* P = Hero(World);
		if (P && !P->IsOnMap()) { XWMovement::LeaveCity(World, C.Issuer); }   // 先出城（站到城边），再瞬移
		XWMovement::PlacePersonAt(World, C.Issuer, Land);
		if (OwnCityAt(World, C.Tile).IsSet()) { XWMovement::EnterCity(World, C.Issuer); }   // 落在自己的城：进城
		if (FPerson* Moved = World.GetEntities().FindPerson(C.Issuer)) { Moved->MovementLeft = 0.0f; }
		const FGodHandle God = LocalGod(World, C.Tile);
		if (God.IsSet() && Params().PresenceGaze > 0.0f)
		{
			XWNetwork::Add(World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(World.GetProtagonist()), Params().PresenceGaze, TEXT("YogOmnipresence"));
		}
		Witness(World, C.Issuer, Land);   // 那一片的人看见了，知道是主角
		if (PowerListener()) { PowerListener()(World, TEXT("Appear")); }
		break;
	}
	case EYogAbility::KinSense:
		S.Panels.AddUnique(C.Target);
		XWNyarlathotep::Hide(World, ENyarHidden::AdamLink, C.Issuer);   // 借的是亚当的权能：奈亚替他藏着
		break;
	case EYogAbility::LookPerson:   // 看这个人：这一年他的面板全开、看得到心声
		S.Panels.AddUnique(C.Target);
		if (PowerListener()) { PowerListener()(World, TEXT("LookPerson")); }
		break;
	case EYogAbility::BloodPull:
		XWErrands::Nudge(World, C.Slot);
		XWNyarlathotep::Hide(World, ENyarHidden::AdamLink, C.Issuer);
		break;
	default:
		return Fail(TEXT("YogLocked"), TEXT("Yog.Later"));
	}
	StartCooldown(World, *D);
	Harm(World, *D);
	XWGodKingdom::SyncOne(World, C.Issuer);   // 神国：花了国库，神性跟着少
	UE_LOG(LogXWCore, Log, TEXT("[XW.YogAbilities] Yog ability %s used (turn %d)"), GetYogAbilityId(A), World.GetCurrentTurn());
	return R;
}

// --- 心声 ---------------------------------------------------------------------

bool IsInAppearance(const FXWWorld& World, FPersonHandle Person)
{
	const FPersonHandle Hero = World.GetProtagonist();
	const FPerson* H = World.GetEntities().FindPerson(Hero);
	if (!H || !Person.IsSet() || Person == Hero || !World.GetEntities().FindPerson(Person)) { return false; }
	if (!H->IsOnMap() && World.GetCities().GetCityOf(Hero) == World.GetCities().GetCapitalOf(H->Civilization)) { return false; }   // 在宫里：不算现身
	const int32 Center = TileOf(World, Hero), At = TileOf(World, Person);
	return Center != INDEX_NONE && At != INDEX_NONE && World.GetGrid().GetDistance(Center, At) <= FMath::Max(0, Params().PresenceRadius);
}

bool IsInnerVoiceOn(const FXWWorld& World) { return World.YogAbilities.PresenceTile != INDEX_NONE || World.YogAbilities.Panels.Num() > 0; }

bool GetInnerView(const FXWWorld& World, FPersonHandle Person, FInnerView& Out)
{
	Out = FInnerView();
	if (!World.GetEntities().FindPerson(Person) || !IsRevealed(World, Person)) { return false; }
	const FPersonHandle King = World.GetProtagonist();
	if (King.IsSet() && King != Person)
	{
		Out.KingAffection = XWBonds::GetEffective(World, Person, TEXT("Affection"), King);
		Out.Regard = XWAuthority::GetRegard(World, Person, King);
	}
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
	{
		for (const FRelationTie& Tie : Book->Ties)   // 按第一次交集的先后 —— 同值取先来的，确定
		{
			if (const FPersonHandle Other = Tie.Target.AsPerson(); Other.IsSet())
			{
				const float Grudge = XWBonds::GetGrudge(World, Person, Other);
				if (Grudge > Out.GrudgeValue) { Out.Grudge = Other; Out.GrudgeValue = Grudge; }
				if (Tie.Get(TEXT("Love")) > Out.LoveValue) { Out.Love = Other; Out.LoveValue = Tie.Get(TEXT("Love")); }
				if (Tie.Get(TEXT("Rivalry")) > Out.EnvyValue) { Out.Envy = Other; Out.EnvyValue = Tie.Get(TEXT("Rivalry")); }
				if (Tie.Get(TEXT("Lust")) > Out.LustValue && !Tie.HasLabel(TEXT("Spouse")) && !Tie.HasLabel(TEXT("Lover"))) { Out.Lust = Other; Out.LustValue = Tie.Get(TEXT("Lust")); }   // 对配偶、恋人的不算隐情
			}
			else if (Tie.Target.AsGod().IsSet())
			{
				Out.Faith = FMath::Max(Out.Faith, Tie.Get(TEXT("Faith")));
			}
		}
	}
	Out.Belief = XWStances::GetMainGod(World, Person);
	if (Out.Belief.IsSet()) { Out.Faith = XWStances::GetFaith(World, Person, Out.Belief); }
	return true;
}

// --- 看到的 -------------------------------------------------------------------

bool IsPanelOpen(const FXWWorld& World, FPersonHandle Person) { return World.YogAbilities.Panels.Contains(Person); }

bool IsRevealed(const FXWWorld& World, FPersonHandle Person)
{
	return IsPanelOpen(World, Person) || WithinPresence(World, TileOf(World, Person));
}

bool IsPresentAt(const FXWWorld& World, int32 Tile)
{
	const FPersonHandle H = World.GetProtagonist();
	const int32 At = TileOf(World, H);
	return At != INDEX_NONE && Tile != INDEX_NONE && World.GetGrid().GetDistance(At, Tile) <= 1;
}

void AddPresenceSight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& InOutTiles)
{
	const int32 Center = World.YogAbilities.PresenceTile;
	if (Center == INDEX_NONE || !Civ.IsSet() || Civ != HeroCiv(World)) { return; }
	TArray<FSpatialTileHit> Tiles;
	XWSpatial::GetTilesWithin(World, Center, FMath::Max(0, Params().PresenceRadius), ESpatialDistance::Hex, Tiles);
	for (const FSpatialTileHit& H : Tiles) { InOutTiles.Add(H.Tile); }
}

// --- 解封 ---------------------------------------------------------------------

bool TickUnseal(FXWWorld& World)
{
	const FPersonHandle HeroHandle = World.GetProtagonist();
	FPerson* P = World.GetEntities().FindPerson(HeroHandle);
	if (!P || !P->bSkillsSealed || !XWAdam::IsFreed(World)) { return false; }
	bool bOtherQuasi = false;   // 别的文明一位活着的准神（世界构造第五节「两位准神解除」）
	World.GetEntities().ForEachPerson([&bOtherQuasi, P](FPersonHandle, const FPerson& X)
	{
		if (X.Rank == ESequenceRank::QuasiGod && X.Civilization.IsSet() && X.Civilization != P->Civilization) { bOtherQuasi = true; }
	});
	if (!bOtherQuasi) { return false; }
	P->bSkillsSealed = false;
	// 解封只解开术式与大招，神性照样等于国库（神国）
	// 解开就马上有：从犹格的神赐里挑一条放进神赐槽（构筑槽之后那一格，同主教晋升）
	const FName Pathway = XWSequence::GetPathwayOf(World, HeroHandle);
	const FName GodSkill = XWSequence::PickGodSkillFor(World, HeroHandle, Pathway);
	P = World.GetEntities().FindPerson(HeroHandle);
	if (P && !GodSkill.IsNone())
	{
		const int32 GodSlot = FMath::Clamp(GetSequenceConstructSlots(P->Rank), 0, FPerson::SkillSlotCount - 1);
		P->SkillSlots[GodSlot] = GodSkill;
	}
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::Unsealed;   // 众神时代读它
		E.Person = HeroHandle;
		E.Id = GodSkill;
		XWEvents::Note(World, MoveTemp(E));
	}
	{
		FChronicleEntry Entry;   // 犹格这时才知道亚当被救了（剧情关着，只留这一条）
		Entry.Kind = EChronicleKind::Unsealed;
		Entry.Person = HeroHandle;
		Entry.SubjectName = P ? P->Name : FString();
		XWChronicle::Note(World, MoveTemp(Entry));
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.YogAbilities] Turn %d: the protagonist's seal broke (god skill %s)"), World.GetCurrentTurn(), *GodSkill.ToString());
	return true;
}

// --- 年末 ---------------------------------------------------------------------

void TickTurn(FXWWorld& World)
{
	FWorldYogAbilities& S = World.YogAbilities;
	S.Panels.Reset();
	S.PresenceTile = INDEX_NONE;   // 视野在这之后的那次刷新里收回
}
}

// ---- 人物面板的只读口（只读，不改规则） ----

namespace XWYogAbilities
{
	void GetSecrets(const FXWWorld& World, FPersonHandle Person, TArray<FInnerSecret>& Out)
	{
		Out.Reset();
		FInnerView V;
		if (!GetInnerView(World, Person, V)) { return; }
		const FNetNode Me = FNetNode::Of(Person);

		// 没败露的私吞：近两年他经手、暗中流走的钱（收入账的经手人），按从哪里流走的合起来
		const int32 Year = World.Holdings.Entries.Num() > 0 ? World.Holdings.Entries.Last().Year : 0;
		TMap<FHolder, float> Skims;
		for (const FLedgerEntry& E : World.Holdings.Entries)
		{
			if (E.Agent == Person && E.bSecret && E.Yield == EYieldType::Gold && E.Year >= Year - 1 && E.Amount > 0.0f) { Skims.FindOrAdd(E.From) += E.Amount; }
		}
		TArray<FHolder> SkimFrom;
		Skims.GetKeys(SkimFrom);
		SkimFrom.Sort();   // 按句柄排（CS-10-01）
		for (const FHolder& From : SkimFrom)
		{
			FInnerSecret& X = Out.AddDefaulted_GetRef();
			X.Kind = TEXT("Skim");
			X.City = From.AsCity();
			X.Amount = Skims[From];
			X.bDanger = true;
		}

		// 最强的恩怨、藏着的爱慕、较劲（同心声）
		if (V.Grudge.IsSet()) { FInnerSecret& X = Out.AddDefaulted_GetRef(); X.Kind = TEXT("Grudge"); X.Person = V.Grudge; X.Amount = V.GrudgeValue; X.bDanger = V.GrudgeValue >= 70.0f; }
		if (V.Love.IsSet()) { FInnerSecret& X = Out.AddDefaulted_GetRef(); X.Kind = TEXT("Love"); X.Person = V.Love; X.Amount = V.LoveValue; }
		if (V.Envy.IsSet()) { FInnerSecret& X = Out.AddDefaulted_GetRef(); X.Kind = TEXT("Envy"); X.Person = V.Envy; X.Amount = V.EnvyValue; }
		if (V.Lust.IsSet() && V.LustValue >= XWParams::Get<FYogAbilityParams>().InnerVoiceLine) { FInnerSecret& X = Out.AddDefaulted_GetRef(); X.Kind = TEXT("Lust"); X.Person = V.Lust; X.Amount = V.LustValue; }

		// 最强的畏惧：对谁怕得最深（王以外）
		if (const FRelationBook* Book = XWNetwork::FindBook(World, Me))
		{
			const FPersonHandle King = World.GetRulerOf(World.GetEntities().FindPerson(Person) ? World.GetEntities().FindPerson(Person)->Civilization : FCivilizationHandle());
			FPersonHandle Best;
			float BestV = 0.0f;
			for (const FRelationTie& T : Book->Ties)
			{
				if (T.Target.Kind != ENetNodeKind::Person || T.Target.AsPerson() == King) { continue; }
				const float F = T.Get(TEXT("Fear"));
				if (F > BestV) { BestV = F; Best = T.Target.AsPerson(); }
			}
			if (Best.IsSet() && BestV >= 20.0f) { FInnerSecret& X = Out.AddDefaulted_GetRef(); X.Kind = TEXT("Fear"); X.Person = Best; X.Amount = BestV; }
		}

		Out.StableSort([](const FInnerSecret& A, const FInnerSecret& B) { return A.bDanger && !B.bDanger; });   // 会出事的置顶
		if (Out.Num() > 5) { Out.SetNum(5); }
	}
}
