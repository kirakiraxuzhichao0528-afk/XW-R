// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWSaveFile.h"

#include "World/Era.h"

#include "Dom/JsonObject.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#include "Game/XWNewGameConfigIO.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Game/XWGameLog.h"

namespace
{
	struct FSaveSectionHooks { FXWSaveSectionRegistrar::FWrite Write; FXWSaveSectionRegistrar::FRead Read; };
	TArray<FSaveSectionHooks>& SaveSections() { static TArray<FSaveSectionHooks> List; return List; }
	TArray<FXWSaveWorldInfoRegistrar::FFill>& WorldInfoFills() { static TArray<FXWSaveWorldInfoRegistrar::FFill> List; return List; }

	int32 CountCivilizations(const FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		return Civs.Num();
	}

	FString BuildSummaryJson(const FXWWorld& World, const FXWNewGameConfig& Config, const FString& Name,
		const TArray<FString>& ShownNotices, const FString& CommandLog, int32 CommandLogLines, const FXWStoryProgress& Story)
	{
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		if (!Name.IsEmpty())
		{
			Root->SetStringField(TEXT("Name"), Name.Left(XWSaveFile::MaxNameLength));
		}
		FXWSaveSummary WorldInfo;   // 年份、在不在临世里：上层登记的填法填（C3 第 23 步：只给存档列表看）
		for (const FXWSaveWorldInfoRegistrar::FFill Fill : WorldInfoFills()) { Fill(World, WorldInfo); }
		Root->SetNumberField(TEXT("Turn"), World.GetCurrentTurn());
		Root->SetNumberField(TEXT("Year"), WorldInfo.Year);
		Root->SetStringField(TEXT("Era"), GetEraId(XWEra::GetEra(World)));
		Root->SetBoolField(TEXT("InCourt"), WorldInfo.bInCourt);
		Root->SetNumberField(TEXT("Civilizations"), CountCivilizations(World));
		Root->SetStringField(TEXT("SavedAt"), FDateTime::Now().ToIso8601());

		const UGeneralProjectSettings* Project = GetDefault<UGeneralProjectSettings>();
		Root->SetStringField(TEXT("GameVersion"), Project ? Project->ProjectVersion : FString());

		Root->SetObjectField(TEXT("Config"), XWNewGameConfigIO::ToJson(Config));

		// 表现层登记的（弹过的布告 NB.2 等；不回头调表现层）
		{
			FXWSaveSummary Content;
			Content.ShownNotices = ShownNotices;
			for (const FSaveSectionHooks& Section : SaveSections()) { Section.Write(Content, Root.Get()); }
		}

		if (!CommandLog.IsEmpty())   // 重放（AI g7）：存档时的指令日志与行数；空的话不写
		{
			Root->SetStringField(TEXT("CommandLog"), CommandLog);
			Root->SetNumberField(TEXT("CommandLogLines"), CommandLogLines);
		}

		// 剧情的表现层进度（玩家介入 A-3d）
		Root->SetBoolField(TEXT("Tutorial"), Story.bTutorial);
		if (Story.Seen.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> Seen;
			for (const FString& Id : Story.Seen) { Seen.Add(MakeShared<FJsonValueString>(Id)); }
			Root->SetArrayField(TEXT("StorySeen"), Seen);
		}

		FString Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		return Text;
	}

