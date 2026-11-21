// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWNoticeLog.h"
#include "Game/XWSaveFile.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"


namespace XWNoticeLog
{

void ToJson(const TArray<FString>& Shown, FJsonObject& OutRoot)
{
	if (Shown.Num() == 0) { return; }   // 空的不写字段：与旧存档一样
	TArray<TSharedPtr<FJsonValue>> Values;
	Values.Reserve(Shown.Num());
	for (const FString& Id : Shown) { Values.Add(MakeShared<FJsonValueString>(Id)); }
	OutRoot.SetArrayField(TEXT("ShownNotices"), Values);
}

void FromJson(const FJsonObject& Root, TArray<FString>& OutShown)
{
	OutShown.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Root.TryGetArrayField(TEXT("ShownNotices"), Values) && Values != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString Id;
			if (Value.IsValid() && Value->TryGetString(Id) && !Id.IsEmpty()) { OutShown.AddUnique(Id); }
		}
		return;
	}
	// 更早的存档：整条记的布告日志，只取 Id
	if (Root.TryGetArrayField(TEXT("NoticeLog"), Values) && Values != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			FString Id;
			if (Value.IsValid() && Value->TryGetObject(Item) && Item != nullptr && (*Item)->TryGetStringField(TEXT("Id"), Id) && !Id.IsEmpty()) { OutShown.AddUnique(Id); }
		}
	}
}

} // namespace XWNoticeLog

// 弹过的布告随存档存（存档不回头调这里，由这里登记读写）
namespace
{
	void WriteNoticeSection(const FXWSaveSummary& Content, FJsonObject& Root) { XWNoticeLog::ToJson(Content.ShownNotices, Root); }
	void ReadNoticeSection(const FJsonObject& Root, FXWSaveSummary& Out) { XWNoticeLog::FromJson(Root, Out.ShownNotices); }

	FXWSaveSectionRegistrar GNoticeSection(&WriteNoticeSection, &ReadNoticeSection);
}
