// Copyright Epic Games, Inc. All Rights Reserved.

// 大模型在决策框架上挑：出题与读答案（第一版落地 L8b-2；规则见 ModelDesk.h）

#include "World/ModelDesk.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/AIDecisions.h"
#include "World/Dialogue.h"
#include "World/Dossier.h"
#include "World/Authority.h"
#include "World/Documents.h"
#include "World/Memorials.h"
#include "World/AIUtility.h"
#include "World/AIRules.h"
#include "World/Diplomacy.h"
#include "World/Observation.h"
#include "World/Edicts.h"
#include "World/Holdings.h"
#include "World/Network.h"
#include "World/Rules.h"
#include "World/XWWorld.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"

namespace
{
	const TCHAR* const KingDecisions[] = { TEXT("King.Approach"), TEXT("King.Direction"), TEXT("King.Research"), TEXT("King.Edict"), TEXT("King.Rescript"), TEXT("King.Oracle") };
	const FName GoalDecision(TEXT("Person.Goal"));

	int32 Shown() { return FMath::Max(2, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("ModelCandidatesShown")))); }

	/** 这个决策点一次能挑几个：外交态度一国一个、下敕令按先后几个、朱批一本一个（都不限），别的一个 */
	int32 MaxPicksOf(FName Decision)
	{
		const FString D = Decision.ToString();
		return D == TEXT("King.Approach") || D == TEXT("King.Edict") || D == TEXT("King.Rescript") ? 0 : 1;
	}

	/** 候选的一行：编号、做法、对象、说明、档与权、考量 */
	FString CandidateLine(const FXWWorld& World, int32 Number, const FAIScored& S)
	{
		const FAICandidate& C = S.Candidate;
		FString Option = C.Option.ToString();
		if (const FEdictDef* Edict = XWEdicts::Find(C.Option)) { Option = Edict->DisplayName; }   // 敕令用名字
		FString Parts;
		for (const TPair<FName, float>& P : S.Parts) { Parts += FString::Printf(TEXT(" %s=%.2f"), *P.Key.ToString(), P.Value); }
		return XWText::StrF(TEXT("Prompt.Desk.Candidate"), FFormatNamedArguments{
			{ TEXT("N"), XWText::Int(Number) }, { TEXT("Option"), FText::FromString(Option) },
			{ TEXT("Target"), FText::FromString(C.Target.IsSet() ? XWNetwork::GetNodeName(World, C.Target) : FString(TEXT("-"))) },
			{ TEXT("Label"), FText::FromString(C.Label) }, { TEXT("Rank"), XWText::Int(S.Rank) }, { TEXT("Weight"), XWText::Num(S.Weight, 2) },
			{ TEXT("Parts"), FText::FromString(Parts) } });
	}

	const TCHAR* const DeskQueryRoles[] = { TEXT("Prompt.Desk.KingRole"), TEXT("Prompt.Desk.GoalRole"), TEXT("Prompt.Desk.MethodRole"), TEXT("Prompt.Memo.Role"), TEXT("Prompt.Talk.Role"), TEXT("Prompt.Desk.StoryRole") };
	TMap<FName, TArray<float>>& DeskQueries() { static TMap<FName, TArray<float>> M; return M; }

	/** 角色档案挑出来的几条（L8b-6）；一条都没有返回空 */
	FString DossierLines(const FXWWorld& World, FPersonHandle H, const TCHAR* RoleKey)
	{
		const TArray<float>* Query = DeskQueries().Find(FName(RoleKey));
		TArray<const FDossierEntry*> Picked;
		XWDossier::Select(World, H, Query ? *Query : TArray<float>(), Picked);
		if (Picked.Num() == 0) { return FString(); }
		FString Out = TEXT("\n") + XWText::Str(TEXT("Prompt.Dossier.Header"));
		for (const FDossierEntry* E : Picked) { Out += TEXT("\n- ") + E->Text; }
		return Out;
	}

	/** 一个人的人设：名字、性格、倾向分档（高 ≥ 65、低 ≤ 35），再加角色档案里和这次问的事最相关的几条（L8b-6） */
	FString Persona(const FXWWorld& World, FPersonHandle H, const TCHAR* RoleKey)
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
			+ DossierLines(World, H, RoleKey);
	}

	/** 一题：决策点的候选（两个以上才问）；加进 Out，题目的文字加进 Text */
	bool AddQuestion(const FXWWorld& World, FPersonHandle Actor, FName Decision, FDeskAsk& Out, FString& Text)
	{
		TArray<FAIScored> All;
		XWAIDecisions::PreviewDecision(World, Actor, Decision, All);
		All.RemoveAll([](const FAIScored& S) { return S.Weight <= 0.0f; });
		if (All.Num() < 2) { return false; }
		FDeskQuestion& Q = Out.Questions.AddDefaulted_GetRef();
		Q.Decision = Decision;
		Q.MaxPicks = MaxPicksOf(Decision);
		Text += XWText::StrF(TEXT("Prompt.Desk.Question"), FFormatNamedArguments{
			{ TEXT("Q"), XWText::Int(Out.Questions.Num()) }, { TEXT("Decision"), FText::FromString(XWText::Str(*(FString(TEXT("Prompt.Decision.")) + Decision.ToString().Replace(TEXT("."), TEXT("_"))))) },
			{ TEXT("Picks"), FText::FromString(Q.MaxPicks == 0 ? XWText::Str(TEXT("Prompt.Desk.PicksMany")) : XWText::Str(TEXT("Prompt.Desk.PicksOne"))) } }) + TEXT("\n");
		for (int32 I = 0; I < FMath::Min(All.Num(), Shown()); ++I)
		{
			Q.Keys.Add(XWAIUtility::CandidateKey(All[I].Candidate));
			Text += CandidateLine(World, I + 1, All[I]) + TEXT("\n");
		}
		Out.Actors.Add(Actor);
		return true;
	}
}

