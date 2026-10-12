// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWGameUserSettings.h"
#include "Core/XWText.h"

#include "Engine/Engine.h"
#include "Engine/UserInterfaceSettings.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"

namespace
{
	const float UIScaleSteps[] = { 0.75f, 0.90f, 1.00f, 1.10f, 1.25f, 1.50f };
	const int32 AutosaveSteps[] = { 0, 1, 2, 5, 10 };
	const TCHAR* const LanguageOptions[] = { TEXT("zh-Hans"), TEXT("ja") };

	constexpr float DefaultUIScale = 1.0f;
	constexpr int32 DefaultAutosaveInterval = 5;   // ⭐ 玩家介入 E-8a 用户定（原 10，2026-09-16）
	constexpr int32 DefaultAutosaveKeep = 5;        // ⭐ 用户 2026-09-16 定

	template <typename T>
	T Snap(T Value, TConstArrayView<T> Steps)
	{
		T Best = Steps[0];
		for (T Step : Steps)
		{
			if (FMath::Abs(Step - Value) < FMath::Abs(Best - Value))
			{
				Best = Step;
			}
		}
		return Best;
	}
}

UXWGameUserSettings::UXWGameUserSettings(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// ⚠️ 基类构造里调的是基类版 SetToDefaults，不会走到我们的覆写
	SetXWDefaults();
}

UXWGameUserSettings* UXWGameUserSettings::Get()
{
	return GEngine ? Cast<UXWGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

TConstArrayView<float> UXWGameUserSettings::GetUIScaleSteps()
{
	return UIScaleSteps;
}

TConstArrayView<int32> UXWGameUserSettings::GetAutosaveIntervalSteps()
{
	return AutosaveSteps;
}

TConstArrayView<const TCHAR*> UXWGameUserSettings::GetLanguageOptions()
{
	return LanguageOptions;
}

void UXWGameUserSettings::SetUIScale(float Value)
{
	UIScale = Snap<float>(Value, UIScaleSteps);
}

void UXWGameUserSettings::SetAutosaveIntervalTurns(int32 Value)
{
	AutosaveIntervalTurns = Value <= 0 ? 0 : Snap<int32>(Value, AutosaveSteps);
}

void UXWGameUserSettings::SetLanguage(const FString& Value)
{
	for (const TCHAR* Option : LanguageOptions)
	{
		if (Value == Option)
		{
			Language = Option;
			return;
		}
	}
	Language = LanguageOptions[0];
}

void UXWGameUserSettings::ApplyUIScale() const
{
	if (UUserInterfaceSettings* UISettings = GetMutableDefault<UUserInterfaceSettings>())
	{
		UISettings->ApplicationScale = UIScale;
	}
}

void UXWGameUserSettings::RestoreEditorUIScale()
{
	if (GIsEditor)
	{
		if (UUserInterfaceSettings* UISettings = GetMutableDefault<UUserInterfaceSettings>())
		{
			UISettings->ApplicationScale = 1.0f;
		}
	}
}

void UXWGameUserSettings::ApplyLanguage() const
{
	XWText::SetLanguage(Language);   // 文字表（日语版 T-0）
	if (GIsEditor)
	{
		// ⚠️ 选原文语言时引擎自己会把预览视为关闭
		FTextLocalizationManager::Get().EnableGameLocalizationPreview(Language);
	}
	else
	{
		FInternationalization::Get().SetCurrentLanguage(Language);
	}
}

void UXWGameUserSettings::RestoreEditorLanguage()
{
	if (GIsEditor)
	{
		FTextLocalizationManager::Get().DisableGameLocalizationPreview();
	}
}

void UXWGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	SetXWDefaults();
}

void UXWGameUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	// 手改过 ini 的值也要落回合法档位
	SanitizeXW();
}

void UXWGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	ApplyUIScale();
	ApplyLanguage();
}

void UXWGameUserSettings::SetXWDefaults()
{
	UIScale = DefaultUIScale;
	AutosaveIntervalTurns = DefaultAutosaveInterval;
	AutosaveKeepCount = DefaultAutosaveKeep;
	Language = LanguageOptions[0];
	bLLMEnabled = false;
}

void UXWGameUserSettings::SanitizeXW()
{
	SetUIScale(UIScale);
	SetAutosaveIntervalTurns(AutosaveIntervalTurns);
	AutosaveKeepCount = FMath::Clamp(AutosaveKeepCount, 1, 50);
	SetLanguage(Language);
}
