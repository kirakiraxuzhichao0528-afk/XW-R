// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWNoticeText.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const TCHAR* GetXWNoticeLevelName(EXWNoticeLevel Level)
{
	switch (Level)
	{
	case EXWNoticeLevel::Modal:  return TEXT("Modal");
	case EXWNoticeLevel::Toast:  return TEXT("Toast");
	case EXWNoticeLevel::Silent: return TEXT("Silent");
	default:                     return TEXT("?");
	}
}

namespace
{

/** ⭐ 本轮真正会去扫的触发点；⚠️ 其余的认得出但还没人调（加载时打 Log 提醒） */
const TCHAR* const KnownWhenPrefixes[] = { TEXT("Manual"), TEXT("Startup"), TEXT("TurnBegin"), TEXT("Chronicle.") };

bool ParseLevel(const FString& Text, EXWNoticeLevel& OutLevel)
{
	if (Text.Equals(TEXT("Modal"),  ESearchCase::IgnoreCase)) { OutLevel = EXWNoticeLevel::Modal;  return true; }
	if (Text.Equals(TEXT("Toast"),  ESearchCase::IgnoreCase)) { OutLevel = EXWNoticeLevel::Toast;  return true; }
	if (Text.Equals(TEXT("Silent"), ESearchCase::IgnoreCase)) { OutLevel = EXWNoticeLevel::Silent; return true; }
	return false;
}

bool IsKnownWhen(const FString& When)
{
	for (const TCHAR* Prefix : KnownWhenPrefixes)
	{
		const FString Text(Prefix);
		if (Text.EndsWith(TEXT(".")) ? When.StartsWith(Text) : When.Equals(Text))
		{
			return true;
		}
	}
	return false;
}

} // namespace


FXWNoticeText& FXWNoticeText::Get()
{
	static FXWNoticeText Instance;
	static bool bFirst = true;
	if (bFirst)
	{
		bFirst = false;
		Instance.Reload();
	}
	return Instance;
}

FString FXWNoticeText::GetFilePath()
{
	return FPaths::ProjectContentDir() / TEXT("XW") / TEXT("Text") / TEXT("Notices.json");
}

bool FXWNoticeText::ReadTextFile(const FString& Path, FString& OutText)
{
	// ⚠️⚠️ 为什么不直接用 `FFileHelper::LoadFileToString`：
	//
	//   ⭐ 这份文件是**给人手改的**，编辑器保存时带不带 BOM 由编辑器说了算。
	//   ⚠️ 而 `LoadFileToString` 对**没有 BOM** 的字节流怎么解码，各引擎版本不一样 ——
	//      ⚠️⚠️ 猜错的后果是整份中文变乱码，而且**不报错**，最难查的那一类。
	//   ⭐⭐ 所以这里自己认 BOM：UTF-16 交回引擎（它认得），其余一律按 UTF-8 解。
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		return false;
	}

	// UTF-16（Windows 记事本的「Unicode」）—— ⭐ 引擎自己认得这两个 BOM
	if (Bytes.Num() >= 2
		&& ((Bytes[0] == 0xFF && Bytes[1] == 0xFE) || (Bytes[0] == 0xFE && Bytes[1] == 0xFF)))
	{
		return FFileHelper::LoadFileToString(OutText, *Path);
	}

	// 其余按 UTF-8；⭐ 有 BOM 就跳过那三个字节
	const int32 Offset =
		(Bytes.Num() >= 3 && Bytes[0] == 0xEF && Bytes[1] == 0xBB && Bytes[2] == 0xBF) ? 3 : 0;

	const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + Offset), Bytes.Num() - Offset);
	OutText = FString::ConstructFromPtrSize(Converted.Get(), Converted.Length());
	return true;
}

bool FXWNoticeText::Reload()
{
	Defs.Reset();
	IdToIndex.Reset();
	Scripts.Reset();
	LoadError.Reset();

	const bool bOk = LoadFromFile();

	if (bOk)
	{
		UE_LOG(LogTemp, Log, TEXT("[XWNoticeText] 读入布告表：%d 条 · 剧本 %d 段（%s）"),
			Defs.Num(), Scripts.Num(), *GetFilePath());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[XWNoticeText] 布告表没读成：%s（%s）"), *LoadError, *GetFilePath());
	}
	return bOk;
}

