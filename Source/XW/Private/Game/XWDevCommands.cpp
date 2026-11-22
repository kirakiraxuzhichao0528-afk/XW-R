// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令共用的参数解析（命令本身在 XWDevCommands<组>.cpp）
#include "Game/XWDevCommands.h"

namespace XWDev
{
	AXWDemoGameMode* GetMode()
	{
		UWorld* World = GWorld;
		AXWDemoGameMode* Mode = World ? World->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
		if (!Mode || !Mode->GetSimWorldForDev())
		{
			XW_DEV_LOG(TEXT("No game running in this level; this command only works in the game level"));
			return nullptr;
		}
		return Mode;
	}

	// --- 参数解析 ---------------------------------------------------------------
	// 序号写法（国、城是 GetAll 列表的序号，人是「#序号」）照旧；名字与「下标.代数」交给指令层 XWCommand::Parse*（代码规范 A4，CS-2-04）
	FCivilizationHandle ParseCiv(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At) || Args[At].IsNumeric())
		{
			TArray<FCivilizationHandle> Civs;
			World.GetEntities().GetAllCivilizations(Civs);
			const int32 Index = Args.IsValidIndex(At) ? FCString::Atoi(*Args[At]) : 0;
			if (Civs.IsValidIndex(Index)) { return Civs[Index]; }
			XW_DEV_LOG(TEXT("No civilization #%d (%d in total)"), Index, Civs.Num());
			return FCivilizationHandle();
		}
		FCivilizationHandle Out;
		if (XWCommand::ParseCiv(World, Args[At], Out)) { return Out; }
		XW_DEV_LOG(TEXT("Civilization not found: %s (index, name or index.generation)"), *Args[At]);
		return FCivilizationHandle();
	}

	FCityHandle ParseCity(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (Args.IsValidIndex(At) && Args[At].IsNumeric())
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			const int32 Index = FCString::Atoi(*Args[At]);
			if (Cities.IsValidIndex(Index)) { return Cities[Index]; }
			XW_DEV_LOG(TEXT("Bad city index (%d cities; see XW.Civ.Show <civ>)"), Cities.Num());
			return FCityHandle();
		}
		FCityHandle Out;
		if (Args.IsValidIndex(At) && XWCommand::ParseCity(World, Args[At], Out)) { return Out; }
		XW_DEV_LOG(TEXT("City not found: %s (index, name or index.generation; see XW.Civ.Show <civ>)"), Args.IsValidIndex(At) ? *Args[At] : TEXT("-"));
		return FCityHandle();
	}

	FPersonHandle ParsePerson(const FXWWorld& World, const TArray<FString>& Args, int32 At)
	{
		if (!Args.IsValidIndex(At))
		{
			XW_DEV_LOG(TEXT("Missing person (name, #index or index.generation)"));
			return FPersonHandle();
		}
		const FString& Arg = Args[At];
		if (Arg.StartsWith(TEXT("#")))
		{
			TArray<FPersonHandle> People;
			World.GetEntities().GetAllPeople(People);
			const int32 Index = FCString::Atoi(*Arg.Mid(1));
			if (People.IsValidIndex(Index)) { return People[Index]; }
		}
		FPersonHandle Out;
		if (XWCommand::ParsePerson(World, Arg, Out)) { return Out; }
		XW_DEV_LOG(TEXT("Person not found: %s"), *Arg);
		return FPersonHandle();
	}

	/** 交战中还没轮到他：提示现在轮到谁（ER-6-11d d2-a） */
	bool RequireTurn(const FXWWorld& World, FPersonHandle Who)
	{
		if (XWBattle::IsTurnOf(World, Who)) { return true; }
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, XWBattleState::FindZoneOf(World, Who)));
		if (Now)
		{
			XW_DEV_LOG(TEXT("%s is engaged and it is not their turn (now %s; see XW.Battle.Zones)"), Me ? *Me->Name : TEXT("?"), *Now->Name);
		}
		else
		{
			XW_DEV_LOG(TEXT("%s is engaged and their zone has finished this round; act next turn"), Me ? *Me->Name : TEXT("?"));
		}
		return false;
	}

	/** 首都库里的东西，序号就是 `XW.Vault` 列出来的 #N */
	void VaultOf(const FXWWorld& World, FCivilizationHandle Civ, TArray<FItemHandle>& Out)
	{
		Out.Reset();
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Out); }
	}
}
