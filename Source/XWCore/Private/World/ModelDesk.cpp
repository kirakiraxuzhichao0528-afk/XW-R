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

namespace XWModelDesk
{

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

int32 ParseTier(const FString& ArgumentsJson)
{
	TSharedPtr<FJsonObject> Root;
	int32 Tier = -1;
	if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArgumentsJson), Root) && Root.IsValid()) { Root->TryGetNumberField(TEXT("tier"), Tier); }
	return Tier;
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

TSharedRef<FJsonObject> GetWriteToolParameters()
{
	auto Str = [](const FString& Type) { TSharedRef<FJsonObject> O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), Type); return O; };
	const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	Props->SetObjectField(TEXT("said"), Str(TEXT("string")));
	Props->SetObjectField(TEXT("inner"), Str(TEXT("string")));
	Props->SetObjectField(TEXT("tier"), Str(TEXT("integer")));   // 对话用（L8b-5），奏章不填
	const TSharedRef<FJsonObject> Root = Str(TEXT("object"));
	Root->SetObjectField(TEXT("properties"), Props);
	Root->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("said")), MakeShared<FJsonValueString>(TEXT("inner")) });
	return Root;
}

bool ParseWrite(const FString& ArgumentsJson, FString& OutSaid, FString& OutInner)
{
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArgumentsJson), Root) || !Root.IsValid()) { return false; }
	Root->TryGetStringField(TEXT("said"), OutSaid);
	Root->TryGetStringField(TEXT("inner"), OutInner);
	OutSaid.TrimStartAndEndInline();
	OutInner.TrimStartAndEndInline();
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

TSharedRef<FJsonObject> GetToolParameters()
{
	// {"thought": string, "picks": [{"q": int, "choices": [int]}]}
	auto Str = [](const FString& Type) { TSharedRef<FJsonObject> O = MakeShared<FJsonObject>(); O->SetStringField(TEXT("type"), Type); return O; };
	const TSharedRef<FJsonObject> Choices = Str(TEXT("array"));
	Choices->SetObjectField(TEXT("items"), Str(TEXT("integer")));
	const TSharedRef<FJsonObject> ItemProps = MakeShared<FJsonObject>();
	ItemProps->SetObjectField(TEXT("q"), Str(TEXT("integer")));
	ItemProps->SetObjectField(TEXT("choices"), Choices);
	const TSharedRef<FJsonObject> Item = Str(TEXT("object"));
	Item->SetObjectField(TEXT("properties"), ItemProps);
	Item->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("q")), MakeShared<FJsonValueString>(TEXT("choices")) });
	const TSharedRef<FJsonObject> Picks = Str(TEXT("array"));
	Picks->SetObjectField(TEXT("items"), Item);
	const TSharedRef<FJsonObject> Props = MakeShared<FJsonObject>();
	Props->SetObjectField(TEXT("thought"), Str(TEXT("string")));
	Props->SetObjectField(TEXT("picks"), Picks);
	const TSharedRef<FJsonObject> Root = Str(TEXT("object"));
	Root->SetObjectField(TEXT("properties"), Props);
	Root->SetArrayField(TEXT("required"), { MakeShared<FJsonValueString>(TEXT("picks")) });
	return Root;
}

bool Parse(const FDeskAsk& Ask, const FString& ArgumentsJson, FDeskAnswer& Out)
{
	Out = FDeskAnswer();
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ArgumentsJson), Root) || !Root.IsValid()) { return false; }
	Root->TryGetStringField(TEXT("thought"), Out.Thought);
	const TArray<TSharedPtr<FJsonValue>>* Picks = nullptr;
	if (!Root->TryGetArrayField(TEXT("picks"), Picks)) { return false; }
	for (const TSharedPtr<FJsonValue>& V : *Picks)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		int32 Q = 0;
		const TArray<TSharedPtr<FJsonValue>>* Choices = nullptr;
		if (!O.IsValid() || !O->TryGetNumberField(TEXT("q"), Q) || !Ask.Questions.IsValidIndex(Q - 1) || !O->TryGetArrayField(TEXT("choices"), Choices)) { continue; }
		const FDeskQuestion& Question = Ask.Questions[Q - 1];
		TArray<FString>& List = Out.Picks.FindOrAdd(XWRules::ModelPickKey(Ask.Actors[Q - 1], Question.Decision));
		for (const TSharedPtr<FJsonValue>& C : *Choices)
		{
			const int32 N = (int32)C->AsNumber();
			if (!Question.Keys.IsValidIndex(N - 1) || List.Contains(Question.Keys[N - 1])) { continue; }
			if (Question.MaxPicks > 0 && List.Num() >= Question.MaxPicks) { break; }
			List.Add(Question.Keys[N - 1]);
		}
		if (List.Num() == 0) { Out.Picks.Remove(XWRules::ModelPickKey(Ask.Actors[Q - 1], Question.Decision)); }
	}
	return Out.Picks.Num() > 0;
}

} // namespace XWModelDesk
