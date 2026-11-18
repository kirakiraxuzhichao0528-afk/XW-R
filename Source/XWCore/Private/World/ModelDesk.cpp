// Copyright Epic Games, Inc. All Rights Reserved.

// 大模型写文书：奏章与对话的回答（第一版落地 L8b-4、L8b-5）、群聊给方案（第 117 问甲；规则见 ModelDesk.h）。第 116 问甲：大模型不再挑决策，原 L8b-2 的出题与读答案删了

#include "World/ModelDesk.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/Dialogue.h"
#include "World/Dossier.h"
#include "World/Authority.h"
#include "World/Documents.h"
#include "World/Memorials.h"
#include "World/AIUtility.h"
#include "World/XWWorld.h"

namespace
{
	/** 角色档案挑出来的几条（L8b-6）；一条都没有返回空 */
	FString DossierLines(const FXWWorld& World, FPersonHandle H)
	{
		TArray<const FDossierEntry*> Picked;
		XWDossier::Select(World, H, Picked);
		if (Picked.Num() == 0) { return FString(); }
		FString Out = TEXT("\n") + XWText::Str(TEXT("Prompt.Dossier.Header"));
		for (const FDossierEntry* E : Picked) { Out += TEXT("\n- ") + E->Text; }
		return Out;
	}

	/** 一个人的人设：名字、性格、倾向分档（高 ≥ 65、低 ≤ 35），再加角色档案里挑的几条（L8b-6） */
	FString Persona(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return FString(); }
		const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		FString High, Low;
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		for (int32 T = 0; T < (int32)ETendency::Num; ++T)
		{
			const float V = XWAIUtility::GetTendency(World, H, (ETendency)T);
			const FString Name = XWText::Str(*(FString(TEXT("Prompt.Tendency.")) + GetTendencyId((ETendency)T)));
			if (V >= 65.0f) { High += (High.IsEmpty() ? FString() : Sep) + Name; }
			else if (V <= 35.0f) { Low += (Low.IsEmpty() ? FString() : Sep) + Name; }
		}
		return XWText::StrF(TEXT("Prompt.Desk.Persona"), FFormatNamedArguments{
			{ TEXT("Name"), FText::FromString(P->Name) }, { TEXT("Civ"), FText::FromString(Civ ? Civ->Name : FString()) },
			{ TEXT("Personality"), FText::FromString(XWPersonality::DescribeForPrompt(P->Personality)) },
			{ TEXT("High"), FText::FromString(High.IsEmpty() ? FString(TEXT("-")) : High) }, { TEXT("Low"), FText::FromString(Low.IsEmpty() ? FString(TEXT("-")) : Low) } })
			+ DossierLines(World, H);
	}

	/** 一种处理方式给模型看的名字：表里的名字，再带上提办法时的说法（`Case.Suggest.<Id>`，有才带） */
	FString ActionName(FName Action)
	{
		const FString Id = Action.ToString();
		const FString NameKey = TEXT("CaseActions.") + Id + TEXT(".Name");
		const FString SuggestKey = TEXT("Case.Suggest.") + Id;
		FString Out = XWText::Has(*NameKey) ? XWText::Str(*NameKey) : Id;
		if (XWText::Has(*SuggestKey)) { Out += TEXT(" (") + XWText::Str(*SuggestKey) + TEXT(")"); }
		return Out;
	}

	/** 这场到第 Before 句之前说过的（最近 8 句），一句一行「名字: 说出口的话」 */
	FString DialogueHistory(const FXWWorld& World, const FDialogue& D, int32 Before)
	{
		FString History;
		for (int32 I = FMath::Max(0, Before - 8); I < Before && I < D.Lines.Num(); ++I)
		{
			const FDocument* Doc = XWDocs::Find(World, D.Lines[I].Document);
			const FPerson* P = World.GetEntities().FindPerson(D.Lines[I].Speaker);
			if (Doc && P) { History += P->Name + TEXT(": ") + XWDocs::RenderSaid(World, *Doc) + TEXT("\n"); }
		}
		return History;
	}
}

