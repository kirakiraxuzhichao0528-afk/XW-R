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
	TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
	if (Skip.bModelStories) { S->SetBoolField(TEXT("modelStories"), true); }   // A-3i：这回合新发生的剧情等大模型选
	if (Skip.Picks.Num() > 0)   // 大模型在决策点上挑的（L8b-2）：键 → 候选键按先后
	{
		const TSharedRef<FJsonObject> Picks = MakeShared<FJsonObject>();
		TArray<FString> Keys;
		Skip.Picks.GetKeys(Keys);
		Keys.Sort();
		for (const FString& K : Keys)
		{
			TArray<TSharedPtr<FJsonValue>> Arr;
			for (const FString& V : Skip.Picks[K]) { Arr.Add(MakeShared<FJsonValueString>(V)); }
			Picks->SetArrayField(K, Arr);
		}
		S->SetObjectField(TEXT("picks"), Picks);
	}

	if (Skip.StoryPicks.Num() > 0)   // 别国剧情的抉择（2026-10-29 并进决策框架）：剧情 Id → 路线、理由
	{
		const TSharedRef<FJsonObject> Stories = MakeShared<FJsonObject>();
		for (const TPair<FString, FRuleSkip::FStoryPick>& P : Skip.StoryPicks)   // 插入的先后
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			TArray<TSharedPtr<FJsonValue>> Path;
			for (int32 Step : P.Value.Path) { Path.Add(MakeShared<FJsonValueNumber>(Step)); }
			O->SetArrayField(TEXT("path"), Path);
			O->SetStringField(TEXT("reason"), P.Value.Reason);
			Stories->SetObjectField(P.Key, O);
		}
		S->SetObjectField(TEXT("stories"), Stories);
	}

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
	const TSharedPtr<FJsonObject>& S = *SkipObj;
	S->TryGetBoolField(TEXT("modelStories"), Out.bModelStories);
	const TSharedPtr<FJsonObject>* Picks = nullptr;
	if (S->TryGetObjectField(TEXT("picks"), Picks))   // 大模型在决策点上挑的（L8b-2）
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Picks)->Values)
		{
			TArray<FString>& List = Out.Picks.Add(P.Key);
			for (const TSharedPtr<FJsonValue>& V : P.Value->AsArray()) { List.Add(V->AsString()); }
		}
	}

	const TSharedPtr<FJsonObject>* Stories = nullptr;
	if (S->TryGetObjectField(TEXT("stories"), Stories))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*Stories)->Values)
		{
			const TSharedPtr<FJsonObject> O = P.Value->AsObject();
			if (!O.IsValid()) { continue; }
			FRuleSkip::FStoryPick& Pick = Out.StoryPicks.Add(P.Key);
			const TArray<TSharedPtr<FJsonValue>>* Path = nullptr;
			if (O->TryGetArrayField(TEXT("path"), Path)) { for (const TSharedPtr<FJsonValue>& V : *Path) { Pick.Path.Add((int32)V->AsNumber()); } }
			O->TryGetStringField(TEXT("reason"), Pick.Reason);
		}
	}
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
