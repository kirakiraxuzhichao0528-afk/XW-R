// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/GodKingdom.h"

#include "Entity/SequenceTable.h"
#include "World/Holdings.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"

namespace XWGodKingdom
{

bool IsKingdomGod(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && !P->IsMonster() && P->Rank == ESequenceRank::QuasiGod && P->Civilization.IsSet() && Person != World.Adam;
}

bool HasKingdomGod(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Except)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return false; }
	for (FPersonHandle H : C->People) { if (H != Except && IsKingdomGod(World, H)) { return true; } }
	return false;
}

FPersonHandle GetKingdomGod(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return FPersonHandle(); }
	for (FPersonHandle H : C->People) { if (IsKingdomGod(World, H)) { return H; } }
	return FPersonHandle();
}

void SyncOne(FXWWorld& World, FPersonHandle Person, bool bYearEnd)
{
	if (!IsKingdomGod(World, Person)) { return; }
	FPerson* P = World.GetEntities().FindPerson(Person);
	const FCivilizationHandle Civ = P->Civilization;
	const FHolder Purse = FHolder::Treasury(Civ);
	const float* Last = World.YogAbilities.GodSynced.Find(Person);
	const float Lost = Last ? FMath::Max(0.0f, *Last - P->BoundReason) : 0.0f;   // 上次同步以来掉的（交战、神战、探索失败）；第一次同步不扣
	if (Lost > 0.0f)
	{
		const float Have = FMath::Max(0.0f, XWHoldings::Get(World, Purse, EYieldType::Divinity));
		if (Have > 0.0f) { XWHoldings::Spend(World, Purse, EYieldType::Divinity, FMath::Min(Lost, Have), TEXT("GodWounded")); }
	}
	P = World.GetEntities().FindPerson(Person);
	const float Now = FMath::Max(0.0f, XWHoldings::Get(World, Purse, EYieldType::Divinity));
	P->DivinityCap = Now;
	P->BoundReason = Now;
	World.YogAbilities.GodSynced.Add(Person, Now);
	if (Now <= 0.0f) { P->bIncapacitated = true; }   // 国库空了：倒下，不死（用户 11-11）
	else if (bYearEnd && P->bIncapacitated) { P->bIncapacitated = false; P->DownedTurn = INDEX_NONE; }
}

namespace
{
	/** 灭国：一国丢了最后一座城，它的准神陨落（用户 11-11 定乙） */
	void OnKingdomEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::CityChangedHands || !Event.OtherCiv.IsSet()) { return; }
		TArray<FCityHandle> Left;
		World.GetCities().GetCitiesOf(Event.OtherCiv, Left);
		if (Left.Num() > 0) { return; }
		const FCivilization* C = World.GetEntities().FindCivilization(Event.OtherCiv);
		if (!C) { return; }
		TArray<FPersonHandle> Gods;
		for (FPersonHandle H : C->People) { if (IsKingdomGod(World, H)) { Gods.Add(H); } }   // 主角也一样：犹格之国丢光城，主角陨落、这一局输（用户 11-12 定乙；灭国重建只对别国）
		for (FPersonHandle H : Gods)
		{
			if (const FPerson* P = World.GetEntities().FindPerson(H)) { UE_LOG(LogXWCore, Log, TEXT("[XW.GodKingdom] Turn %d: %s falls with the kingdom"), World.GetCurrentTurn(), *P->Name); }
			World.YogAbilities.GodSynced.Remove(H);
			World.KillPerson(H, World.GetRulerOf(Event.Civ), TEXT("KingdomFell"));   // 主角死了走灭亡结局（YogStart 的死亡监听）
		}
	}
	FXWEventListenerRegistrar GKingdomListen(&OnKingdomEvent, nullptr);
}

void SyncAll(FXWWorld& World, bool bYearEnd)
{
	TArray<FPersonHandle> Gods;
	World.GetEntities().ForEachPerson([&World, &Gods](FPersonHandle H, const FPerson&) { if (IsKingdomGod(World, H)) { Gods.Add(H); } });   // 注册表序：确定
	for (FPersonHandle H : Gods) { SyncOne(World, H, bYearEnd); }
}

} // namespace XWGodKingdom