namespace
{
	TSharedRef<FJsonObject> SchemaOf(const TCHAR* Type)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("type"), Type);
		return O;
	}

	/** 对象的格式：字段全列出、不许多写 */
	TSharedRef<FJsonObject> ObjectSchema(const TSharedRef<FJsonObject>& Props, const TArray<TSharedPtr<FJsonValue>>& Required)
	{
		const TSharedRef<FJsonObject> Root = SchemaOf(TEXT("object"));
		Root->SetObjectField(TEXT("properties"), Props);
		Root->SetArrayField(TEXT("required"), Required);
		Root->SetBoolField(TEXT("additionalProperties"), false);
		return Root;
	}

	/** 字段名比对用：小写、只留字母数字，纯数字前面补 q（`Q1`、`q_1`、`1` 都是 `q1`） */
	FString FieldId(const FString& Key)
	{
		FString Out;
		for (TCHAR C : Key.ToLower()) { if (FChar::IsAlnum(C)) { Out.AppendChar(C); } }
		return Out.IsNumeric() ? TEXT("q") + Out : Out;
	}

	void FixError(TArray<FString>& Out, const TCHAR* Key, const FString& Field, const FString& A = FString(), const FString& B = FString(), const FString& C = FString())
	{
		Out.Add(XWText::StrF(Key, FFormatNamedArguments{ { TEXT("Field"), FText::FromString(Field) }, { TEXT("A"), FText::FromString(A) }, { TEXT("B"), FText::FromString(B) }, { TEXT("C"), FText::FromString(C) } }));
	}
}

namespace XWModelDesk
{

namespace
{
	/** 读成 JSON 再照格式规整；不是一个 JSON 对象返回空 */
	TSharedPtr<FJsonObject> ConformJson(const FJsonObject& Schema, const FString& Json, TArray<FString>& OutErrors)
	{
		TSharedPtr<FJsonObject> Root;
		if (Json.IsEmpty() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
		{
			OutErrors.Add(XWText::Str(TEXT("Prompt.Fix.NotJson")));
			return nullptr;
		}
		TSharedPtr<FJsonValue> V = MakeShared<FJsonValueObject>(Root);
		Conform(Schema, V, FString(), OutErrors);
		return V->AsObject();
	}
}

bool BuildMemorial(const FXWWorld& World, int32 MemorialId, FDeskWrite& Out)
{
	Out = FDeskWrite();
	const FMemorial* M = World.Memorials.List.FindByPredicate([MemorialId](const FMemorial& X) { return X.Id == MemorialId; });
	const FDocument* Doc = M ? XWDocs::Find(World, M->Document) : nullptr;
	if (!M || !Doc || Doc->Said.Source != EWordingSource::Template || !World.GetEntities().FindPerson(M->Author)) { return false; }
	Out.Document = M->Document;
	const FPersonHandle King = World.GetRulerOf(M->Civ);
	const FKingRegard Regard = King.IsSet() ? XWAuthority::GetRegard(World, M->Author, King) : FKingRegard();
	Out.System = XWText::Str(TEXT("Prompt.Desk.System")) + TEXT("\n\n") + XWText::Str(TEXT("Prompt.Memo.Role")) + AnswerLanguageLine();
	Out.User = Persona(World, M->Author) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Memo.Regard"), FFormatNamedArguments{ { TEXT("Grace"), XWText::Int(FMath::RoundToInt(Regard.Grace)) }, { TEXT("Dread"), XWText::Int(FMath::RoundToInt(Regard.Dread)) }, { TEXT("Hate"), XWText::Int(FMath::RoundToInt(Regard.Hate)) } }) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Memo.Draft"), FFormatNamedArguments{ { TEXT("Said"), FText::FromString(XWDocs::RenderSaid(World, *Doc)) }, { TEXT("Inner"), FText::FromString(XWDocs::RenderInner(World, *Doc)) },
			{ TEXT("Truthful"), FText::FromString(XWText::Str(XWDocs::IsTruthful(*Doc) ? TEXT("Prompt.Memo.Honest") : TEXT("Prompt.Memo.Lying"))) } }) + TEXT("\n\n")
		+ XWText::Str(TEXT("Prompt.Memo.Answer"));
	return true;
}

