// Copyright Epic Games, Inc. All Rights Reserved.

#include "Look/XWLookSubsystem.h"

#include "Render/XWLambLook.h"
#include "Game/XWNewGameConfigIO.h"
#include "Game/XWSessionSubsystem.h"
#include "Dom/JsonObject.h"

#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#include "Render/XWMapRenderer.h"
#include "Core/XWText.h"


namespace XWLooks
{
	TConstArrayView<FXWLookInfo> GetAll()
	{
		// 中文名按「时段 · 特征」起，与 Scripts/create_xw_look_levels.py 的九张一一对应
		static const TArray<FXWLookInfo> Looks =
		{
			{ EXWLook::DaySunny,         TEXT("XWLook_DaySunny"),         XWText::Get(TEXT("Look.DaySunny")) },
			{ EXWLook::DaySoft,          TEXT("XWLook_DaySoft"),          XWText::Get(TEXT("Look.DaySoft")) },
			{ EXWLook::DayBackLit,       TEXT("XWLook_DayBackLit"),       XWText::Get(TEXT("Look.DayBackLit")) },
			{ EXWLook::DaySunnyDimBloom, TEXT("XWLook_DaySunnyDimBloom"), XWText::Get(TEXT("Look.DaySunnyDimBloom")) },
			{ EXWLook::DuskWarm,         TEXT("XWLook_DuskWarm"),         XWText::Get(TEXT("Look.DuskWarm")) },
			{ EXWLook::DuskDeepOrange,   TEXT("XWLook_DuskDeepOrange"),   XWText::Get(TEXT("Look.DuskDeepOrange")) },
			{ EXWLook::DuskGreen,        TEXT("XWLook_DuskGreen"),        XWText::Get(TEXT("Look.DuskGreen")) },
			{ EXWLook::NightDark,        TEXT("XWLook_NightDark"),        XWText::Get(TEXT("Look.NightDark")) },
			{ EXWLook::NightBright,      TEXT("XWLook_NightBright"),      XWText::Get(TEXT("Look.NightBright")) },
		};
		return Looks;
	}

	const FXWLookInfo& GetInfo(EXWLook Look)
	{
		const TConstArrayView<FXWLookInfo> All = GetAll();
		for (const FXWLookInfo& Info : All)
		{
			if (Info.Look == Look)
			{
				return Info;
			}
		}
		return All[0];
	}

	FString GetPackageName(EXWLook Look)
	{
		return FString::Printf(TEXT("/Game/XW/Looks/%s"), GetInfo(Look).LevelName);
	}

	bool FindByLevelName(const FString& LevelName, EXWLook& OutLook)
	{
		for (const FXWLookInfo& Info : GetAll())
		{
			if (LevelName == Info.LevelName)
			{
				OutLook = Info.Look;
				return true;
			}
		}
		return false;
	}
}

bool UXWLookSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UXWLookSubsystem::SetLook(EXWLook Look)
{
	if (Current && CurrentLook == Look)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 画风重做：游戏地图用自做的灯光与天空（UXWLambLookComponent），不再加载演示关卡；已经载着的卸掉
	if (UXWLambLookComponent::WantedIn(World))
	{
		if (Current)
		{
			Current->OnLevelShown.RemoveAll(this);
			Current->SetIsRequestingUnloadAndRemoval(true);
			Current = nullptr;
		}
		CurrentLook = Look;
		UE_LOG(LogTemp, Log, TEXT("[XWLook] Lamb look active: demo look level not loaded (%s)"), XWLooks::GetInfo(Look).LevelName);
		return;
	}

	if (Current)
	{
		// ⚠️ 先卸旧的再载新的：两张同时在场会有两个太阳、两个天空盒
		Current->OnLevelShown.RemoveAll(this);
		Current->SetIsRequestingUnloadAndRemoval(true);
		Current = nullptr;
	}

	bool bSuccess = false;
	ULevelStreamingDynamic* Streaming = ULevelStreamingDynamic::LoadLevelInstance(
		World, XWLooks::GetPackageName(Look), FVector::ZeroVector, FRotator::ZeroRotator, bSuccess);

	if (!bSuccess || !Streaming)
	{
		UE_LOG(LogTemp, Error, TEXT("[XWLook] Look level failed to load: %s"), *XWLooks::GetPackageName(Look));
		CurrentLook = EXWLook::Num;
		return;
	}

	Current = Streaming;
	CurrentLook = Look;
	Current->OnLevelShown.AddDynamic(this, &UXWLookSubsystem::HandleLevelShown);

	UE_LOG(LogTemp, Log, TEXT("[XWLook] Switched look: %s"), XWLooks::GetInfo(Look).LevelName);
}

void UXWLookSubsystem::HandleLevelShown()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AXWMapRenderer> It(World); It; ++It)
	{
		It->OnLookLevelChanged();
	}
}

// 开局设置里的外观（开局设置与存档不回头调外观，由这里登记读写）
namespace
{
	void WriteLookSection(const FXWNewGameConfig& Config, FJsonObject& Root)
	{
		Root.SetStringField(TEXT("Look"), XWLooks::GetInfo(Config.Look).LevelName);
	}

	void ReadLookSection(const FJsonObject& Root, FXWNewGameConfig& InOutConfig)
	{
		FString LookName;
		EXWLook Look = XWLooks::Default;
		if (Root.TryGetStringField(TEXT("Look"), LookName) && XWLooks::FindByLevelName(LookName, Look)) { InOutConfig.Look = Look; }
	}

	FXWConfigSectionRegistrar GLookSection(&WriteLookSection, &ReadLookSection);
}