	bool ParseSummaryJson(const FString& Text, FXWSaveSummary& Out)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			return false;
		}

		Root->TryGetStringField(TEXT("Name"), Out.Name);
		Root->TryGetNumberField(TEXT("Turn"), Out.Turn);
		Root->TryGetNumberField(TEXT("Civilizations"), Out.CivilizationCount);
		Root->TryGetStringField(TEXT("GameVersion"), Out.GameVersion);

		FString SavedAt;
		if (Root->TryGetStringField(TEXT("SavedAt"), SavedAt))
		{
			FDateTime::ParseIso8601(*SavedAt, Out.SavedAt);
		}

		for (const FSaveSectionHooks& Section : SaveSections()) { Section.Read(*Root, Out); }   // 表现层登记的（布告日志等）
		Root->TryGetStringField(TEXT("CommandLog"), Out.CommandLog);
		Root->TryGetNumberField(TEXT("CommandLogLines"), Out.CommandLogLines);
		Out.Story = FXWStoryProgress();   // 旧存档缺字段：指引开、什么都没播过
		Root->TryGetBoolField(TEXT("Tutorial"), Out.Story.bTutorial);
		Root->TryGetStringArrayField(TEXT("StorySeen"), Out.Story.Seen);
		Root->TryGetNumberField(TEXT("Year"), Out.Year);
		Root->TryGetStringField(TEXT("Era"), Out.Era);
		Root->TryGetBoolField(TEXT("InCourt"), Out.bInCourt);

		Out.Config = FXWNewGameConfig();
		const TSharedPtr<FJsonObject>* Config = nullptr;
		if (Root->TryGetObjectField(TEXT("Config"), Config) && Config)
		{
			XWNewGameConfigIO::FromJson(**Config, Out.Config);
		}
		return true;
	}

	/**
	 * 读文件头 + 摘要，并偷看世界状态开头的版本号与规则指纹。
	 * @return 摘要读出来了；能不能读档看 OutSummary.Compat。Reader 停在世界数据的起点
	 */
	bool ReadHeader(FArchive& Reader, const FString& Path, FXWSaveSummary& OutSummary)
	{
		OutSummary.Path = Path;
		OutSummary.SlotName = FPaths::GetBaseFilename(Path);
		OutSummary.Compat = EXWSaveCompat::Corrupt;

		uint32 FileMagic = 0;
		int32 Version = 0;
		Reader << FileMagic << Version;

		if (Reader.IsError() || FileMagic != XWSaveFile::Magic)
		{
			UE_LOG(LogXW, Warning, TEXT("[XW.Save] Not a save of this game: %s"), *Path);
			return false;
		}
		if (Version != XWSaveFile::FileVersion)
		{
			// ⚠️ 版本不同，后面的布局就不可信，摘要也不读
			UE_LOG(LogXW, Warning, TEXT("[XW.Save] Save file version %d != %d: %s"), Version, XWSaveFile::FileVersion, *Path);
			OutSummary.Compat = EXWSaveCompat::FileVersion;
			return false;
		}

		FString SummaryText;
		Reader << SummaryText;
		if (Reader.IsError() || !ParseSummaryJson(SummaryText, OutSummary))
		{
			UE_LOG(LogXW, Warning, TEXT("[XW.Save] Save summary corrupted: %s"), *Path);
			return false;
		}

		// ⭐ 偷看世界状态的头（FXWWorld::SerializeState 先写版本号、再写规则指纹），看完退回原位
		const int64 WorldStart = Reader.Tell();
		int32 StateVersion = 0;
		uint32 Fingerprint = 0;
		Reader << StateVersion << Fingerprint;
		const bool bHeaderOk = !Reader.IsError();
		Reader.Seek(WorldStart);

		if (!bHeaderOk)
		{
			OutSummary.Compat = EXWSaveCompat::Corrupt;
		}
		else if (StateVersion != FXWWorld::SaveStateVersion)
		{
			OutSummary.Compat = EXWSaveCompat::StateVersion;
		}
		else if (Fingerprint != FXWWorld::GetRuleParamsFingerprint())
		{
			OutSummary.Compat = EXWSaveCompat::RuleParams;
		}
		else
		{
			OutSummary.Compat = EXWSaveCompat::Ok;
		}
		return true;
	}
}

FXWSaveSectionRegistrar::FXWSaveSectionRegistrar(FWrite Write, FRead Read)
{
	SaveSections().Add({ Write, Read });
}

FXWSaveWorldInfoRegistrar::FXWSaveWorldInfoRegistrar(FFill Fill)
{
	WorldInfoFills().Add(Fill);
}

FString XWSaveFile::GetSaveDirectory()
{
	return FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("Saves");
}

FString XWSaveFile::GetSlotPath(const FString& SlotName)
{
	return GetSaveDirectory() / (SlotName + TEXT(".xwsave"));
}

FString XWSaveFile::GetAutosaveSlotName(int32 Turn)
{
	return FString::Printf(TEXT("%s%04d"), AutosavePrefix, Turn);
}

FString XWSaveFile::MakeManualSlotName()
{
	// 秒级时间戳；同一秒连存两次时加序号，不覆盖
	const FString Base = ManualPrefix + FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	FString Slot = Base;
	for (int32 i = 2; IFileManager::Get().FileExists(*GetSlotPath(Slot)); ++i)
	{
		Slot = FString::Printf(TEXT("%s_%d"), *Base, i);
	}
	return Slot;
}

bool XWSaveFile::Save(const FString& Path, FXWWorld& World, const FXWNewGameConfig& Config,
	const FString& Name, const TArray<FString>& ShownNotices, const FString& CommandLog, int32 CommandLogLines, const FXWStoryProgress& Story)
{
	const double T0 = FPlatformTime::Seconds();

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);

	uint32 FileMagic = Magic;
	int32 Version = FileVersion;
	FString SummaryText = BuildSummaryJson(World, Config, Name, ShownNotices, CommandLog, CommandLogLines, Story);
	Writer << FileMagic << Version << SummaryText;

	if (!World.SerializeState(Writer))
	{
		UE_LOG(LogXW, Error, TEXT("[XW.Save] Failed to write world state"));
		return false;
	}

	const bool bOk = FFileHelper::SaveArrayToFile(Bytes, *Path);
	UE_LOG(LogXW, Log, TEXT("[XW.Save] Save %s: turn %d, %d bytes, %.0f ms (%s)"),
		*Path, World.GetCurrentTurn(), Bytes.Num(), (FPlatformTime::Seconds() - T0) * 1000.0, bOk ? TEXT("ok") : TEXT("failed"));
	return bOk;
}