bool BuildDialogueReply(const FXWWorld& World, int32 DialogueId, FDeskWrite& Out, int32& OutLow, int32& OutHigh)
{
	Out = FDeskWrite();
	const FDialogue* D = XWDialogue::Find(World, DialogueId);
	if (!D || !D->bOpen || !D->Waiting.IsSet()) { return false; }
	OutLow = FMath::Max(0, D->RuleTier - 1);
	OutHigh = FMath::Min(2, D->RuleTier + 1);
	const FKingRegard Regard = XWAuthority::GetRegard(World, D->Waiting, D->Host);
	FString History;
	for (const FDialogueLine& L : D->Lines)   // 这场说过的（最近 8 句）
	{
		if (&L - D->Lines.GetData() < D->Lines.Num() - 8) { continue; }
		const FDocument* Doc = XWDocs::Find(World, L.Document);
		const FPerson* P = World.GetEntities().FindPerson(L.Speaker);
		if (Doc && P) { History += P->Name + TEXT(": ") + XWDocs::RenderSaid(World, *Doc) + TEXT("\n"); }
	}
	Out.System = XWText::Str(TEXT("Prompt.Desk.System")) + TEXT("\n\n") + XWText::Str(TEXT("Prompt.Talk.Role")) + AnswerLanguageLine();
	Out.User = Persona(World, D->Waiting) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Memo.Regard"), FFormatNamedArguments{ { TEXT("Grace"), XWText::Int(FMath::RoundToInt(Regard.Grace)) }, { TEXT("Dread"), XWText::Int(FMath::RoundToInt(Regard.Dread)) }, { TEXT("Hate"), XWText::Int(FMath::RoundToInt(Regard.Hate)) } }) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Talk.State"), FFormatNamedArguments{ { TEXT("History"), FText::FromString(History) }, { TEXT("Intent"), FText::FromString(XWText::Str(*(FString(TEXT("Prompt.Intent.")) + D->WaitingIntent.ToString()))) },
			{ TEXT("Low"), XWText::Int(OutLow) }, { TEXT("High"), XWText::Int(OutHigh) }, { TEXT("Rule"), XWText::Int(D->RuleTier) } }) + TEXT("\n\n")
		+ XWText::Str(TEXT("Prompt.Talk.Answer"));
	return true;
}

bool BuildProposal(const FXWWorld& World, int32 DialogueId, int32 LineIndex, FDeskWrite& Out, TArray<FName>& OutCandidates)
{
	Out = FDeskWrite();
	OutCandidates.Reset();
	const FDialogue* D = XWDialogue::Find(World, DialogueId);
	if (!D || !D->bOpen || !D->Lines.IsValidIndex(LineIndex)) { return false; }
	const FDialogueLine& L = D->Lines[LineIndex];
	const FDocument* Doc = XWDocs::Find(World, L.Document);
	if (L.Act != TEXT("Propose") || !Doc || Doc->Said.Source != EWordingSource::Template || !World.GetEntities().FindPerson(L.Speaker)) { return false; }   // 改写过的不再问
	XWDialogue::GetProposalCandidates(World, DialogueId, L.Speaker, OutCandidates);   // 不在场、被禁言、没有议题时为空
	if (OutCandidates.Num() == 0) { return false; }
	Out.Document = L.Document;
	const FKingRegard Regard = XWAuthority::GetRegard(World, L.Speaker, D->Host);
	// 这卷案：案类 + 宫务大臣写的呈册那一段（没有就用第一本奏章）
	const FDocCase* Case = XWDocs::FindCase(World, D->Case);
	FString CaseText;
	if (Case)
	{
		const FString KindKey = TEXT("CaseKinds.") + Case->Kind.ToString() + TEXT(".Name");
		if (XWText::Has(*KindKey)) { CaseText = XWText::Str(*KindKey) + TEXT(": "); }
		const FDocument* Brief = XWDocs::Find(World, Case->Brief);
		if (!Brief && Case->Memorials.Num() > 0)
		{
			if (const FMemorial* M = XWMemorials::Find(World, Case->Memorials[0])) { Brief = XWDocs::Find(World, M->Document); }
		}
		if (Brief) { CaseText += XWDocs::RenderSaid(World, *Brief); }
	}
	if (CaseText.IsEmpty()) { CaseText = XWText::Str(TEXT("Prompt.Propose.NoCase")); }
	FString Options;
	for (int32 I = 0; I < OutCandidates.Num(); ++I) { Options += FString::Printf(TEXT("%d. %s\n"), I + 1, *ActionName(OutCandidates[I])); }
	const int32 RuleIndex = OutCandidates.IndexOfByKey(L.Proposal);
	const FString Rule = RuleIndex != INDEX_NONE ? FString::Printf(TEXT("%d. %s"), RuleIndex + 1, *ActionName(L.Proposal)) : ActionName(L.Proposal);
	const bool bOwner = Case && Case->Owner == L.Speaker;
	const FString Stance = (bOwner ? XWText::Str(TEXT("Prompt.Propose.Owner")) : FString())
		+ XWText::Str(*(FString(TEXT("Prompt.Propose.Stance.")) + GetTalkStanceId(L.Stance)));
	Out.System = XWText::Str(TEXT("Prompt.Desk.System")) + TEXT("\n\n") + XWText::Str(TEXT("Prompt.Propose.Role")) + AnswerLanguageLine();
	Out.User = Persona(World, L.Speaker) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Memo.Regard"), FFormatNamedArguments{ { TEXT("Grace"), XWText::Int(FMath::RoundToInt(Regard.Grace)) }, { TEXT("Dread"), XWText::Int(FMath::RoundToInt(Regard.Dread)) }, { TEXT("Hate"), XWText::Int(FMath::RoundToInt(Regard.Hate)) } }) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Propose.State"), FFormatNamedArguments{ { TEXT("History"), FText::FromString(DialogueHistory(World, *D, LineIndex)) }, { TEXT("Case"), FText::FromString(CaseText) },
			{ TEXT("Stance"), FText::FromString(Stance) }, { TEXT("Options"), FText::FromString(Options) }, { TEXT("Rule"), FText::FromString(Rule) } }) + TEXT("\n\n")
		+ XWText::StrF(TEXT("Prompt.Propose.Answer"), FFormatNamedArguments{ { TEXT("Count"), XWText::Int(OutCandidates.Num()) } });
	return true;
}

