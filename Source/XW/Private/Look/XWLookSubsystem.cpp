// Copyright Epic Games, Inc. All Rights Reserved.

#include "Look/XWLookSubsystem.h"

#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#include "Render/XWMapRenderer.h"

#define LOCTEXT_NAMESPACE "XWLook"

namespace XWLooks
{
	TConstArrayView<FXWLookInfo> GetAll()
	{
		// 中文名按「时段 · 特征」起，与 Scripts/create_xw_look_levels.py 的九张一一对应
		static const TArray<FXWLookInfo> Looks =
		{
			{ EXWLook::DaySunny,         TEXT("XWLook_DaySunny"),         LOCTEXT("DaySunny",         "白昼 · 晴") },
			{ EXWLook::DaySoft,          TEXT("XWLook_DaySoft"),          LOCTEXT("DaySoft",          "白昼 · 柔光") },
			{ EXWLook::DayBackLit,       TEXT("XWLook_DayBackLit"),       LOCTEXT("DayBackLit",       "白昼 · 逆光") },
			{ EXWLook::DaySunnyDimBloom, TEXT("XWLook_DaySunnyDimBloom"), LOCTEXT("DaySunnyDimBloom", "白昼 · 晴（弱泛光）") },
			{ EXWLook::DuskWarm,         TEXT("XWLook_DuskWarm"),         LOCTEXT("DuskWarm",         "黄昏 · 暖") },
			{ EXWLook::DuskDeepOrange,   TEXT("XWLook_DuskDeepOrange"),   LOCTEXT("DuskDeepOrange",   "黄昏 · 深橙") },
			{ EXWLook::DuskGreen,        TEXT("XWLook_DuskGreen"),        LOCTEXT("DuskGreen",        "黄昏 · 青绿") },
			{ EXWLook::NightDark,        TEXT("XWLook_NightDark"),        LOCTEXT("NightDark",        "夜 · 暗") },
			{ EXWLook::NightBright,      TEXT("XWLook_NightBright"),      LOCTEXT("NightBright",      "夜 · 亮") },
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

#undef LOCTEXT_NAMESPACE