bool XWSaveFile::Load(const FString& Path, FXWWorld& OutWorld, FXWSaveSummary& OutSummary)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Save] Save not found: %s"), *Path);
		return false;
	}
	return LoadFromBytes(Bytes, Path, OutWorld, OutSummary);
}

bool XWSaveFile::LoadFromBytes(const TArray<uint8>& Bytes, const FString& What, FXWWorld& OutWorld, FXWSaveSummary& OutSummary)
{
	const double T0 = FPlatformTime::Seconds();

	FMemoryReader Reader(Bytes);
	if (!ReadHeader(Reader, What, OutSummary) || !OutSummary.IsLoadable())
	{
		UE_LOG(LogXW, Error, TEXT("[XW.Save] Load refused (%s): %s"), *GetCompatText(OutSummary.Compat).ToString(), *What);
		return false;
	}

	if (!OutWorld.SerializeState(Reader))
	{
		UE_LOG(LogXW, Error, TEXT("[XW.Save] Failed to read world state: %s"), *What);
		return false;
	}

	UE_LOG(LogXW, Log, TEXT("[XW.Save] Loaded %s: turn %d, %.0f ms"),
		*What, OutWorld.GetCurrentTurn(), (FPlatformTime::Seconds() - T0) * 1000.0);
	return true;
}

bool XWSaveFile::ReadSummary(const FString& Path, FXWSaveSummary& OutSummary)
{
	// ⚠️ 只读文件头：摘要在世界数据之前，打开归档读到摘要就停
	TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
	if (!Reader)
	{
		return false;
	}
	return ReadHeader(*Reader, Path, OutSummary);
}

void XWSaveFile::ListSaves(TArray<FXWSaveSummary>& OutSaves, const FString& SlotPrefix)
{
	OutSaves.Reset();

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetSaveDirectory() / (SlotPrefix + TEXT("*.xwsave"))), true, false);

	for (const FString& File : Files)
	{
		const FString Path = GetSaveDirectory() / File;
		FXWSaveSummary Summary;
		if (!ReadSummary(Path, Summary))
		{
			// 读不出摘要也列出来（可以删），时间用文件修改时间
			Summary.Path = Path;
			Summary.SlotName = FPaths::GetBaseFilename(Path);
			Summary.SavedAt = IFileManager::Get().GetTimeStamp(*Path);
		}
		OutSaves.Add(MoveTemp(Summary));
	}

	OutSaves.Sort([](const FXWSaveSummary& A, const FXWSaveSummary& B) { return A.SavedAt > B.SavedAt; });
}

bool XWSaveFile::FindLatestLoadable(FXWSaveSummary& OutSummary)
{
	TArray<FXWSaveSummary> Saves;
	ListSaves(Saves);
	for (FXWSaveSummary& Summary : Saves)
	{
		if (Summary.IsLoadable())
		{
			OutSummary = MoveTemp(Summary);
			return true;
		}
	}
	return false;
}

bool XWSaveFile::DeleteSave(const FString& Path)
{
	const bool bOk = IFileManager::Get().Delete(*Path, false, true, true);
	UE_LOG(LogXW, Log, TEXT("[XW.Save] Delete save %s (%s)"), *Path, bOk ? TEXT("ok") : TEXT("failed"));
	return bOk;
}

void XWSaveFile::PruneAutosaves(int32 KeepCount)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetSaveDirectory() / (FString(AutosavePrefix) + TEXT("*.xwsave"))), true, false);

	TArray<TPair<FDateTime, FString>> Stamped;
	for (const FString& File : Files)
	{
		const FString Path = GetSaveDirectory() / File;
		Stamped.Emplace(IFileManager::Get().GetTimeStamp(*Path), Path);
	}
	Stamped.Sort([](const TPair<FDateTime, FString>& A, const TPair<FDateTime, FString>& B) { return A.Key > B.Key; });

	for (int32 i = FMath::Max(KeepCount, 1); i < Stamped.Num(); ++i)
	{
		DeleteSave(Stamped[i].Value);
	}
}


FText XWSaveFile::GetDisplayName(const FXWSaveSummary& Summary)
{
	if (!Summary.Name.IsEmpty())
	{
		return FText::FromString(Summary.Name);
	}
	if (Summary.SlotName == QuickSlot)
	{
		return XWText::Get(TEXT("SaveFile.Quick"));
	}
	if (Summary.SlotName.StartsWith(AutosavePrefix))
	{
		return XWText::Get(TEXT("SaveFile.Auto"));
	}
	return FText::FromString(Summary.SlotName);
}

FText XWSaveFile::GetCompatText(EXWSaveCompat Compat)
{
	switch (Compat)
	{
	case EXWSaveCompat::Ok:           return FText::GetEmpty();
	case EXWSaveCompat::FileVersion:  return XWText::Get(TEXT("SaveFile.FileVersion"));
	case EXWSaveCompat::StateVersion: return XWText::Get(TEXT("SaveFile.StateVersion"));
	case EXWSaveCompat::RuleParams:   return XWText::Get(TEXT("SaveFile.RuleParams"));
	default:                          return XWText::Get(TEXT("SaveFile.Corrupt"));
	}
}