static FString& AnswerLanguageSetting() { static FString Language; return Language; }

void SetAnswerLanguage(const FString& Language) { AnswerLanguageSetting() = Language; }

FString AnswerLanguageLine()
{
	// 文字表的键只许字母、数字、点、下划线：zh-Hans 写成 zh_Hans
	const FString Key = FString(TEXT("Prompt.Desk.AnswerIn.")) + (AnswerLanguageSetting().IsEmpty() ? XWText::GetLanguage() : AnswerLanguageSetting()).Replace(TEXT("-"), TEXT("_"));
	return XWText::Has(*Key) ? TEXT("\n\n") + XWText::Str(*Key) : FString();
}

const TCHAR* GetWriteToolName() { return TEXT("write"); }

TSharedRef<FJsonObject> GetWriteToolParameters(int32 Low, int32 High)
{
	const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Required;
	for (const TCHAR* Name : { TEXT("said"), TEXT("inner") })
	{
		const TSharedRef<FJsonObject> S = SchemaOf(TEXT("string"));
		S->SetNumberField(TEXT("minLength"), 1);
		Props->SetObjectField(Name, S);
		Required.Add(MakeShared<FJsonValueString>(Name));
	}
	if (Low >= 0)   // 对话用（L8b-5），奏章不填
	{
		const TSharedRef<FJsonObject> Tier = SchemaOf(TEXT("integer"));
		Tier->SetNumberField(TEXT("minimum"), Low);
		Tier->SetNumberField(TEXT("maximum"), FMath::Max(Low, High));
		Props->SetObjectField(TEXT("tier"), Tier);
		Required.Add(MakeShared<FJsonValueString>(TEXT("tier")));
	}
	return ObjectSchema(Props, Required);
}

bool ParseWrite(const FString& ArgumentsJson, const TSharedRef<FJsonObject>& Schema, FString& OutSaid, FString& OutInner, int32& OutTier, TArray<FString>& OutErrors)
{
	OutTier = -1;
	const TSharedPtr<FJsonObject> Root = ConformJson(*Schema, ArgumentsJson, OutErrors);
	if (!Root.IsValid()) { return false; }
	Root->TryGetStringField(TEXT("said"), OutSaid);
	Root->TryGetStringField(TEXT("inner"), OutInner);
	Root->TryGetNumberField(TEXT("tier"), OutTier);   // 越界的已被规整层去掉
	return !OutSaid.IsEmpty() && !OutInner.IsEmpty();
}

const TCHAR* GetProposeToolName() { return TEXT("propose"); }

FString GetProposeToolDescription() { return XWText::Str(TEXT("Prompt.Propose.Tool")); }

