// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Family.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FFamilyParams& FamParams() { return XWParams::Get<FFamilyParams>(); }

	float FamGet(const FXWWorld& World, FPersonHandle From, const TCHAR* Kind, FPersonHandle To)
	{
		return XWNetwork::Get(World, FNetNode::Of(From), FName(Kind), FNetNode::Of(To));
	}

	/** 能参加自动配对：活着、不是怪物、不是主角、没失控 */
	bool FamCanAutoPair(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() && !P->bProtagonist && !P->bRogue;
	}

	struct FFamCandidate
	{
		FPersonHandle A, B;
		int32 Priority = 1;   // 0 恋人、1 搭伙
		float Score = 0.0f;
	};

	void FamNote(FXWWorld& World, EWorldEventKind Kind, FPersonHandle A, FPersonHandle B, int32 Count)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Person = A;
		E.Other = B;
		E.Count = Count;
		XWEvents::Note(World, MoveTemp(E));
	}
}

namespace XWFamily
{

bool IsAdult(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && P->Age >= FamParams().AdultAge;
}

bool CanMarry(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName* OutWhy)
{
	auto Fail = [OutWhy](const TCHAR* Why) { if (OutWhy) { *OutWhy = FName(Why); } return false; };
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	if (!PA || !PB || PA->IsMonster() || PB->IsMonster()) { return Fail(TEXT("Gone")); }
	if (A == B) { return Fail(TEXT("SamePerson")); }
	if (!IsAdult(World, A) || !IsAdult(World, B)) { return Fail(TEXT("NotAdult")); }
	if (XWKin::GetSpouse(World, A).IsSet() || XWKin::GetSpouse(World, B).IsSet()) { return Fail(TEXT("Married")); }
	if (XWKin::IsCloseKin(World, A, B)) { return Fail(TEXT("CloseKin")); }
	return true;
}

bool Wed(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bArranged, FName Reason)
{
	if (!XWKin::Marry(World, A, B, bArranged, Reason)) { return false; }
	FamNote(World, EWorldEventKind::Married, A, B, bArranged ? 1 : 0);
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s and %s married%s"), *PA->Name, *PB->Name, bArranged ? TEXT(" (arranged)") : TEXT(""));
	return true;
}

void TickYear(FXWWorld& World)
{
	const FFamilyParams& P = FamParams();

	// ① 配对：每座城（注册表序），城里能配的市民两两看（句柄序）
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		TArray<FPersonHandle> Pool;
		for (FPersonHandle H : City->Citizens) { if (FamCanAutoPair(World, H) && IsAdult(World, H) && !XWKin::GetSpouse(World, H).IsSet()) { Pool.Add(H); } }
		Pool.Sort([](const FPersonHandle& X, const FPersonHandle& Y) { return X.Index < Y.Index; });
		TArray<FFamCandidate> Pairs;
		for (int32 I = 0; I < Pool.Num(); ++I)
		{
			for (int32 J = I + 1; J < Pool.Num(); ++J)
			{
				const FPersonHandle A = Pool[I], B = Pool[J];
				if (!CanMarry(World, A, B)) { continue; }
				FFamCandidate C{ A, B };
				if (XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("Lover"), FNetNode::Of(B)))
				{
					C.Priority = 0;
					C.Score = FMath::Min(FamGet(World, A, TEXT("Love"), B), FamGet(World, B, TEXT("Love"), A));
				}
				else
				{
					C.Score = FMath::Min(FamGet(World, A, TEXT("Affection"), B), FamGet(World, B, TEXT("Affection"), A));
					if (C.Score < P.MarryAffectionLine) { continue; }
				}
				Pairs.Add(C);
			}
		}
		Pairs.StableSort([](const FFamCandidate& X, const FFamCandidate& Y) { return X.Priority != Y.Priority ? X.Priority < Y.Priority : X.Score > Y.Score; });
		TSet<FPersonHandle> Taken;
		for (const FFamCandidate& C : Pairs)
		{
			if (Taken.Contains(C.A) || Taken.Contains(C.B)) { continue; }
			if (Wed(World, C.A, C.B, false, C.Priority == 0 ? FName(TEXT("Love")) : FName(TEXT("Match"))))
			{
				Taken.Add(C.A);
				Taken.Add(C.B);
			}
		}
	}

	// ② 离婚：任一方好感低、并且厌恶或仇恨过线（每对看一次：句柄小的那方起头）
	TArray<TPair<FPersonHandle, FPersonHandle>> Splits;
	World.GetEntities().ForEachPerson([&World, &P, &Splits](FPersonHandle H, const FPerson& Person)
	{
		if (Person.IsMonster()) { return; }
		const FPersonHandle S = XWKin::GetSpouse(World, H);
		if (!S.IsSet() || S.Index < H.Index) { return; }
		auto Sour = [&World, &P](FPersonHandle From, FPersonHandle To)
		{
			return FamGet(World, From, TEXT("Affection"), To) < P.DivorceAffectionBelow
				&& (FamGet(World, From, TEXT("Dislike"), To) >= P.DivorceDislikeLine || FamGet(World, From, TEXT("Hatred"), To) >= P.DivorceHatredLine);
		};
		if (Sour(H, S) || Sour(S, H)) { Splits.Emplace(H, S); }
	});
	for (const TPair<FPersonHandle, FPersonHandle>& Pair : Splits)
	{
		if (XWKin::Divorce(World, Pair.Key, TEXT("Sour")))
		{
			FamNote(World, EWorldEventKind::Divorced, Pair.Key, Pair.Value, 0);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s and %s divorced"), *World.GetEntities().FindPerson(Pair.Key)->Name, *World.GetEntities().FindPerson(Pair.Value)->Name);
		}
	}
}

} // namespace XWFamily
