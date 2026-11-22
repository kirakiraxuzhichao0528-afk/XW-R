// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Adam.h"
#include "World/WorldEvents.h"
#include "World/GodKingdom.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTemplate.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "Movement/MovementRules.h"
#include "World/Holdings.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "Entity/CityRegistry.h"
#include "Entity/AppearanceTypes.h"
#include "World/Nyarlathotep.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "World/WorldMovement.h"
#include "Core/XWLog.h"

namespace XWAdam
{
namespace
{
	const FAdamParams& Params() { return XWParams::Get<FAdamParams>(); }

	FPerson* AdamOf(FXWWorld& World) { return World.GetEntities().FindPerson(World.Adam); }
	const FPerson* AdamOf(const FXWWorld& World) { return World.GetEntities().FindPerson(World.Adam); }
}

int32 FindTreeRootTile(const FXWWorld& World)
{
	const int32 Center = World.GetGenResult().TreeCenterTile;
	if (World.GetGrid().IsValidIndex(Center)) { return Center; }
	// 没有树根（场景的小地图、旧生成结果）：地图正中，水上就找最近的站得住的地
	const int32 W = World.GetGrid().GetWidth(), H = World.GetGrid().GetHeight();
	const int32 Mid = (H / 2) * W + W / 2;
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Mid, FMath::Max(W, H), Disk);
	FMovementCostParams Move = World.MovementParams;
	for (int32 T : Disk)
	{
		if (World.GetGrid().IsValidIndex(T) && XWMovement::IsStandable(World.GetMap(), T, Move)) { return T; }
	}
	return World.GetGrid().IsValidIndex(Mid) ? Mid : INDEX_NONE;
}

void SeedGuardians(FXWWorld& World)
{
	const FPerson* Adam = AdamOf(World);
	if (!Adam || !Adam->IsOnMap()) { return; }
	const int32 Cage = Adam->TileIndex;
	// 守在囚笼边：树根那一圈（`TreeRootTiles`）里挨着囚笼、站得住的格，按格号挑 —— 确定性；没有就挤在囚笼那一格
	TArray<int32> Spots;
	TArray<int32> Neighbors;
	World.GetGrid().GetNeighbors(Cage, Neighbors);
	Neighbors.Sort();
	for (int32 T : Neighbors)
	{
		if (World.GetGrid().IsValidIndex(T) && XWMovement::IsStandable(World.GetMap(), T, World.MovementParams)) { Spots.Add(T); }
	}
	const FName Pathway = Adam->AssignedPathway;
	for (int32 I = 0; I < FMath::Max(0, Params().GuardianCount); ++I)
	{
		FPerson P = XWPersonTemplates::RollDefault(World.GetRandom(EXWRandom::Birth));
		P.Name = XWText::Fmt(TEXT("Name.AdamGuardian"), TEXT("Index"), XWText::Int(I + 1));
		P.Rank = ESequenceRank::Angel;   // 两位真的天使（世界构造第 1 层收尾）；天使寿命 2000 年，一局守得住
		P.AssignedPathway = Pathway;
		P.BoundReason = GetDivinityThreshold(ESequenceRank::Angel);
		P.DivinityCap = P.BoundReason;
		P.State = EPersonState::OnMap;
		const int32 Spot = Spots.IsValidIndex(I) ? Spots[I] : Cage;
		P.TileIndex = Spot;
		P.MaxMovement = 0.0f;   // 守在那里，不离开
		P.MovementLeft = 0.0f;
		const FPersonHandle H = World.GetEntities().AddUnaffiliatedPerson(MoveTemp(P));
		if (!H.IsSet()) { continue; }
		if (!XWMovement::PlacePersonAt(World, H, Spot) && Spot != Cage) { XWMovement::PlacePersonAt(World, H, Cage); }
		if (FPerson* Spawned = World.GetEntities().FindPerson(H)) { XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool()); }   // 理性从池里划（`C0-01`）
		World.AdamState.Guardians.Add(H);
	}
	UE_LOG(LogXWCore, Display, TEXT("[XW.Adam] Adam's prison at tile %d, %d guardians"), Cage, World.AdamState.Guardians.Num());
}

bool IsFreed(const FXWWorld& World) { return World.AdamState.bFreed; }

bool IsCaged(const FXWWorld& World) { return AdamOf(World) != nullptr && !World.AdamState.bFreed; }

bool IsGuardian(const FXWWorld& World, FPersonHandle Person) { return Person.IsSet() && World.AdamState.Guardians.Contains(Person); }

bool IsImmobile(const FXWWorld& World, FPersonHandle Person)
{
	return (Person == World.Adam && Person.IsSet() && !World.AdamState.bFreed) || IsGuardian(World, Person);
}

bool TryRescueHero(FXWWorld& World, FPersonHandle Victim)
{
	if (!Victim.IsSet() || Victim != World.GetProtagonist() || !IsCaged(World)) { return false; }
	if (World.GetCurrentTurn() < World.AdamState.RescueReadyTurn) { return false; }
	FPerson* Hero = World.GetEntities().FindPerson(Victim);
	FPerson* Adam = AdamOf(World);
	if (!Hero || !Adam) { return false; }
	const float Give = FMath::Min(Hero->DivinityCap * FMath::Clamp(Params().RescueShare, 0.0f, 1.0f), Adam->BoundReason);
	if (Give <= 0.0f) { return false; }
	Adam->BoundReason -= Give;   // 亚当把自己的神性灌进犹格之国的国库（神国，用户 11-11：主角的神性就是国库）
	XWHoldings::Earn(World, FHolder::Treasury(Hero->Civilization), EYieldType::Divinity, Give, TEXT("AdamRescue"));
	Hero = World.GetEntities().FindPerson(Victim);
	Hero->bIncapacitated = false;
	Hero->DownedTurn = INDEX_NONE;
	World.AdamState.RescueReadyTurn = World.GetCurrentTurn() + FMath::Max(1, Params().RescueCooldown);
	XWNyarlathotep::Hide(World, ENyarHidden::AdamLink, Victim);
	XWGodKingdom::SyncOne(World, Victim);
	UE_LOG(LogXWCore, Log, TEXT("[XW.Adam] Turn %d: Adam poured %.0f divinity into the protagonist (hidden by Nyarlathotep)"), World.GetCurrentTurn(), Give);
	return true;
}

