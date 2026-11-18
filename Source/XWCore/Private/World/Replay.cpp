// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Replay.h"

#include "Dom/JsonObject.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "World/Commands.h"
#include "World/XWWorld.h"

namespace XWReplay
{

namespace
{
	FString Serialize(const TSharedRef<FJsonObject>& O)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(O, Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> Parse(const FString& Text)
	{
		TSharedPtr<FJsonObject> O;
		const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, O) || !O.IsValid()) { return nullptr; }
		return O;
	}
}

FString SkipToJson(const FXWWorld& World, int32 Turn, const FRuleSkip& Skip)
{
	// 第 116 问甲：大模型不再挑决策，不再写 modelStories、picks（决策点上挑的）、stories（别国剧情的抉择）；`FRuleSkip` 现在是空的，skip 写成空对象
	TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Turn);
	Root->SetObjectField(TEXT("skip"), S);
	return Serialize(Root);
}

bool SkipFromJson(const FXWWorld& World, const FString& Line, int32& OutTurn, FRuleSkip& Out, FString& OutError)
{
	Out = FRuleSkip();
	const TSharedPtr<FJsonObject> Root = Parse(Line);
	const TSharedPtr<FJsonObject>* SkipObj = nullptr;
	if (!Root.IsValid() || !Root->TryGetNumberField(TEXT("turn"), OutTurn) || !Root->TryGetObjectField(TEXT("skip"), SkipObj))
	{
		OutError = TEXT("this line is not a replay log entry (needs turn and skip)");
		return false;
	}
	// 第 116 问甲：旧回放日志 skip 里的 modelStories、picks、stories 照常能读，读到了不理（大模型不再挑决策）
	return true;
}

FString NormalizeLogLine(const FString& Line)
{
	const TSharedPtr<FJsonObject> O = Parse(Line);
	if (!O.IsValid()) { return Line; }
	O->RemoveField(TEXT("Seq"));
	return Serialize(O.ToSharedRef());
}

bool ParseLogLine(const FString& Line, int32& OutTurn, FString& OutSource, FString& OutCommandJson)
{
	const TSharedPtr<FJsonObject> O = Parse(Line);
	const TSharedPtr<FJsonObject>* Command = nullptr;
	if (!O.IsValid() || !O->TryGetNumberField(TEXT("Turn"), OutTurn) || !O->TryGetStringField(TEXT("Source"), OutSource) || !O->TryGetObjectField(TEXT("Command"), Command)) { return false; }
	OutCommandJson = Serialize(Command->ToSharedRef());
	return true;
}

} // namespace XWReplay
