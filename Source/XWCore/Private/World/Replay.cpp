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

	/** 句柄存成 [下标, 代数] */
	template <typename THandle>
	TSharedPtr<FJsonValue> HandleJson(THandle H)
	{
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueNumber>(H.Index), MakeShared<FJsonValueNumber>(H.Generation) });
	}

	template <typename THandle>
	THandle HandleFrom(const TSharedPtr<FJsonValue>& V)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!V.IsValid() || !V->TryGetArray(A) || A->Num() != 2) { return THandle(); }
		return THandle((int32)(*A)[0]->AsNumber(), (int32)(*A)[1]->AsNumber());
	}

	template <typename THandle>
	THandle HandleField(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		return O->HasField(Key) ? HandleFrom<THandle>(O->TryGetField(Key)) : THandle();
	}

	template <typename THandle>
	TArray<TSharedPtr<FJsonValue>> HandlesJson(const TArray<THandle>& Hs)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (THandle H : Hs) { A.Add(HandleJson(H)); }
		return A;
	}

	TSharedRef<FJsonObject> JobJson(const FPersonJob& J)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("kind"), (int32)J.Kind);
		O->SetField(TEXT("home"), HandleJson(J.Home));
		O->SetNumberField(TEXT("tile"), J.TargetTile);
		O->SetField(TEXT("city"), HandleJson(J.TargetCity));
		O->SetStringField(TEXT("id"), J.Id.ToString());
		O->SetNumberField(TEXT("since"), J.SinceTurn);
		O->SetNumberField(TEXT("misses"), J.Misses);
		return O;
	}

	FPersonJob JobFrom(const TSharedPtr<FJsonObject>& O)
	{
		FPersonJob J;
		if (!O.IsValid()) { return J; }
		J.Kind = (EPersonJobKind)(int32)O->GetNumberField(TEXT("kind"));
		J.Home = HandleField<FCityHandle>(O, TEXT("home"));
		J.TargetTile = (int32)O->GetNumberField(TEXT("tile"));
		J.TargetCity = HandleField<FCityHandle>(O, TEXT("city"));
		const FString Id = O->GetStringField(TEXT("id"));
		J.Id = Id == TEXT("None") ? NAME_None : FName(*Id);
		J.SinceTurn = (int32)O->GetNumberField(TEXT("since"));
		J.Misses = (int32)O->GetNumberField(TEXT("misses"));
		return J;
	}

	FName NameFrom(const FString& S) { return S.IsEmpty() || S == TEXT("None") ? NAME_None : FName(*S); }
}