bool FXWNoticeText::LoadFromFile()
{
	FString Text;
	if (!ReadTextFile(GetFilePath(), Text))
	{
		LoadError = TEXT("文件打不开");
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		LoadError = TEXT("不是合法 JSON");
		return false;
	}

	double VersionNumber = 0.0;
	Root->TryGetNumberField(TEXT("Version"), VersionNumber);
	const int32 Version = static_cast<int32>(VersionNumber);
	if (Version != FormatVersion)
	{
		LoadError = FString::Printf(TEXT("版本 %d ≠ %d，整份忽略"), Version, FormatVersion);
		return false;
	}

	// --- 布告条目 ---------------------------------------------------------
	const TArray<TSharedPtr<FJsonValue>>* Notices = nullptr;
	if (!Root->TryGetArrayField(TEXT("Notices"), Notices) || Notices == nullptr)
	{
		LoadError = TEXT("没有 Notices 数组");
		return false;
	}

	TArray<FString> Errors;

	for (int32 Index = 0; Index < Notices->Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!(*Notices)[Index]->TryGetObject(Object) || Object == nullptr)
		{
			Errors.Add(FString::Printf(TEXT("第 %d 条不是对象"), Index));
			continue;
		}

		FXWNoticeDef Def;

		if (!(*Object)->TryGetStringField(TEXT("Id"), Def.Id) || Def.Id.IsEmpty())
		{
			Errors.Add(FString::Printf(TEXT("第 %d 条没有 Id"), Index));
			continue;
		}
		if (IdToIndex.Contains(Def.Id))
		{
			// ⚠️ 重复 Id 直接丢掉后来的 —— ⭐ 不然 `Find` 取到哪一条取决于顺序，最难复现
			Errors.Add(FString::Printf(TEXT("Id 重复：%s"), *Def.Id));
			continue;
		}

		if (!(*Object)->TryGetStringField(TEXT("When"), Def.When) || Def.When.IsEmpty())
		{
			Def.When = TEXT("Manual");
		}
		else if (!IsKnownWhen(Def.When))
		{
			Errors.Add(FString::Printf(TEXT("%s 的触发点认不出：%s"), *Def.Id, *Def.When));
		}

		FString LevelText;
		if ((*Object)->TryGetStringField(TEXT("Level"), LevelText) && !ParseLevel(LevelText, Def.Level))
		{
			Errors.Add(FString::Printf(TEXT("%s 的 Level 认不出：%s（当 Modal 处理）"), *Def.Id, *LevelText));
		}

		bool bOnce = true;
		if ((*Object)->TryGetBoolField(TEXT("Once"), bOnce))
		{
			Def.bOnce = bOnce;
		}

		FString TitleText;
		(*Object)->TryGetStringField(TEXT("Title"), TitleText);
		Def.Title = FText::FromString(TitleText);

		FString BodyText;
		if (!(*Object)->TryGetStringField(TEXT("Body"), BodyText) || BodyText.IsEmpty())
		{
			Errors.Add(FString::Printf(TEXT("%s 没有正文"), *Def.Id));
		}
		Def.Body = FText::FromString(BodyText);

		IdToIndex.Add(Def.Id, Defs.Num());
		Defs.Add(MoveTemp(Def));
	}

	// --- 剧本（一串 Id）---------------------------------------------------
	const TSharedPtr<FJsonObject>* ScriptsObject = nullptr;
	if (Root->TryGetObjectField(TEXT("Scripts"), ScriptsObject) && ScriptsObject != nullptr)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ScriptsObject)->Values)
		{
			TArray<FString> Ids;
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			if (!Pair.Value->TryGetArray(Values) || Values == nullptr)
			{
				Errors.Add(FString::Printf(TEXT("剧本 %s 不是数组"), *Pair.Key));
				continue;
			}

			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				FString Id;
				if (!Value->TryGetString(Id) || Id.IsEmpty())
				{
					continue;
				}
				// ⚠️⚠️ 引用了不存在的 Id 必须**当场报**：
				//    ⭐ 否则表现是「那段话不弹」，⚠️ 而不弹的原因有十几种，查起来最费时间
				if (!IdToIndex.Contains(Id))
				{
					Errors.Add(FString::Printf(TEXT("剧本 %s 引用了不存在的 Id：%s"), *Pair.Key, *Id));
					continue;
				}
				Ids.Add(Id);
			}
			Scripts.Add(Pair.Key, MoveTemp(Ids));
		}
	}

	if (Errors.Num() > 0)
	{
		LoadError = FString::Join(Errors, TEXT("；"));
		// ⭐ 校验出错**不清空已读到的条目** —— ⚠️ 写错一条不该让整份布告消失
		return false;
	}
	return true;
}

const FXWNoticeDef* FXWNoticeText::Find(const FString& Id) const
{
	const int32* Index = IdToIndex.Find(Id);
	return Index ? &Defs[*Index] : nullptr;
}

void FXWNoticeText::FindByWhen(const FString& When, TArray<const FXWNoticeDef*>& Out) const
{
	Out.Reset();
	for (const FXWNoticeDef& Def : Defs)
	{
		if (Def.When.Equals(When, ESearchCase::IgnoreCase))
		{
			Out.Add(&Def);
		}
	}
}

const TArray<FString>& FXWNoticeText::GetScript(const FString& Name) const
{
	static const TArray<FString> Empty;
	const TArray<FString>* Found = Scripts.Find(Name);
	return Found ? *Found : Empty;
}

FText FXWNoticeText::Format(const FText& Template, const FXWNoticeArgs& Args)
{
	// ⚠️ 数字不要千分位 —— ⭐ 「第 1,234 回合」不是人话
	FNumberFormattingOptions Plain;
	Plain.SetUseGrouping(false);

	FFormatNamedArguments Named;
	Named.Add(TEXT("Subject"), FText::FromString(Args.Subject));
	Named.Add(TEXT("Other"),   FText::FromString(Args.Other));
	Named.Add(TEXT("Count"),   FText::AsNumber(Args.Count, &Plain));
	Named.Add(TEXT("Amount"),  FText::AsNumber(FMath::RoundToInt(Args.Amount), &Plain));
	Named.Add(TEXT("Turn"),    FText::AsNumber(Args.Turn, &Plain));

	return FText::Format(Template, Named);
}