namespace
{
	FString QuestionField(int32 Index) { return FString::Printf(TEXT("q%d"), Index + 1); }

	TSharedRef<FJsonObject> SchemaOf(const TCHAR* Type)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("type"), Type);
		return O;
	}

	/** 对象的格式：字段全列出、不许多写（本地的格式约束要它） */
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
	Out.User = Persona(World, M->Author, TEXT("Prompt.Memo.Role")) + TEXT("\n")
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
	Out.User = Persona(World, D->Waiting, TEXT("Prompt.Talk.Role")) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Memo.Regard"), FFormatNamedArguments{ { TEXT("Grace"), XWText::Int(FMath::RoundToInt(Regard.Grace)) }, { TEXT("Dread"), XWText::Int(FMath::RoundToInt(Regard.Dread)) }, { TEXT("Hate"), XWText::Int(FMath::RoundToInt(Regard.Hate)) } }) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Talk.State"), FFormatNamedArguments{ { TEXT("History"), FText::FromString(History) }, { TEXT("Intent"), FText::FromString(XWText::Str(*(FString(TEXT("Prompt.Intent.")) + D->WaitingIntent.ToString()))) },
			{ TEXT("Low"), XWText::Int(OutLow) }, { TEXT("High"), XWText::Int(OutHigh) }, { TEXT("Rule"), XWText::Int(D->RuleTier) } }) + TEXT("\n\n")
		+ XWText::Str(TEXT("Prompt.Talk.Answer"));
	return true;
}

void SetQueryVector(FName RoleKey, const TArray<float>& Vector) { DeskQueries().Add(RoleKey, Vector); }

void GetMissingQueries(TArray<FName>& OutKeys, TArray<FString>& OutTexts)
{
	for (const TCHAR* Key : DeskQueryRoles)
	{
		if (DeskQueries().Contains(FName(Key))) { continue; }
		OutKeys.Add(FName(Key));
		OutTexts.Add(XWText::Str(Key));
	}
}

