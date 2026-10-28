// Copyright Epic Games, Inc. All Rights Reserved.

// 对话与说服（第一版落地 L8b-5；规则见 Dialogue.h）

#include "World/Dialogue.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "World/AIUtility.h"
#include "World/Authority.h"
#include "World/Commands.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Network.h"
#include "World/XWWorld.h"

namespace
{
	/** 一种意图（`DialogueIntents.csv`）：看哪一项倾向（Sign 正 = 越高越肯），三档各写进关系网络什么 */
	struct FIntentDef
	{
		FName Id;
		ETendency Tendency = ETendency::Deference;
		float Sign = 1.0f;
		TArray<TPair<FName, float>> Effects[3];
	};

	TArray<FIntentDef>& Intents() { static TArray<FIntentDef> A; return A; }
	bool& Loaded() { static bool b = false; return b; }

	void ParseEffects(const FString& Cell, TArray<TPair<FName, float>>& Out, const FString& Where, TArray<FString>& OutErrors)
	{
		TArray<FString> Items;
		XWData::SplitList(Cell.Replace(TEXT(";"), TEXT("|")), Items);
		for (const FString& I : Items)
		{
			FString Kind, Value;
			if (!I.TrimStartAndEnd().Split(TEXT(" "), &Kind, &Value)) { OutErrors.Add(Where + TEXT(" bad effect: ") + I); continue; }
			Out.Add({ FName(Kind.TrimStartAndEnd()), FCString::Atof(*Value.TrimStartAndEnd()) });
		}
	}

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FIntentDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("DialogueIntents.csv"), { TEXT("Id"), TEXT("Tendency"), TEXT("Sign"), TEXT("Good"), TEXT("Neutral"), TEXT("Bad") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FIntentDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				if (!XWData::FindEnumByName(T.Get(Row, T.FindColumn(TEXT("Tendency"))), &GetTendencyId, D.Tendency)) { OutErrors.Add(T.Where(Row, TEXT("Tendency")) + TEXT(" unknown tendency")); }
				D.Sign = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Sign")))) >= 0.0f ? 1.0f : -1.0f;
				ParseEffects(T.Get(Row, T.FindColumn(TEXT("Bad"))), D.Effects[0], T.Where(Row, TEXT("Bad")), OutErrors);
				ParseEffects(T.Get(Row, T.FindColumn(TEXT("Neutral"))), D.Effects[1], T.Where(Row, TEXT("Neutral")), OutErrors);
				ParseEffects(T.Get(Row, T.FindColumn(TEXT("Good"))), D.Effects[2], T.Where(Row, TEXT("Good")), OutErrors);
			}
		}
		Intents() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("DialogueIntents"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const FIntentDef* FindIntent(FName Id)
	{
		if (!Loaded()) { TArray<FString> E; Load(E); XWData::LogErrors(TEXT("DialogueIntents"), E); }
		return Intents().FindByPredicate([Id](const FIntentDef& D) { return D.Id == Id; });
	}

	const FDialogueParams& DP() { return XWParams::Get<FDialogueParams>(); }

	FDialogue* FindMutable(FXWWorld& World, int32 Id) { return World.Dialogues.List.FindByPredicate([Id](const FDialogue& D) { return D.Id == Id; }); }

	FCommandResult Result(bool bOk, const TCHAR* Code, const TCHAR* Key)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = XWText::Str(Key);
		return R;
	}

	/** 写一句：玩家的话（自己的话或模板）或他的回答（模型的原文或模板），Thread = 对话 Id */
	int32 WriteLine(FXWWorld& World, const FDialogue& D, FPersonHandle Speaker, const FString& SaidText, FName SaidKey, const FString& InnerText, FName InnerKey)
	{
		FDocument Doc;
		Doc.Kind = TEXT("DialogueLine");
		Doc.Speaker = FNetNode::Of(Speaker);
		Doc.Audience.Add(FNetNode::Of(D.Host));
		for (FPersonHandle G : D.Guests) { if (G != Speaker) { Doc.Audience.AddUnique(FNetNode::Of(G)); } }
		Doc.Thread = D.Id;
		Doc.Said.Source = SaidText.IsEmpty() ? EWordingSource::Template : EWordingSource::Model;
		Doc.Said.Key = SaidKey;
		Doc.Said.ModelText = SaidText;
		if (!InnerKey.IsNone() || !InnerText.IsEmpty())
		{
			Doc.Inner.Source = InnerText.IsEmpty() ? EWordingSource::Template : EWordingSource::Model;
			Doc.Inner.Key = InnerKey;
			Doc.Inner.ModelText = InnerText;
		}
		return XWDocs::Write(World, MoveTemp(Doc));
	}

	/** 他回答：这一档的效果写进关系网络（他 → 王），写一句他的回答 */
	void Answer(FXWWorld& World, FDialogue& D, FPersonHandle Guest, FName Intent, int32 Tier, const FString& Said, const FString& Inner)
	{
		const FIntentDef* Def = FindIntent(Intent);
		Tier = FMath::Clamp(Tier, 0, 2);
		if (Def)
		{
			for (const TPair<FName, float>& E : Def->Effects[Tier])
			{
				if (E.Key == TEXT("FavorOwed")) { XWNetwork::AddCount(World, FNetNode::Of(Guest), FNetNode::Of(D.Host), TEXT("FavorOwed"), FMath::RoundToInt(E.Value)); continue; }   // 许诺：王欠他一笔人情
				XWNetwork::Add(World, FNetNode::Of(Guest), E.Key, FNetNode::Of(D.Host), E.Value, TEXT("Dialogue"));
			}
		}
		const FString Base = FString::Printf(TEXT("Dialogue.Reply.%s.%d"), *Intent.ToString(), Tier);
		const int32 Doc = WriteLine(World, D, Guest, Said, FName(*(Base + TEXT(".Said"))), Inner, FName(*(Base + TEXT(".Inner"))));
		D.Lines.Add({ Guest, Doc });
		D.Waiting = FPersonHandle();
		D.WaitingIntent = NAME_None;
	}

	/** 召见（主角下的）：开一场对话 */
	void OnSummon(FXWWorld& World, const FXWCommand& C)
	{
		if (C.Issuer != World.GetProtagonist()) { return; }   // 别国的王召见不开对话（只有玩家这边有对话）
		FDialogue D;
		D.Id = World.Dialogues.NextId++;
		D.Host = C.Issuer;
		D.Turn = World.GetCurrentTurn();
		D.Guests.Add(C.Target);
		for (FPersonHandle P : C.People)
		{
			if (D.Guests.Num() >= FMath::Max(1, DP().MaxGuests - 1)) { break; }
			if (World.GetEntities().FindPerson(P) && P != C.Issuer) { D.Guests.AddUnique(P); }
		}
		World.Dialogues.List.Add(MoveTemp(D));
	}

	struct FSummonHook { FSummonHook() { XWEdicts::SetAfterExecute(TEXT("Summon"), &OnSummon); } } GSummonHook;
}

