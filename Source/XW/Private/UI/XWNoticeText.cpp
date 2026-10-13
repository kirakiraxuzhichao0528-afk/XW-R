// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWNoticeText.h"

#include "Story/StoryTable.h"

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

FXWNoticeText& FXWNoticeText::Get()
{
	static FXWNoticeText Instance;
	if (Instance.BuiltGeneration != XWStory::GetGeneration())
	{
		Instance.Reload();
	}
	return Instance;
}

FString FXWNoticeText::GetFilePath()
{
	return XWStory::GetStoryDir();
}

bool FXWNoticeText::Reload()
{
	Defs.Reset();
	IdToIndex.Reset();
	BuiltGeneration = XWStory::GetGeneration();
	for (const FStoryDef& Story : XWStory::GetStories())
	{
		if (Story.Kind != EStoryKind::Notice || Story.Pages.Num() == 0) { continue; }   // 校验已保证布告只有一页
		FXWNoticeDef Def;
		Def.Id = Story.Id;
		Def.When = Story.Trigger;
		Def.Level = Story.Level == TEXT("Line") ? EXWNoticeLevel::Toast : Story.Level == TEXT("LogOnly") ? EXWNoticeLevel::Silent : EXWNoticeLevel::Modal;
		Def.bOnce = Story.Once == EStoryOnce::PerGame;
		Def.Title = FText::FromString(Story.Title);
		Def.Body = FText::FromString(Story.Pages[0].Text);
		IdToIndex.Add(Def.Id, Defs.Num());
		Defs.Add(MoveTemp(Def));
	}
	UE_LOG(LogTemp, Log, TEXT("[XWNoticeText] %d notices (story table generation %d)"), Defs.Num(), BuiltGeneration);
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
		if (Def.When == When) { Out.Add(&Def); }
	}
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