FString AnswerLanguageLine()
{
	const FString Key = FString(TEXT("Prompt.Desk.AnswerIn.")) + XWText::GetLanguage();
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

namespace
{
	/**
	 * 最近和你有关的变化（L8b-7）：王的局面（观察层，规则兜底读的同一份）里的最近发生的事（新的在前，至多 `ModelRecentShown` 条）、
	 * 别国递来的交易提议、与认识的各国现在的关系
	 */
	FString DeskRecent(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivObservation Obs = XWObserve::ObserveCivilization(World, Civ);
		const int32 Shown = FMath::Max(0, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("ModelRecentShown"))));
		auto CivName = [&World](FCivilizationHandle H) { const FCivilization* C = World.GetEntities().FindCivilization(H); return FText::FromString(C ? C->Name : FString()); };
		const FString Sep = XWText::Str(TEXT("Prompt.Desk.ListSep"));
		FString Out;
		for (int32 I = Obs.Events.Num() - 1, N = 0; I >= 0 && N < Shown; --I, ++N)
		{
			const FWorldEvent& E = Obs.Events[I];
			const FString Other = E.OtherName.IsEmpty() ? FString() : XWText::StrF(TEXT("Prompt.Desk.RecentOther"), FFormatNamedArguments{ { TEXT("Other"), FText::FromString(E.OtherName) } });
			Out += XWText::StrF(TEXT("Prompt.Desk.RecentEvent"), FFormatNamedArguments{ { TEXT("Turn"), XWText::Int(E.Turn) },
				{ TEXT("Kind"), FText::FromString(GetWorldEventKindName(E.Kind)) }, { TEXT("Subject"), FText::FromString(E.SubjectName) }, { TEXT("Other"), FText::FromString(Other) } }) + TEXT("\n");
		}
		for (const TPair<FCivilizationHandle, FDealOffer>& Offer : Obs.OffersToMe)
		{
			FString Gives, Wants;
			for (const FDealItem& It : Offer.Value.Gives) { Gives += (Gives.IsEmpty() ? FString() : Sep) + XWObserve::DescribeDealItem(World, It); }
			for (const FDealItem& It : Offer.Value.Wants) { Wants += (Wants.IsEmpty() ? FString() : Sep) + XWObserve::DescribeDealItem(World, It); }
			Out += XWText::StrF(Offer.Value.bDemand ? TEXT("Prompt.Desk.RecentDemand") : TEXT("Prompt.Desk.RecentOffer"), FFormatNamedArguments{ { TEXT("Civ"), CivName(Offer.Key) },
				{ TEXT("Gives"), FText::FromString(Gives.IsEmpty() ? FString(TEXT("-")) : Gives) }, { TEXT("Wants"), FText::FromString(Wants.IsEmpty() ? FString(TEXT("-")) : Wants) } }) + TEXT("\n");
		}
		for (const FObservedCiv& O : Obs.Others)
		{
			Out += XWText::StrF(TEXT("Prompt.Desk.RecentCiv"), FFormatNamedArguments{ { TEXT("Civ"), CivName(O.Handle) },
				{ TEXT("State"), FText::FromString(GetDiplomaticStateName((EDiplomaticState)O.State)) }, { TEXT("Mine"), XWText::Int(FMath::RoundToInt(O.MyOpinion.Total)) } }) + TEXT("\n");
		}
		return Out.IsEmpty() ? FString() : XWText::Str(TEXT("Prompt.Desk.Recent")) + TEXT("\n") + Out;
	}
}

bool BuildKing(const FXWWorld& World, FPersonHandle King, int32 TurnFor, FDeskAsk& Out)
{
	Out = FDeskAsk();
	Out.TurnFor = TurnFor;
	const FPerson* P = World.GetEntities().FindPerson(King);
	if (!P || !P->Civilization.IsSet()) { return false; }
	FString Questions;
	for (const TCHAR* D : KingDecisions) { AddQuestion(World, King, D, Out, Questions); }
	if (Out.Questions.Num() == 0) { return false; }
	Out.System = XWText::Str(TEXT("Prompt.Desk.System")) + TEXT("\n\n") + XWText::Str(TEXT("Prompt.Desk.KingRole")) + AnswerLanguageLine();
	Out.User = Persona(World, King, TEXT("Prompt.Desk.KingRole")) + TEXT("\n")
		+ XWText::StrF(TEXT("Prompt.Desk.KingState"), FFormatNamedArguments{ { TEXT("Gold"), XWText::Int(FMath::RoundToInt(XWHoldings::Get(World, FHolder::Treasury(P->Civilization), EYieldType::Gold))) }, { TEXT("Turn"), XWText::Int(World.GetCurrentTurn()) } })
		+ TEXT("\n\n") + DeskRecent(World, P->Civilization)
		+ TEXT("\n") + Questions + TEXT("\n") + XWText::Str(TEXT("Prompt.Desk.Answer"));
	return true;
}

namespace
{
	/** 几个人各一题（本地模型）：人设 + 这一题的候选 */
	bool BuildPeople(const FXWWorld& World, const TArray<FPersonHandle>& People, FName Decision, const TCHAR* RoleKey, int32 TurnFor, FDeskAsk& Out)
	{
		Out = FDeskAsk();
		Out.TurnFor = TurnFor;
		Out.bLocal = true;
		FString Text;
		for (FPersonHandle H : People)
		{
			FString One;
			if (!AddQuestion(World, H, Decision, Out, One)) { continue; }
			Text += Persona(World, H, RoleKey) + TEXT("\n") + One + TEXT("\n");
		}
		if (Out.Questions.Num() == 0) { return false; }
		Out.System = XWText::Str(TEXT("Prompt.Desk.System")) + TEXT("\n\n") + XWText::Str(RoleKey) + AnswerLanguageLine();
		Out.User = Text + XWText::Str(TEXT("Prompt.Desk.Answer"));
		return true;
	}
}

