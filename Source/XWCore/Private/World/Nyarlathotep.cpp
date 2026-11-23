// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Nyarlathotep.h"

#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "World/Aging.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"

const TCHAR* GetNyarHiddenId(ENyarHidden Kind)
{
	switch (Kind)
	{
	case ENyarHidden::AdamLink:  return TEXT("AdamLink");
	case ENyarHidden::AdamFreed: return TEXT("AdamFreed");
	case ENyarHidden::Possession: return TEXT("Possession");
	default:                     return TEXT("?");
	}
}

namespace XWNyarlathotep
{

void Hide(FXWWorld& World, ENyarHidden Kind, FPersonHandle Who)
{
	TArray<FNyarHiddenEntry>& List = World.Nyarlathotep.Hidden;
	FNyarHiddenEntry* E = List.FindByPredicate([Kind, Who](const FNyarHiddenEntry& X) { return X.Kind == Kind && X.Who == Who; });
	if (!E)
	{
		E = &List.AddDefaulted_GetRef();
		E->Kind = Kind;
		E->Who = Who;
		E->FirstTurn = World.GetCurrentTurn();
	}
	E->LastTurn = World.GetCurrentTurn();
	++E->Count;
}

const FNyarHiddenEntry* FindHidden(const FXWWorld& World, ENyarHidden Kind)
{
	return World.Nyarlathotep.Hidden.FindByPredicate([Kind](const FNyarHiddenEntry& X) { return X.Kind == Kind; });
}

bool IsHidden(const FXWWorld& World, ENyarHidden Kind) { return FindHidden(World, Kind) != nullptr; }

bool IsPossessed(const FXWWorld& World, FPersonHandle Person)
{
	const int32 Turn = World.GetCurrentTurn();
	return Person.IsSet() && World.Nyarlathotep.Possessions.ContainsByPredicate([Person, Turn](const FNyarPossession& P) { return P.Host == Person && Turn < P.EndTurn; });
}

void TickYear(FXWWorld& World)
{
	const FNyarParams& P = XWParams::Get<FNyarParams>();
	const int32 PerYear = FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
	const int32 Year = World.GetCurrentTurn() / PerYear;
	FNyarlathotepState& S = World.Nyarlathotep;
	for (const FNyarPossession& Pos : S.Possessions)   // 附身今天到期：宿主一生的记录里留一条反常（人际事件表 Signal.NyarLeft 记经历）
	{
		if (Pos.EndTurn == World.GetCurrentTurn()) { XWEvents::Signal(World, TEXT("NyarLeft"), Pos.Host); }
	}
	if (S.NextYear == INDEX_NONE) { S.NextYear = P.FirstYear; }
	if (Year < S.NextYear) { return; }
	if (S.Possessions.ContainsByPredicate([&World](const FNyarPossession& X) { return World.GetCurrentTurn() < X.EndTurn; })) { return; }   // 一次只附一个人
	// 挑宿主：王，对某个认识的国怨到 TenseGrievance 的（怨最深的那一对；注册表序 —— 确定）
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	FCivilizationHandle HostCiv, Target;
	float Best = P.TenseGrievance;
	for (FCivilizationHandle A : Civs)
	{
		const FPersonHandle King = World.GetRulerOf(A);
		const FPerson* K = World.GetEntities().FindPerson(King);
		if (!K || K->bProtagonist || World.IsPlayerControlled(A)) { continue; }   // 犹格之国的王（玩家）不附
		for (FCivilizationHandle B : Civs)
		{
			if (A == B || XWRelations::IsAtWar(World.GetEntities(), A, B)) { continue; }
			const float G = XWRelations::GetGrievance(World, A, B);
			if (G >= Best) { Best = G; HostCiv = A; Target = B; }
		}
	}
	FRandomStream& Rng = World.GetRandom(EXWRandom::Nyarlathotep);
	S.NextYear = Year + Rng.RandRange(FMath::Max(1, P.GapMin), FMath::Max(P.GapMin, P.GapMax));
	if (!HostCiv.IsSet()) { return; }   // 没有紧张的两国：这一轮落空
	FNyarPossession& Pos = S.Possessions.AddDefaulted_GetRef();
	Pos.Host = World.GetRulerOf(HostCiv);
	Pos.StartTurn = World.GetCurrentTurn();
	Pos.EndTurn = World.GetCurrentTurn() + Rng.RandRange(FMath::Max(1, P.StayMin), FMath::Max(P.StayMin, P.StayMax)) * PerYear;
	Pos.TargetCiv = Target;
	XWRelations::AddOpinion(World, HostCiv, Target, EOpinionSource::Story, -P.HatredAdd);   // 王突然真心恨那一国（来源记作剧情，不露奈亚）
	Hide(World, ENyarHidden::Possession, Pos.Host);
	UE_LOG(LogXWCore, Log, TEXT("[XW.Nyarlathotep] Year %d: Nyarlathotep possesses the ruler of civ %d (against civ %d) until turn %d"), Year, HostCiv.Index, Target.Index, Pos.EndTurn);
}

}
