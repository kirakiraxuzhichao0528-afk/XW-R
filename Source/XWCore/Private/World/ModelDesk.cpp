// Copyright Epic Games, Inc. All Rights Reserved.

// 大模型写文书：奏章与对话的回答、群聊给方案（规则见 ModelDesk.h）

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
#include "World/Bonds.h"
#include "World/Governor.h"
#include "World/Network.h"
#include "World/PersonaTags.h"
#include "World/XWWorld.h"

namespace
{
	/** 角色档案挑出来的几条；一条都没有返回空 */
	FString DossierLines(const FXWWorld& World, FPersonHandle H)
	{
		TArray<const FDossierEntry*> Picked;
		XWDossier::Select(World, H, Picked);
		if (Picked.Num() == 0) { return FString(); }
		FString Out = TEXT("\n") + XWText::Str(TEXT("Prompt.Dossier.Header"));
		for (const FDossierEntry* E : Picked) { Out += TEXT("\n- ") + XWDossier::Describe(*E, XWDossier::EUse::Prompt); }
		return Out;
	}

	/** 心境到这么多才算「明显」，写进人设 */
	constexpr float MoodShownLine = 50.0f;

	/** 名字连成一串（文字表的顿号） */
	FString JoinNames(const FXWWorld& World, const TArray<TPair<float, FPersonHandle>>& List, int32 Max)
	{
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		FString Out;
		for (int32 I = 0; I < FMath::Min(Max, List.Num()); ++I)
		{
			const FPerson* O = World.GetEntities().FindPerson(List[I].Value);
			if (O) { Out += (Out.IsEmpty() ? FString() : Sep) + O->Name; }
		}
		return Out;
	}

