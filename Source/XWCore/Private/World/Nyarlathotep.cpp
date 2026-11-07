// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Nyarlathotep.h"

#include "World/XWWorld.h"

const TCHAR* GetNyarHiddenId(ENyarHidden Kind)
{
	switch (Kind)
	{
	case ENyarHidden::AdamLink:  return TEXT("AdamLink");
	case ENyarHidden::AdamFreed: return TEXT("AdamFreed");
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

}