TSharedRef<FJsonObject> GetProposeToolParameters(int32 NumCandidates)
{
	const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Required;
	const TSharedRef<FJsonObject> Pick = SchemaOf(TEXT("integer"));   // 候选的编号，1 起
	Pick->SetNumberField(TEXT("minimum"), 1);
	Pick->SetNumberField(TEXT("maximum"), FMath::Max(1, NumCandidates));
	Props->SetObjectField(TEXT("pick"), Pick);
	Required.Add(MakeShared<FJsonValueString>(TEXT("pick")));
	for (const TCHAR* Name : { TEXT("said"), TEXT("inner") })
	{
		const TSharedRef<FJsonObject> S = SchemaOf(TEXT("string"));
		S->SetNumberField(TEXT("minLength"), 1);
		Props->SetObjectField(Name, S);
		Required.Add(MakeShared<FJsonValueString>(Name));
	}
	return ObjectSchema(Props, Required);
}

bool ParseProposal(const FString& ArgumentsJson, const TSharedRef<FJsonObject>& Schema, int32& OutPick, FString& OutSaid, FString& OutInner, TArray<FString>& OutErrors)
{
	OutPick = INDEX_NONE;
	OutSaid.Reset();
	OutInner.Reset();
	const TSharedPtr<FJsonObject> Root = ConformJson(*Schema, ArgumentsJson, OutErrors);
	if (!Root.IsValid()) { return false; }
	Root->TryGetStringField(TEXT("said"), OutSaid);
	Root->TryGetStringField(TEXT("inner"), OutInner);
	// 越界的 pick 规整层只记错、不去掉：这里照格式的上下限再查一遍
	double Max = 0.0;
	const TSharedPtr<FJsonObject>* Props = nullptr;
	const TSharedPtr<FJsonObject>* PickSchema = nullptr;
	if (Schema->TryGetObjectField(TEXT("properties"), Props) && (*Props)->TryGetObjectField(TEXT("pick"), PickSchema)) { (*PickSchema)->TryGetNumberField(TEXT("maximum"), Max); }
	const TSharedPtr<FJsonValue> PickValue = Root->TryGetField(TEXT("pick"));
	if (PickValue.IsValid() && PickValue->Type == EJson::Number)
	{
		const double N = FMath::RoundToDouble(PickValue->AsNumber());
		if (N >= 1.0 && N <= Max) { OutPick = (int32)N; }
	}
	return OutPick != INDEX_NONE && !OutSaid.IsEmpty() && !OutInner.IsEmpty();
}

FString GetToolDescription() { return XWText::Str(TEXT("Prompt.Desk.Tool")); }

