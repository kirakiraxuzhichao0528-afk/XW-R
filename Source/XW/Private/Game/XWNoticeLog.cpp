// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWNoticeLog.h"
#include "Game/XWSaveFile.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

#include "UI/XWNoticeText.h"

namespace XWNoticeLog
{

FXWNoticeArgs ToArgs(const FXWNoticeRecord& Record)
{
	FXWNoticeArgs Args;
	Args.Subject = Record.Subject;
	Args.Other   = Record.Other;
	Args.Amount  = Record.Amount;
	Args.Count   = Record.Count;
	Args.Turn    = Record.Turn;
	return Args;
}

void ToJson(const TArray<FXWNoticeRecord>& Log, FJsonObject& OutRoot)
{
	// ⚠️ 空日志不写字段 —— ⭐ 与旧存档（根本没有这个字段）表现一致
	if (Log.Num() == 0)
	{
		return;
	}

	TArray<TSharedPtr<FJsonValue>> Values;
	Values.Reserve(Log.Num());

	for (const FXWNoticeRecord& Record : Log)
	{
		const TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetNumberField(TEXT("Turn"), Record.Turn);
		Item->SetStringField(TEXT("Id"), Record.NoticeId);

		// ⭐ 空的不写 —— ⚠️ 绝大多数布告没有参数，全写出来是几倍的体积
		if (!Record.Subject.IsEmpty()) { Item->SetStringField(TEXT("Subject"), Record.Subject); }
		if (!Record.Other.IsEmpty())   { Item->SetStringField(TEXT("Other"),   Record.Other); }
		if (Record.Amount != 0.0f)     { Item->SetNumberField(TEXT("Amount"),  Record.Amount); }
		if (Record.Count != 0)         { Item->SetNumberField(TEXT("Count"),   Record.Count); }

		Values.Add(MakeShared<FJsonValueObject>(Item));
	}

	OutRoot.SetArrayField(TEXT("NoticeLog"), Values);
}

void FromJson(const FJsonObject& Root, TArray<FXWNoticeRecord>& OutLog)
{
	OutLog.Reset();

	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (!Root.TryGetArrayField(TEXT("NoticeLog"), Values) || Values == nullptr)
	{
		// ⭐ 旧存档没有这个字段 —— ⚠️ 空日志，不是错误
		return;
	}

	OutLog.Reserve(Values->Num());

	for (const TSharedPtr<FJsonValue>& Value : *Values)
	{
		const TSharedPtr<FJsonObject>* Item = nullptr;
		if (!Value->TryGetObject(Item) || Item == nullptr)
		{
			continue;
		}

		FXWNoticeRecord Record;
		if (!(*Item)->TryGetStringField(TEXT("Id"), Record.NoticeId) || Record.NoticeId.IsEmpty())
		{
			// ⚠️ 没有 Id 的条目留着也没用 —— ⭐ 它连句子都拼不出来
			continue;
		}

		double Number = 0.0;
		if ((*Item)->TryGetNumberField(TEXT("Turn"), Number))   { Record.Turn   = static_cast<int32>(Number); }
		if ((*Item)->TryGetNumberField(TEXT("Amount"), Number)) { Record.Amount = static_cast<float>(Number); }
		if ((*Item)->TryGetNumberField(TEXT("Count"), Number))  { Record.Count  = static_cast<int32>(Number); }

		(*Item)->TryGetStringField(TEXT("Subject"), Record.Subject);
		(*Item)->TryGetStringField(TEXT("Other"), Record.Other);

		OutLog.Add(MoveTemp(Record));
	}
}

} // namespace XWNoticeLog

// 布告日志随存档存（存档不回头调布告日志，由这里登记读写）
namespace
{
	void WriteNoticeSection(const FXWSaveSummary& Content, FJsonObject& Root) { XWNoticeLog::ToJson(Content.NoticeLog, Root); }
	void ReadNoticeSection(const FJsonObject& Root, FXWSaveSummary& Out) { XWNoticeLog::FromJson(Root, Out.NoticeLog); }

	FXWSaveSectionRegistrar GNoticeSection(&WriteNoticeSection, &ReadNoticeSection);
}