	/** 最在乎的 3 个人、恨得最深的 2 个人：读关系网络里他对活着的人的在乎度、恨意（> 0），高的先、一样按句柄 */
	FString PeopleLines(const FXWWorld& World, FPersonHandle H)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
		if (!Book) { return FString(); }
		TArray<TPair<float, FPersonHandle>> Cares, Hates;
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPersonHandle O = Tie.Target.AsPerson();
			if (!O.IsSet() || O == H || !World.GetEntities().FindPerson(O)) { continue; }
			const float Care = XWBonds::GetCare(World, H, O);
			const float Hate = XWBonds::GetHate(World, H, O);
			if (Care > 0.0f) { Cares.Add({ Care, O }); }
			if (Hate > 0.0f) { Hates.Add({ Hate, O }); }
		}
		auto ByValue = [](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key != B.Key ? A.Key > B.Key : A.Value.Index < B.Value.Index; };
		Cares.Sort(ByValue);
		Hates.Sort(ByValue);
		FString Out;
		if (Cares.Num() > 0) { Out += TEXT("\n") + XWText::StrF(TEXT("Prompt.Desk.Cares"), FFormatNamedArguments{ { TEXT("List"), FText::FromString(JoinNames(World, Cares, 3)) } }); }
		if (Hates.Num() > 0) { Out += TEXT("\n") + XWText::StrF(TEXT("Prompt.Desk.Hates"), FFormatNamedArguments{ { TEXT("List"), FText::FromString(JoinNames(World, Hates, 2)) } }); }
		return Out;
	}

	/** 明显的心境：关系网络里对象是自己的那几种，到 `MoodShownLine` 的（表的顺序） */
	FString MoodLine(const FXWWorld& World, FPersonHandle H)
	{
		const FNetNode Me = FNetNode::Of(H), Self = FNetNode::MakeSelf();
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		FString List;
		for (const FRelationKindDef& Def : XWNetwork::GetKinds())
		{
			if (Def.Module != ERelationModule::Self || Def.Group != FName(TEXT("Mood")) || Def.bLabel) { continue; }
			const float V = XWNetwork::Get(World, Me, Def.Id, Self);
			if (V >= MoodShownLine) { List += (List.IsEmpty() ? FString() : Sep) + FString::Printf(TEXT("%s %d"), *Def.Name, FMath::RoundToInt(V)); }
		}
		return List.IsEmpty() ? FString() : TEXT("\n") + XWText::StrF(TEXT("Prompt.Desk.Moods"), FFormatNamedArguments{ { TEXT("List"), FText::FromString(List) } });
	}

	/** 关系网络里他对这个对象有没有这一项；有就给数（立场每年才写，刚出生、刚换君主时还没有） */
	bool TryStance(const FXWWorld& World, FPersonHandle H, const TCHAR* Kind, FNetNode Target, int32& Out)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(H), Target);
		const FName K(Kind);
		if (!Tie || !Tie->Values.ContainsByPredicate([K](const FRelationValue& V) { return V.Kind == K; })) { return false; }
		Out = FMath::RoundToInt(Tie->Get(K));
		return true;
	}

	/** 对本国（认同）、对王（忠诚、信任、畏惧，王本人不写）、对主信的神（信仰、恐惧）的态度，0 ~ 100；还没写的项不写 */
	FString StanceLine(const FXWWorld& World, FPersonHandle H, const FPerson& P)
	{
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		TArray<FString> Parts;
		int32 A = 0, B = 0, C = 0;
		if (P.Civilization.IsSet() && TryStance(World, H, TEXT("Identification"), FNetNode::Of(P.Civilization), A))
		{
			Parts.Add(XWText::StrF(TEXT("Prompt.Desk.StanceCiv"), FFormatNamedArguments{ { TEXT("Identity"), XWText::Int(A) } }));
		}
		const FPersonHandle King = P.Civilization.IsSet() ? XWGovernor::GetMonarch(World, P.Civilization) : FPersonHandle();
		const FPerson* K = King != H ? World.GetEntities().FindPerson(King) : nullptr;
		if (K && TryStance(World, H, TEXT("Loyalty"), FNetNode::Of(King), A))
		{
			TryStance(World, H, TEXT("Trust"), FNetNode::Of(King), B);
			TryStance(World, H, TEXT("Fear"), FNetNode::Of(King), C);
			Parts.Add(XWText::StrF(TEXT("Prompt.Desk.StanceKing"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(K->Name) },
				{ TEXT("Loyalty"), XWText::Int(A) }, { TEXT("Trust"), XWText::Int(B) }, { TEXT("Fear"), XWText::Int(C) } }));
		}
		const FGod* God = P.MainGod.IsSet() ? World.GetGods().Find(P.MainGod) : nullptr;
		if (God && TryStance(World, H, TEXT("Faith"), FNetNode::Of(P.MainGod), A))
		{
			B = 0;
			TryStance(World, H, TEXT("Dread"), FNetNode::Of(P.MainGod), B);
			Parts.Add(XWText::StrF(TEXT("Prompt.Desk.StanceGod"), FFormatNamedArguments{ { TEXT("God"), FText::FromString(God->Name) },
				{ TEXT("Faith"), XWText::Int(A) }, { TEXT("Dread"), XWText::Int(B) } }));
		}
		return Parts.Num() == 0 ? FString() : TEXT("\n") + XWText::StrF(TEXT("Prompt.Desk.Stances"), FFormatNamedArguments{ { TEXT("List"), FText::FromString(FString::Join(Parts, *Sep)) } });
	}

	/** 角色词条（写入型与现算型，藏着的恩赐、被注视不写：他自己不知道） */
	FString TagLine(const FXWWorld& World, FPersonHandle H)
	{
		TArray<XWPersonaTags::FDisplayedTag> Tags;
		XWPersonaTags::GetDisplayed(World, H, false, Tags);
		if (Tags.Num() == 0) { return FString(); }
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		FString List;
		for (const XWPersonaTags::FDisplayedTag& T : Tags) { List += (List.IsEmpty() ? FString() : Sep) + T.Name; }
		return TEXT("\n") + XWText::StrF(TEXT("Prompt.Desk.Tags"), FFormatNamedArguments{ { TEXT("List"), FText::FromString(List) } });
	}

	/** 一个人的人设：名字、性格、倾向分档（高 ≥ 65、低 ≤ 35）、角色词条、最在乎与最恨的人、明显的心境、对国家 / 王 / 神的态度，再加角色档案里挑的几条 */
	FString Persona(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return FString(); }
		const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		FString High, Low;
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		for (int32 T = 0; T < static_cast<int32>(ETendency::Num); ++T)
		{
			const float V = XWAIUtility::GetTendency(World, H, static_cast<ETendency>(T));
			const FString Name = XWText::Str(*(FString(TEXT("Prompt.Tendency.")) + GetTendencyId(static_cast<ETendency>(T))));
			if (V >= 65.0f) { High += (High.IsEmpty() ? FString() : Sep) + Name; }
			else if (V <= 35.0f) { Low += (Low.IsEmpty() ? FString() : Sep) + Name; }
		}
		return XWText::StrF(TEXT("Prompt.Desk.Persona"), FFormatNamedArguments{
			{ TEXT("Name"), FText::FromString(P->Name) }, { TEXT("Civ"), FText::FromString(Civ ? Civ->Name : FString()) },
			{ TEXT("Personality"), FText::FromString(XWPersonality::DescribeForPrompt(P->Personality)) },
			{ TEXT("High"), FText::FromString(High.IsEmpty() ? FString(TEXT("-")) : High) }, { TEXT("Low"), FText::FromString(Low.IsEmpty() ? FString(TEXT("-")) : Low) } })
			+ TagLine(World, H) + PeopleLines(World, H) + MoodLine(World, H) + StanceLine(World, H, *P)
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
	if (Low >= 0)   // 对话用，奏章不填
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
		if (N >= 1.0 && N <= Max) { OutPick = static_cast<int32>(N); }
	}
	return OutPick != INDEX_NONE && !OutSaid.IsEmpty() && !OutInner.IsEmpty();
}

FString GetToolDescription() { return XWText::Str(TEXT("Prompt.Desk.Tool")); }

namespace
{
	/** 规整一个 object：只留格式里有的字段，整份回答多包了一层的剥掉，缺必填的记错；类型都不对返回 false */
	bool ConformObject(const FJsonObject& Schema, TSharedPtr<FJsonValue>& Value, const FString& Name, const FString& Type, TArray<FString>& OutErrors)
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
		return true;
	}
}

bool Conform(const FJsonObject& Schema, TSharedPtr<FJsonValue>& Value, const FString& Field, TArray<FString>& OutErrors)
{
	const int32 Before = OutErrors.Num();
	FString Type;
	Schema.TryGetStringField(TEXT("type"), Type);
	const FString Name = Field.IsEmpty() ? FString(TEXT("-")) : Field;
	if (Type != TEXT("array") && Value.IsValid() && Value->Type == EJson::Array && Value->AsArray().Num() == 1) { Value = Value->AsArray()[0]; }   // 只有一项的列表当那个值
	if (Type == TEXT("object"))
	{
		if (!ConformObject(Schema, Value, Name, Type, OutErrors)) { return false; }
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