bool BuildGoals(const FXWWorld& World, const TArray<FPersonHandle>& People, int32 TurnFor, FDeskAsk& Out)
{
	return BuildPeople(World, People, GoalDecision, TEXT("Prompt.Desk.GoalRole"), TurnFor, Out);
}

bool BuildMethods(const FXWWorld& World, const TArray<FPersonHandle>& Leaders, int32 TurnFor, FDeskAsk& Out)
{
	return BuildPeople(World, Leaders, TEXT("Errand.Method"), TEXT("Prompt.Desk.MethodRole"), TurnFor, Out);
}

namespace
{
	/** 剧情那一题的决策点名：`Story.<剧情 Id>`（答案键 = 人 + 它） */
	const TCHAR* StoryDecisionPrefix = TEXT("Story.");
}

bool BuildStories(const FXWWorld& World, const TArray<FString>& StoryIds, int32 TurnFor, FDeskAsk& Out)
{
	Out = FDeskAsk();
	Out.TurnFor = TurnFor;
	Out.bLocal = true;
	const int32 Max = FMath::Max(2, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("MaxStoryRoutes"))));
	FString Text;
	for (const FString& Id : StoryIds)
	{
		const FStoryRecord* Record = XWStoryEngine::FindRecord(World, Id);
		const FStoryDef* Story = XWStory::FindStory(Id);
		const FPersonHandle Main = Record && Record->Roles.Num() > 0 ? Record->Roles[0].Person : FPersonHandle();
		if (!Record || !Story || !Record->bAwaitingModel || !World.GetEntities().FindPerson(Main)) { continue; }
		const FStoryBinding Binding = XWStoryEngine::MakeBinding(World, *Record);
		TArray<FStoryRoute> Routes;
		XWStoryEngine::ListRoutes(World, *Story, Binding, Max, Routes);
		if (Routes.Num() < 2) { continue; }
		FString Pages;
		for (const FStoryPage& Page : Story->Pages)
		{
			const FString Speaker = XWStory::GetSpeakerName(World, *Story, Page, Binding);
			const FString Line = XWStory::FormatText(World, Page.Text, Binding);
			if (!Line.IsEmpty()) { Pages += TEXT("> ") + (Speaker.IsEmpty() ? Line : Speaker + XWText::Str(TEXT("Prompt.Desk.Colon")) + Line) + TEXT("\n"); }
		}
		FDeskQuestion& Q = Out.Questions.AddDefaulted_GetRef();
		Q.Decision = FName(*(FString(StoryDecisionPrefix) + Id));
		Q.MaxPicks = 1;
		Out.Actors.Add(Main);
		Text += Persona(World, Main, TEXT("Prompt.Desk.StoryRole")) + TEXT("\n")
			+ XWText::StrF(TEXT("Prompt.Desk.Story"), FFormatNamedArguments{ { TEXT("Q"), XWText::Int(Out.Questions.Num()) }, { TEXT("Turn"), XWText::Int(Record->Turn) },
				{ TEXT("Summary"), FText::FromString(Record->Summary) }, { TEXT("Pages"), FText::FromString(Pages) } }) + TEXT("\n");
		for (int32 I = 0; I < Routes.Num(); ++I)
		{
			TArray<FString> Steps;
			for (int32 S : Routes[I].Path) { Steps.Add(FString::FromInt(S)); }
			Q.Keys.Add(FString::Join(Steps, TEXT(".")));
			Text += XWText::StrF(TEXT("Prompt.Desk.Route"), FFormatNamedArguments{ { TEXT("N"), XWText::Int(I + 1) }, { TEXT("Text"), FText::FromString(Routes[I].Text) } }) + TEXT("\n");
		}
	}
	if (Out.Questions.Num() == 0) { return false; }
	Out.System = XWText::Str(TEXT("Prompt.Desk.System")) + TEXT("\n\n") + XWText::Str(TEXT("Prompt.Desk.StoryRole")) + AnswerLanguageLine();
	Out.User = Text + XWText::Str(TEXT("Prompt.Desk.Answer"));
	return true;
}

