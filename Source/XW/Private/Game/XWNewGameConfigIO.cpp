// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWNewGameConfigIO.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "Game/XWSessionSubsystem.h"
#include "MapGen/MapGenParamTable.h"
#include "Game/XWGameLog.h"

namespace
{
	struct FConfigSectionHooks { FXWConfigSectionRegistrar::FWrite Write; FXWConfigSectionRegistrar::FRead Read; };
	TArray<FConfigSectionHooks>& ConfigSections() { static TArray<FConfigSectionHooks> List; return List; }
}

FXWConfigSectionRegistrar::FXWConfigSectionRegistrar(FWrite Write, FRead Read)
{
	ConfigSections().Add({ Write, Read });
}

FString XWNewGameConfigIO::GetFilePath()
{
	return FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("LastNewGame.json");
}

TSharedRef<FJsonObject> XWNewGameConfigIO::ToJson(const FXWNewGameConfig& Config)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();

	TSharedRef<FJsonObject> MapGen = MakeShared<FJsonObject>();
	for (const FMapGenParamGroup& Group : XWMapGenParams::GetGroups())
	{
		for (const FMapGenParamEntry& Entry : Group.Entries)
		{
			MapGen->SetNumberField(Entry.Key.ToString(), Entry.Get(Config.MapGen));
		}
	}
	Root->SetObjectField(TEXT("MapGen"), MapGen);

	for (const FConfigSectionHooks& Section : ConfigSections()) { Section.Write(Config, Root.Get()); }   // 外观、美术参数（表现层登记）
	return Root;
}

void XWNewGameConfigIO::FromJson(const FJsonObject& Root, FXWNewGameConfig& InOutConfig)
{
	const TSharedPtr<FJsonObject>* MapGen = nullptr;
	if (Root.TryGetObjectField(TEXT("MapGen"), MapGen) && MapGen)
	{
		for (const FMapGenParamGroup& Group : XWMapGenParams::GetGroups())
		{
			for (const FMapGenParamEntry& Entry : Group.Entries)
			{
				double Value = 0.0;
				if ((*MapGen)->TryGetNumberField(Entry.Key.ToString(), Value))
				{
					Entry.Set(InOutConfig.MapGen, FMath::Clamp(static_cast<float>(Value), Entry.Min, Entry.Max));
				}
			}
		}
	}

	for (const FConfigSectionHooks& Section : ConfigSections()) { Section.Read(Root, InOutConfig); }   // 外观、美术参数（表现层登记）
}

bool XWNewGameConfigIO::Save(const FXWNewGameConfig& Config)
{
	TSharedRef<FJsonObject> Root = ToJson(Config);
	Root->SetNumberField(TEXT("Version"), FormatVersion);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		return false;
	}

	const bool bOk = FFileHelper::SaveStringToFile(Text, *GetFilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogXW, Log, TEXT("[XW.ConfigIO] Saved last new-game settings: %s (%s)"), *GetFilePath(), bOk ? TEXT("ok") : TEXT("failed"));
	return bOk;
}

bool XWNewGameConfigIO::Load(FXWNewGameConfig& InOutConfig)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *GetFilePath()))
	{
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.ConfigIO] Last new-game settings unreadable (invalid JSON); using defaults"));
		return false;
	}

	int32 Version = 0;
	if (!Root->TryGetNumberField(TEXT("Version"), Version) || Version != FormatVersion)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.ConfigIO] Last new-game settings version %d != %d; ignored, using defaults"), Version, FormatVersion);
		return false;
	}

	// 从当前配置（默认值）起步：文件里缺的项保持默认
	FXWNewGameConfig Loaded = InOutConfig;
	FromJson(*Root, Loaded);
	InOutConfig = Loaded;

	UE_LOG(LogXW, Log, TEXT("[XW.ConfigIO] Loaded last new-game settings: %s"), *GetFilePath());
	return true;
}
