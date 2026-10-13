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
#include "Render/XWRenderParamTable.h"

FString XWNewGameConfigIO::GetFilePath()
{
	return FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("LastNewGame.json");
}

TSharedRef<FJsonObject> XWNewGameConfigIO::ToJson(const FXWNewGameConfig& Config)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("Look"), XWLooks::GetInfo(Config.Look).LevelName);

	TSharedRef<FJsonObject> MapGen = MakeShared<FJsonObject>();
	for (const FMapGenParamGroup& Group : XWMapGenParams::GetGroups())
	{
		for (const FMapGenParamEntry& Entry : Group.Entries)
		{
			MapGen->SetNumberField(Entry.Key.ToString(), Entry.Get(Config.MapGen));
		}
	}
	Root->SetObjectField(TEXT("MapGen"), MapGen);

	TSharedRef<FJsonObject> Render = MakeShared<FJsonObject>();
	for (const FXWRenderParamGroup& Group : XWRenderParams::GetGroups())
	{
		for (const FXWRenderParamEntry& Entry : Group.Entries)
		{
			Render->SetNumberField(Entry.Key.ToString(), Entry.Get(Config.Render));
		}
	}
	Root->SetObjectField(TEXT("Render"), Render);
	return Root;
}

void XWNewGameConfigIO::FromJson(const FJsonObject& Root, FXWNewGameConfig& InOutConfig)
{
	FString LookName;
	if (Root.TryGetStringField(TEXT("Look"), LookName))
	{
		EXWLook Look = XWLooks::Default;
		if (XWLooks::FindByLevelName(LookName, Look))
		{
			InOutConfig.Look = Look;
		}
	}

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
					Entry.Set(InOutConfig.MapGen, FMath::Clamp((float)Value, Entry.Min, Entry.Max));
				}
			}
		}
	}

	const TSharedPtr<FJsonObject>* Render = nullptr;
	if (Root.TryGetObjectField(TEXT("Render"), Render) && Render)
	{
		for (const FXWRenderParamGroup& Group : XWRenderParams::GetGroups())
		{
			for (const FXWRenderParamEntry& Entry : Group.Entries)
			{
				double Value = 0.0;
				if ((*Render)->TryGetNumberField(Entry.Key.ToString(), Value))
				{
					Entry.Set(InOutConfig.Render, FMath::Clamp((float)Value, Entry.Min, Entry.Max));
				}
			}
		}
	}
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
	UE_LOG(LogTemp, Log, TEXT("[XWConfigIO] Saved last new-game settings: %s (%s)"), *GetFilePath(), bOk ? TEXT("ok") : TEXT("failed"));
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
		UE_LOG(LogTemp, Warning, TEXT("[XWConfigIO] Last new-game settings unreadable (invalid JSON); using defaults"));
		return false;
	}

	int32 Version = 0;
	if (!Root->TryGetNumberField(TEXT("Version"), Version) || Version != FormatVersion)
	{
		UE_LOG(LogTemp, Warning, TEXT("[XWConfigIO] Last new-game settings version %d != %d; ignored, using defaults"), Version, FormatVersion);
		return false;
	}

	// ⭐ 从当前配置（默认值）起步：文件里缺的项保持默认
	FXWNewGameConfig Loaded = InOutConfig;
	FromJson(*Root, Loaded);
	InOutConfig = Loaded;

	UE_LOG(LogTemp, Log, TEXT("[XWConfigIO] Loaded last new-game settings: %s"), *GetFilePath());
	return true;
}