bool Conform(const FJsonObject& Schema, TSharedPtr<FJsonValue>& Value, const FString& Field, TArray<FString>& OutErrors)
{
	const int32 Before = OutErrors.Num();
	FString Type;
	Schema.TryGetStringField(TEXT("type"), Type);
	const FString Name = Field.IsEmpty() ? FString(TEXT("-")) : Field;
	if (Type != TEXT("array") && Value.IsValid() && Value->Type == EJson::Array && Value->AsArray().Num() == 1) { Value = Value->AsArray()[0]; }   // 只有一项的列表当那个值
	if (Type == TEXT("object"))
	{
		const TSharedPtr<FJsonObject>* In = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(In)) { FixError(OutErrors, TEXT("Prompt.Fix.Type"), Name, Type); return false; }
		const TSharedPtr<FJsonObject>* Props = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Required = nullptr;
		Schema.TryGetObjectField(TEXT("properties"), Props);
		Schema.TryGetArrayField(TEXT("required"), Required);
		auto HasAny = [Props](const FJsonObject& O)
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Given : O.Values)
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& P : Props ? (*Props)->Values : TMap<FString, TSharedPtr<FJsonValue>>()) { if (FieldId(Given.Key) == FieldId(P.Key)) { return true; } }
			}
			return false;
		};
		const TSharedPtr<FJsonObject>* Inner = nullptr;
		for (int32 Depth = 0; Depth < 2 && !HasAny(**In) && (*In)->Values.Num() == 1; ++Depth)   // 整份回答包在一个字段里（{"pick": {...}}、{"arguments": {...}}）：往里读
		{
			if (!(*In)->Values.CreateConstIterator().Value()->TryGetObject(Inner)) { break; }
			In = Inner;
		}
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();   // 只留格式里有的字段
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : Props ? (*Props)->Values : TMap<FString, TSharedPtr<FJsonValue>>())
		{
			TSharedPtr<FJsonValue> V = (*In)->TryGetField(P.Key);
			if (!V.IsValid())
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Given : (*In)->Values)
				{
					if (FieldId(Given.Key) == FieldId(P.Key)) { V = Given.Value; break; }
				}
			}
			const TSharedPtr<FJsonObject> Sub = P.Value.IsValid() ? P.Value->AsObject() : nullptr;
			if (!V.IsValid() || V->IsNull() || !Sub.IsValid()) { continue; }
			Conform(*Sub, V, P.Key, OutErrors);
			Out->SetField(P.Key, V);
		}
		for (const TSharedPtr<FJsonValue>& R : Required ? *Required : TArray<TSharedPtr<FJsonValue>>())
		{
			if (!Out->HasField(R->AsString())) { FixError(OutErrors, TEXT("Prompt.Fix.Missing"), R->AsString()); }
		}
		Value = MakeShared<FJsonValueObject>(Out);
	}
	else if (Type == TEXT("array"))
	{
		TArray<TSharedPtr<FJsonValue>> Items;
		if (Value.IsValid() && Value->Type == EJson::Array) { Items = Value->AsArray(); }
		else if (Value.IsValid() && !Value->IsNull()) { Items.Add(Value); }   // 一个值当一项的列表
		const TSharedPtr<FJsonObject>* ItemSchema = nullptr;
		Schema.TryGetObjectField(TEXT("items"), ItemSchema);
		TArray<TSharedPtr<FJsonValue>> Kept;
		for (TSharedPtr<FJsonValue>& Item : Items)
		{
			if (!ItemSchema || Conform(**ItemSchema, Item, Name, OutErrors)) { Kept.Add(Item); }   // 不合格的项丢掉
		}
		int32 Min = 0, Max = INT32_MAX;
		Schema.TryGetNumberField(TEXT("minItems"), Min);
		Schema.TryGetNumberField(TEXT("maxItems"), Max);
		if (Kept.Num() < Min || Kept.Num() > Max)
		{
			FixError(OutErrors, TEXT("Prompt.Fix.Count"), Name, FString::FromInt(Min), Max == INT32_MAX ? FString(TEXT("-")) : FString::FromInt(Max));
			if (Kept.Num() > Max) { Kept.SetNum(Max); }
		}
		Value = MakeShared<FJsonValueArray>(Kept);
	}
	else if (Type == TEXT("integer") || Type == TEXT("number"))
	{
		double N = 0.0;
		FString S;
		if (Value.IsValid() && Value->Type == EJson::Number) { N = Value->AsNumber(); }
		else if (Value.IsValid() && Value->TryGetString(S) && S.TrimStartAndEnd().IsNumeric()) { N = FCString::Atod(*S.TrimStartAndEnd()); }   // 数字写成字符串
		else { FixError(OutErrors, TEXT("Prompt.Fix.Type"), Name, Type); return false; }
		if (Type == TEXT("integer")) { N = FMath::RoundToDouble(N); }
		double Min = -DBL_MAX, Max = DBL_MAX;
		Schema.TryGetNumberField(TEXT("minimum"), Min);
		Schema.TryGetNumberField(TEXT("maximum"), Max);
		if (N < Min || N > Max)
		{
			FixError(OutErrors, TEXT("Prompt.Fix.Range"), Name, FString::SanitizeFloat(N, 0), FString::SanitizeFloat(Min, 0), FString::SanitizeFloat(Max, 0));
			return false;
		}
		Value = MakeShared<FJsonValueNumber>(N);
	}
	else if (Type == TEXT("string"))
	{
		FString S;
		if (!Value.IsValid() || !Value->TryGetString(S)) { FixError(OutErrors, TEXT("Prompt.Fix.Type"), Name, Type); return false; }   // 数字、真假也能当字符串读
		S.TrimStartAndEndInline();
		int32 MinLength = 0;
		Schema.TryGetNumberField(TEXT("minLength"), MinLength);
		if (S.Len() < MinLength) { FixError(OutErrors, TEXT("Prompt.Fix.Empty"), Name); }
		Value = MakeShared<FJsonValueString>(S);
	}
	return OutErrors.Num() == Before;
}

} // namespace XWModelDesk