FString SkipToJson(const FXWWorld& World, int32 Turn, const FRuleSkip& Skip)
{
	TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
	S->SetArrayField(TEXT("kings"), HandlesJson(Skip.Kings.Array()));
	S->SetArrayField(TEXT("governors"), HandlesJson(Skip.Governors.Array()));
	S->SetArrayField(TEXT("people"), HandlesJson(Skip.People.Array()));
	S->SetArrayField(TEXT("reserved"), HandlesJson(Skip.Reserved.Array()));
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

	TArray<TSharedPtr<FJsonValue>> Answers;
	for (const TPair<FString, FModelAnswer>& A : Skip.Answers)   // 插入的先后
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("key"), A.Key);
		TArray<TSharedPtr<FJsonValue>> Commands;
		for (const FXWCommand& C : A.Value.Commands) { Commands.Add(MakeShared<FJsonValueString>(XWCommand::ToJson(World, C))); }
		O->SetArrayField(TEXT("commands"), Commands);
		O->SetStringField(TEXT("reason"), A.Value.Reason);
		O->SetStringField(TEXT("monologue"), A.Value.Monologue);
		if (!A.Value.Tactic.IsNone()) { O->SetStringField(TEXT("tactic"), A.Value.Tactic.ToString()); O->SetField(TEXT("focus"), HandleJson(A.Value.Focus)); }
		if (A.Value.bElite)
		{
			O->SetField(TEXT("elite"), HandleJson(A.Value.Elite));
			TSharedRef<FJsonObject> Choice = MakeShared<FJsonObject>();
			Choice->SetNumberField(TEXT("kind"), (int32)A.Value.EliteChoice.Kind);
			Choice->SetObjectField(TEXT("job"), JobJson(A.Value.EliteChoice.Job));
			Choice->SetStringField(TEXT("text"), A.Value.EliteChoice.Text);
			O->SetObjectField(TEXT("choice"), Choice);
		}
		if (A.Value.bStory)   // 剧情选的路线（A-3i）
		{
			TSharedRef<FJsonObject> Story = MakeShared<FJsonObject>();
			Story->SetStringField(TEXT("id"), A.Value.StoryId);
			TArray<TSharedPtr<FJsonValue>> Path;
			for (int32 P : A.Value.StoryPath) { Path.Add(MakeShared<FJsonValueNumber>(P)); }
			Story->SetArrayField(TEXT("path"), Path);
			O->SetObjectField(TEXT("story"), Story);
		}
		Answers.Add(MakeShared<FJsonValueObject>(O));
	}
	S->SetArrayField(TEXT("answers"), Answers);

	TArray<TSharedPtr<FJsonValue>> Intents;
	for (const FBattleIntent& I : Skip.BattleIntents)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetField(TEXT("civ"), HandleJson(I.Civ));
		O->SetArrayField(TEXT("members"), HandlesJson(I.Members));
		O->SetStringField(TEXT("tactic"), I.Tactic.ToString());
		O->SetField(TEXT("focus"), HandleJson(I.Focus));
		O->SetStringField(TEXT("reason"), I.Reason);
		Intents.Add(MakeShared<FJsonValueObject>(O));
	}
	S->SetArrayField(TEXT("intents"), Intents);

	TArray<TSharedPtr<FJsonValue>> Memory;
	for (const TPair<FPersonHandle, FModelMemory>& W : Skip.MemoryWrites)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetField(TEXT("person"), HandleJson(W.Key));
		O->SetNumberField(TEXT("turn"), W.Value.Turn);
		O->SetStringField(TEXT("did"), W.Value.Did);
		O->SetStringField(TEXT("reason"), W.Value.Reason);
		O->SetStringField(TEXT("monologue"), W.Value.Monologue);
		Memory.Add(MakeShared<FJsonValueObject>(O));
	}
	S->SetArrayField(TEXT("memory"), Memory);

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
	auto ReadSet = [&S](const TCHAR* Key, auto& Set)
	{
		using THandle = typename TDecay<decltype(*Set.CreateConstIterator())>::Type;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (S->TryGetArrayField(Key, A)) { for (const TSharedPtr<FJsonValue>& V : *A) { Set.Add(HandleFrom<THandle>(V)); } }
	};
	ReadSet(TEXT("kings"), Out.Kings);
	ReadSet(TEXT("governors"), Out.Governors);
	ReadSet(TEXT("people"), Out.People);
	ReadSet(TEXT("reserved"), Out.Reserved);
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

	const TArray<TSharedPtr<FJsonValue>>* Answers = nullptr;
	if (S->TryGetArrayField(TEXT("answers"), Answers))
	{
		for (const TSharedPtr<FJsonValue>& V : *Answers)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) { continue; }
			FModelAnswer A;
			const TArray<TSharedPtr<FJsonValue>>* Commands = nullptr;
			if (O->TryGetArrayField(TEXT("commands"), Commands))
			{
				for (const TSharedPtr<FJsonValue>& C : *Commands)
				{
					FXWCommand Command;
					FString Error;
					if (!XWCommand::FromJson(World, C->AsString(), Command, Error)) { OutError = TEXT("command cannot be read: ") + Error; return false; }
					A.Commands.Add(MoveTemp(Command));
				}
			}
			A.Reason = O->GetStringField(TEXT("reason"));
			A.Monologue = O->GetStringField(TEXT("monologue"));
			FString Tactic;
			if (O->TryGetStringField(TEXT("tactic"), Tactic)) { A.Tactic = NameFrom(Tactic); A.Focus = HandleField<FPersonHandle>(O, TEXT("focus")); }
			const TSharedPtr<FJsonObject>* Choice = nullptr;
			if (O->TryGetObjectField(TEXT("choice"), Choice))
			{
				A.bElite = true;
				A.Elite = HandleField<FPersonHandle>(O, TEXT("elite"));
				A.EliteChoice.Kind = (FEliteOption::EKind)(int32)(*Choice)->GetNumberField(TEXT("kind"));
				const TSharedPtr<FJsonObject>* Job = nullptr;
				if ((*Choice)->TryGetObjectField(TEXT("job"), Job)) { A.EliteChoice.Job = JobFrom(*Job); }
				A.EliteChoice.Text = (*Choice)->GetStringField(TEXT("text"));
			}
			const TSharedPtr<FJsonObject>* Story = nullptr;
			if (O->TryGetObjectField(TEXT("story"), Story))
			{
				A.bStory = true;
				A.StoryId = (*Story)->GetStringField(TEXT("id"));
				const TArray<TSharedPtr<FJsonValue>>* Path = nullptr;
				if ((*Story)->TryGetArrayField(TEXT("path"), Path)) { for (const TSharedPtr<FJsonValue>& P : *Path) { A.StoryPath.Add((int32)P->AsNumber()); } }
			}
			Out.Answers.Add(O->GetStringField(TEXT("key")), MoveTemp(A));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Intents = nullptr;
	if (S->TryGetArrayField(TEXT("intents"), Intents))
	{
		for (const TSharedPtr<FJsonValue>& V : *Intents)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) { continue; }
			FBattleIntent I;
			I.Civ = HandleField<FCivilizationHandle>(O, TEXT("civ"));
			const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
			if (O->TryGetArrayField(TEXT("members"), Members)) { for (const TSharedPtr<FJsonValue>& M : *Members) { I.Members.Add(HandleFrom<FPersonHandle>(M)); } }
			I.Tactic = NameFrom(O->GetStringField(TEXT("tactic")));
			I.Focus = HandleField<FPersonHandle>(O, TEXT("focus"));
			I.Reason = O->GetStringField(TEXT("reason"));
			Out.BattleIntents.Add(MoveTemp(I));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Memory = nullptr;
	if (S->TryGetArrayField(TEXT("memory"), Memory))
	{
		for (const TSharedPtr<FJsonValue>& V : *Memory)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) { continue; }
			FModelMemory M;
			M.Turn = (int32)O->GetNumberField(TEXT("turn"));
			M.Did = O->GetStringField(TEXT("did"));
			M.Reason = O->GetStringField(TEXT("reason"));
			M.Monologue = O->GetStringField(TEXT("monologue"));
			Out.MemoryWrites.Add(TPair<FPersonHandle, FModelMemory>(HandleField<FPersonHandle>(O, TEXT("person")), MoveTemp(M)));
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