bool Free(FXWWorld& World, FCivilizationHandle Civ)
{
	if (!IsCaged(World) || !Civ.IsSet() || !World.GetEntities().FindCivilization(Civ)) { return false; }
	World.AdamState.bFreed = true;
	World.AdamState.FreedTurn = World.GetCurrentTurn();
	{
		FWorldEvent Freed;   // 内容审核第 3 批：神谕「解救亚当」听它
		Freed.Kind = EWorldEventKind::AdamFreed;
		Freed.Civ = Civ;
		Freed.Person = World.Adam;
		XWEvents::Note(World, MoveTemp(Freed));
	}
	World.GetEntities().ReassignPerson(World.Adam, Civ);   // 入籍：他是自由行动的臣子，不用神授（世界构造第 1 层第二轮）
	if (FPerson* Adam = AdamOf(World)) { Adam->MaxMovement = XWMovement::ComputeMaxMovement(World, *Adam); Adam->MovementLeft = Adam->MaxMovement; }
	XWNyarlathotep::Hide(World, ENyarHidden::AdamFreed, World.Adam);   // 犹格不知道
	UE_LOG(LogXWCore, Log, TEXT("[XW.Adam] Turn %d: Adam was freed and joined civ %d"), World.GetCurrentTurn(), Civ.Index);
	return true;
}

bool BearForCity(FXWWorld& World, FCityHandle City, FPerson& OutPerson, bool& bOutFromPool, FAppearance& OutAppearance)
{
	if (!World.GetEntities().FindPerson(World.Adam)) { return false; }
	NoteCivPeople(World, City);   // 别的路子进来的人（攻城、投奔）也算
	const FCity* C = World.GetCities().Find(City);
	const FCivilization* Civ = C ? World.GetEntities().FindCivilization(C->Civilization) : nullptr;
	if (!Civ || Civ->bAdamDone) { return false; }
	FRandomStream& Rand = World.GetRandom(EXWRandom::Birth);
	bOutFromPool = XWAdam::TakeFromBirthPool(World, OutPerson, OutAppearance);
	if (!bOutFromPool)
	{
		OutPerson = XWPersonTemplates::RollDefault(Rand);
		OutPerson.Gender = World.AdamState.Births % 2 == 0 ? EGender::Male : EGender::Female;   // 男女轮流
	}
	OutPerson.Age = Rand.RandRange(Params().BornMinAge, FMath::Max(Params().BornMinAge, Params().BornMaxAge));   // 成年（18 ~ 24）
	++World.AdamState.Births;
	return true;
}

void OnBornForCity(FXWWorld& World, FPersonHandle Person, FCityHandle City)
{
	XWKin::SetAdamAsParent(World, Person);
	const FCity* C = World.GetCities().Find(City);
	const FPersonHandle King = C ? XWGovernor::GetMonarch(World, C->Civilization) : FPersonHandle();
	if (King.IsSet() && King != Person)
	{
		if (Params().BornTrust > 0.0f) { XWNetwork::Add(World, FNetNode::Of(Person), TEXT("Trust"), FNetNode::Of(King), Params().BornTrust, TEXT("AdamBorn")); }
		if (Params().BornLoyalty > 0.0f) { XWNetwork::Add(World, FNetNode::Of(Person), TEXT("Loyalty"), FNetNode::Of(King), Params().BornLoyalty, TEXT("AdamBorn")); }
	}
}

void NoteCivPeople(FXWWorld& World, FCityHandle City)
{
	const FCity* C = World.GetCities().Find(City);
	FCivilization* Civ = C ? World.GetEntities().FindCivilization(C->Civilization) : nullptr;
	if (!Civ || Civ->bAdamDone || Civ->People.Num() < FMath::Max(1, Params().StopAtPeople)) { return; }
	Civ->bAdamDone = true;
	UE_LOG(LogXWCore, Log, TEXT("[XW.Adam] Turn %d: %s has %d people; Adam stops bearing for it"), World.GetCurrentTurn(), *Civ->Name, Civ->People.Num());
}

void TickYear(FXWWorld& World)
{
	if (!IsCaged(World) || Params().LeakDivinity <= 0.0f) { return; }
	const FPersonHandle Hero = World.GetProtagonist();
	if (!World.GetEntities().FindPerson(Hero)) { return; }
	const FPerson* HeroP = World.GetEntities().FindPerson(Hero);
	if (!HeroP || !HeroP->Civilization.IsSet()) { return; }
	XWHoldings::Earn(World, FHolder::Treasury(HeroP->Civilization), EYieldType::Divinity, Params().LeakDivinity, TEXT("AdamLeak"));   // 进主角那一国的国库（权能花国库，用户 11-11）
	XWNyarlathotep::Hide(World, ENyarHidden::AdamLink, Hero);
}

}