bool ParseStoryPick(const FString& PickKey, const TArray<FString>& Values, FString& OutId, TArray<int32>& OutPath)
{
	const FString Marker = FString(TEXT("|")) + StoryDecisionPrefix;
	const int32 At = PickKey.Find(Marker);
	if (At == INDEX_NONE || Values.Num() == 0) { return false; }
	OutId = PickKey.Mid(At + Marker.Len());
	OutPath.Reset();
	TArray<FString> Steps;
	Values[0].ParseIntoArray(Steps, TEXT("."));
	for (const FString& S : Steps) { OutPath.Add(FCString::Atoi(*S)); }
	return !OutId.IsEmpty() && OutPath.Num() > 0;
}

const TCHAR* GetToolName() { return TEXT("pick"); }

FString GetToolDescription() { return XWText::Str(TEXT("Prompt.Desk.Tool")); }

TSharedRef<FJsonObject> GetToolParameters(const FDeskAsk& Ask)
{
	// {"thought": string, "q1": [1 ~ K1 的编号], "q2": [...]}：每题一个字段，题号不用模型写（L8b 手工测：模型把一题的几个选项当成几题）
	const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Required;
	const TSharedRef<FJsonObject> Thought = SchemaOf(TEXT("string"));
	Thought->SetStringField(TEXT("description"), XWText::Str(TEXT("Prompt.Desk.ToolThought")));
	Props->SetObjectField(TEXT("thought"), Thought);
	Required.Add(MakeShared<FJsonValueString>(TEXT("thought")));
	for (int32 I = 0; I < Ask.Questions.Num(); ++I)
	{
		const FDeskQuestion& Q = Ask.Questions[I];
		const TSharedRef<FJsonObject> Item = SchemaOf(TEXT("integer"));
		Item->SetNumberField(TEXT("minimum"), 1);
		Item->SetNumberField(TEXT("maximum"), FMath::Max(1, Q.Keys.Num()));
		const TSharedRef<FJsonObject> List = SchemaOf(TEXT("array"));
		List->SetStringField(TEXT("description"), XWText::StrF(TEXT("Prompt.Desk.ToolQ"), FFormatNamedArguments{ { TEXT("Q"), XWText::Int(I + 1) }, { TEXT("Max"), XWText::Int(Q.Keys.Num()) } }));
		List->SetObjectField(TEXT("items"), Item);
		List->SetNumberField(TEXT("minItems"), 1);
		if (Q.MaxPicks > 0) { List->SetNumberField(TEXT("maxItems"), Q.MaxPicks); }
		Props->SetObjectField(QuestionField(I), List);
		Required.Add(MakeShared<FJsonValueString>(QuestionField(I)));
	}
	return ObjectSchema(Props, Required);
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

FString GetFixMessage(const TArray<FString>& Errors)
{
	return XWText::StrF(TEXT("Prompt.Fix.Message"), FFormatNamedArguments{ { TEXT("Errors"), FText::FromString(FString::Join(Errors, *XWText::Str(TEXT("Prompt.Fix.Sep")))) } });
}

bool Parse(const FDeskAsk& Ask, const FString& ArgumentsJson, FDeskAnswer& Out, TArray<FString>& OutErrors)
{
	Out = FDeskAnswer();
	const TSharedPtr<FJsonObject> Root = ConformJson(*GetToolParameters(Ask), ArgumentsJson, OutErrors);
	if (!Root.IsValid()) { return false; }
	Root->TryGetStringField(TEXT("thought"), Out.Thought);
	for (int32 I = 0; I < Ask.Questions.Num(); ++I)
	{
		const FDeskQuestion& Question = Ask.Questions[I];
		const TArray<TSharedPtr<FJsonValue>>* Choices = nullptr;
		if (!Root->TryGetArrayField(QuestionField(I), Choices)) { continue; }
		TArray<FString> List;
		for (const TSharedPtr<FJsonValue>& C : *Choices)   // 规整层已去掉越界的、截到上限
		{
			const int32 N = (int32)C->AsNumber();
			if (Question.Keys.IsValidIndex(N - 1)) { List.AddUnique(Question.Keys[N - 1]); }
		}
		if (List.Num() > 0) { Out.Picks.Add(XWRules::ModelPickKey(Ask.Actors[I], Question.Decision), MoveTemp(List)); }
	}
	return Out.Picks.Num() > 0;
}

} // namespace XWModelDesk