namespace
{
	XWDialogue::FTendencyReader DialogueTendencyReader = nullptr;
}

namespace XWDialogue
{

void SetTendencyReader(FTendencyReader Reader) { DialogueTendencyReader = Reader; }

const FDialogue* Find(const FXWWorld& World, int32 Id) { return World.Dialogues.List.FindByPredicate([Id](const FDialogue& D) { return D.Id == Id; }); }

const FDialogue* FindOpenOf(const FXWWorld& World, FPersonHandle Host)
{
	for (int32 I = World.Dialogues.List.Num() - 1; I >= 0; --I)
	{
		const FDialogue& D = World.Dialogues.List[I];
		if (D.bOpen && D.Host == Host) { return &D; }
	}
	return nullptr;
}

bool IsIntent(FName Intent) { return FindIntent(Intent) != nullptr; }

int32 GetRuleTier(const FXWWorld& World, FPersonHandle Guest, FPersonHandle Host, FName Intent)
{
	const FIntentDef* Def = FindIntent(Intent);
	const FKingRegard R = XWAuthority::GetRegard(World, Guest, Host);
	const float Lean = Def && DialogueTendencyReader ? Def->Sign * (DialogueTendencyReader(World, Guest, Def->Tendency) - 50.0f) : 0.0f;
	const float Score = R.Grace - R.Hate + DP().TendencyWeight * Lean;
	return Score >= DP().GoodLine ? 2 : Score <= DP().BadLine ? 0 : 1;
}

FCommandResult CheckSpeak(const FXWWorld& World, const FXWCommand& C)
{
	const FDialogue* D = Find(World, C.Slot);
	if (!D || !D->bOpen || D->Host != C.Issuer) { return Result(false, TEXT("NoDialogue"), TEXT("Command.DialogueNone")); }
	if (D->Waiting.IsSet()) { return Result(false, TEXT("Waiting"), TEXT("Command.DialogueWaiting")); }
	if (D->Spoken >= DP().Rounds) { return Result(false, TEXT("Done"), TEXT("Command.DialogueDone")); }
	if (!D->Guests.Contains(C.Target) || !World.GetEntities().FindPerson(C.Target)) { return Result(false, TEXT("NotHere"), TEXT("Command.DialogueNotHere")); }
	if (!IsIntent(C.Id)) { return Result(false, TEXT("BadIntent"), TEXT("Command.DialogueBadIntent")); }
	return Result(true, TEXT("Ok"), TEXT("Command.Ok"));
}

FCommandResult Speak(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckSpeak(World, C);
	if (!R.bOk) { return R; }
	FDialogue* D = FindMutable(World, C.Slot);
	++D->Spoken;
	const int32 Doc = WriteLine(World, *D, C.Issuer, C.Reason, FName(*FString::Printf(TEXT("Dialogue.Ask.%s"), *C.Id.ToString())), FString(), NAME_None);
	D->Lines.Add({ C.Issuer, Doc });
	D->RuleTier = GetRuleTier(World, C.Target, D->Host, C.Id);
	if (C.bFlag)   // 开着大模型：等它回答（`DialogueReply`）
	{
		D->Waiting = C.Target;
		D->WaitingIntent = C.Id;
		return R;
	}
	Answer(World, *D, C.Target, C.Id, D->RuleTier, FString(), FString());   // 没开：照规则那一档、模板句
	return R;
}

FCommandResult CheckReply(const FXWWorld& World, const FXWCommand& C)
{
	const FDialogue* D = Find(World, C.Slot);
	if (!D || !D->bOpen || D->Host != C.Issuer || !D->Waiting.IsSet() || D->Waiting != C.Target) { return Result(false, TEXT("NotWaiting"), TEXT("Command.DialogueNotWaiting")); }
	return Result(true, TEXT("Ok"), TEXT("Command.Ok"));
}

FCommandResult Reply(FXWWorld& World, const FXWCommand& C)
{
	FCommandResult R = CheckReply(World, C);
	if (!R.bOk) { return R; }
	FDialogue* D = FindMutable(World, C.Slot);
	const int32 Tier = FMath::Clamp(FMath::RoundToInt(C.Amount), D->RuleTier - 1, D->RuleTier + 1);   // 模型只能在规则那一档上下一档以内
	FString Said, Inner;
	if (!C.Reason.Split(TEXT("\n---\n"), &Said, &Inner)) { Said = C.Reason; }
	Answer(World, *D, C.Target, D->WaitingIntent, Tier, Said.TrimStartAndEnd(), Inner.TrimStartAndEnd());
	return R;
}

void TickTurn(FXWWorld& World)
{
	for (FDialogue& D : World.Dialogues.List)
	{
		if (!D.bOpen) { continue; }
		if (D.Waiting.IsSet() && World.GetEntities().FindPerson(D.Waiting)) { Answer(World, D, D.Waiting, D.WaitingIntent, D.RuleTier, FString(), FString()); }   // 还在等：照规则那一档
		D.bOpen = false;
	}
	const int32 Keep = FMath::Max(1, DP().KeepClosed);   // 关了的只留最近几场（文书还在文书里）
	int32 Closed = 0;
	for (int32 I = World.Dialogues.List.Num() - 1; I >= 0; --I)
	{
		if (World.Dialogues.List[I].bOpen) { continue; }
		if (++Closed > Keep) { World.Dialogues.List.RemoveAt(I); }
	}
}

} // namespace XWDialogue
