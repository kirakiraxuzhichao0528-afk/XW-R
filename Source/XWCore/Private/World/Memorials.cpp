// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Memorials.h"
#include "World/MemorialsShared.h"
#include "World/Modifiers.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Commands.h"

#include "Core/XWLog.h"
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Aging.h"
#include "World/Authority.h"
#include "World/Factions.h"
#include "World/Policies.h"
#include "World/Holdings.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/CityPlans.h"
#include "Entity/SequenceTable.h"
#include "World/Disasters.h"
#include "World/Chronicle.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Cases.h"
#include "World/Captives.h"
#include "World/Diplomacy.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "World/Relations.h"
#include "Entity/LifeStage.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Serenity.h"
#include "World/WorldEvents.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"

const TCHAR* GetMemorialFormId(EMemorialForm Form)
{
	switch (Form)
	{
	case EMemorialForm::Report:     return TEXT("Report");
	case EMemorialForm::Request:    return TEXT("Request");
	case EMemorialForm::Proposal:   return TEXT("Proposal");
	case EMemorialForm::Impeach:    return TEXT("Impeach");
	case EMemorialForm::Petition:   return TEXT("Petition");
	case EMemorialForm::Memo:       return TEXT("Memo");
	case EMemorialForm::Confession: return TEXT("Confession");
	default:                        return TEXT("?");
	}
}

const TCHAR* GetMemorialStatusId(EMemorialStatus Status)
{
	switch (Status)
	{
	case EMemorialStatus::Pending:    return TEXT("Pending");
	case EMemorialStatus::Held:       return TEXT("Held");
	case EMemorialStatus::Done:       return TEXT("Done");
	case EMemorialStatus::Suppressed: return TEXT("Suppressed");
	case EMemorialStatus::Expired:    return TEXT("Expired");
	default:                          return TEXT("?");
	}
}

const TCHAR* GetCaseSubjectId(ECaseSubject Subject)
{
	switch (Subject)
	{
	case ECaseSubject::None: return TEXT("None");
	case ECaseSubject::Person: return TEXT("Person");
	case ECaseSubject::City: return TEXT("City");
	case ECaseSubject::Civ: return TEXT("Civ");
	case ECaseSubject::Errand: return TEXT("Errand");
	case ECaseSubject::Scheme: return TEXT("Scheme");
	case ECaseSubject::Institution: return TEXT("Institution");
	case ECaseSubject::Clique: return TEXT("Clique");
	default: return TEXT("Unknown");
	}
}

const TCHAR* GetMemorialVerdictId(EMemorialVerdict Verdict)
{
	switch (Verdict)
	{
	case EMemorialVerdict::Approve: return TEXT("Approve");
	case EMemorialVerdict::Reject:  return TEXT("Reject");
	case EMemorialVerdict::Amend:   return TEXT("Amend");
	case EMemorialVerdict::Hold:    return TEXT("Hold");
	case EMemorialVerdict::Read:    return TEXT("Read");
	default:                        return TEXT("?");
	}
}

namespace XWMemorials
{
using namespace Shared;

namespace
{
	// --- 事由表 -------------------------------------------------------------------

	TArray<FMemorialCauseDef>& CauseStorage() { static TArray<FMemorialCauseDef> List; return List; }
	bool& CausesLoaded() { static bool bValue = false; return bValue; }

	void LoadCauses(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Form"), TEXT("Urgent"), TEXT("Turns"), TEXT("Badness"), TEXT("Group"), TEXT("ReadOnly"), TEXT("AI"), TEXT("CaseKind"), TEXT("Asks"), TEXT("Subject"), TEXT("Sudden") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("MemorialCauses.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FMemorialCauseDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FMemorialCauseDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Out.ContainsByPredicate([&D](const FMemorialCauseDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); }
			XWData::ParseEnumCell(T, Row, TEXT("Form"), &GetMemorialFormId, D.Form, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Urgent")), D.bUrgent, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Turns")), D.Turns, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Badness")), D.Badness, OutErrors);
			D.Group = XWData::ParseIdCell(T, Row, TEXT("Group"));
			XWData::ParseBoolCell(T, Row, C(TEXT("ReadOnly")), D.bReadOnly, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("AI")), D.bAI, OutErrors);
			D.CaseKind = XWData::ParseIdCell(T, Row, TEXT("CaseKind"));   // 案
			XWData::ParseIdList(T, Row, TEXT("Asks"), D.Asks);
			XWData::ParseEnumCell(T, Row, TEXT("Subject"), &GetCaseSubjectId, D.Subject, OutErrors, true, ECaseSubject::None);
			XWData::ParseBoolCell(T, Row, C(TEXT("Sudden")), D.bSudden, OutErrors);
			if (!D.CaseKind.IsNone() && D.CaseKind != FName(TEXT("FromErrand")) && !XWCases::FindKind(D.CaseKind)) { OutErrors.Add(T.Where(Row, TEXT("CaseKind")) + TEXT(" unknown case kind")); }
			for (FName A : D.Asks) { if (!XWCases::FindAsk(A)) { OutErrors.Add(T.Where(Row, TEXT("Asks")) + TEXT(" unknown ask ") + A.ToString()); } }
			if (!D.CaseKind.IsNone() && D.Asks.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Asks")) + TEXT(" must not be empty when CaseKind is set")); }
			if (D.Group.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Group")) + TEXT(" must not be empty")); }
			// 措辞模板：说出口的那一句必须有（心声缺了就不显示）
			if (!D.Id.IsNone() && !XWText::Has(*FString::Printf(TEXT("Memo.%s.Said"), *D.Id.ToString()))) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" has no text Memo.<Id>.Said")); }
			if (OutErrors.Num() == Before) { Out.Add(MoveTemp(D)); }
		}
		CauseStorage() = MoveTemp(Out);
		CausesLoaded() = true;
	}

	FXWDataTableRegistrar GCauseTable(TEXT("MemorialCauses"), [](TArray<FString>& OutErrors) { LoadCauses(OutErrors); });

	/** 每一国的王都收（L8c5）：有王的国各看一遍 */
	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs) { if (World.GetRulerOf(Civ).IsSet()) { OnEventFor(World, Civ, Event); } }
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr);
}

// --- 查询 -------------------------------------------------------------------------

const FMemorialCauseDef* FindCause(FName Id)
{
	if (!CausesLoaded()) { TArray<FString> Errors; LoadCauses(Errors); XWData::LogErrors(TEXT("MemorialCauses"), Errors); }
	return CauseStorage().FindByPredicate([Id](const FMemorialCauseDef& D) { return D.Id == Id; });
}

void GetPending(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FMemorial*>& Out)
{
	for (const FMemorial& M : World.Memorials.List)
	{
		if (M.Civ == Civ && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held)) { Out.Add(&M); }
	}
}

const FMemorial* Find(const FXWWorld& World, int32 Id)
{
	return World.Memorials.List.FindByPredicate([Id](const FMemorial& M) { return M.Id == Id; });
}

int32 CountBlocking(const FXWWorld& World, FCivilizationHandle Civ)
{
	if (Civ.IsSet() && Civ == XWYogStart::FindYogCivilization(World)) { return XWCases::CountOpenSudden(World, Civ); }   // 犹格之国：突发的案处理完才能结束这一年
	int32 N = 0;
	for (const FMemorial& M : World.Memorials.List)
	{
		if (M.Civ == Civ && M.bUrgent && M.Status == EMemorialStatus::Pending && !GetDelegateFor(World, M).IsSet()) { ++N; }
	}
	return N;
}

FString RenderSaid(const FXWWorld& World, const FMemorial& M)
{
	const FDocument* Doc = XWDocs::Find(World, M.Document);
	return Doc ? XWDocs::RenderSaid(World, *Doc) : FString();
}

FString RenderInner(const FXWWorld& World, const FMemorial& M)
{
	const FDocument* Doc = XWDocs::Find(World, M.Document);
	if (!Doc) { return FString(); }
	FString Inner = XWDocs::RenderInner(World, *Doc);
	if (Doc->Editor.IsSet() && Doc->EditorInner.IsSet())   // 被改的：改的人的心声也看得到
	{
		FDocument EditorView = *Doc;
		EditorView.Speaker = FNetNode::Of(Doc->Editor);
		EditorView.Inner = Doc->EditorInner;
		EditorView.Parent = INDEX_NONE;
		Inner += TEXT(" / ") + XWDocs::RenderInner(World, EditorView);
	}
	return Inner;
}

bool IsTruthful(const FXWWorld& World, const FMemorial& M)
{
	const FDocument* Doc = XWDocs::Find(World, M.Document);
	return !Doc || XWDocs::IsTruthful(*Doc);
}

// --- 朱批 -------------------------------------------------------------------------

bool CanRescript(const FXWWorld& World, FCivilizationHandle Civ, int32 Id, EMemorialVerdict Verdict, FString* OutWhy)
{
	const FMemorial* M = Find(World, Id);
	auto Why = [OutWhy](const TCHAR* Key) { if (OutWhy) { *OutWhy = XWText::Str(Key); } return false; };
	if (!M || M->Civ != Civ || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { return Why(TEXT("Command.NoMemorial")); }
	const FMemorialCauseDef* Cause = FindCause(M->Cause);
	const bool bReadOnly = Cause && Cause->bReadOnly;
	if (Verdict == EMemorialVerdict::Hold) { return true; }
	if (bReadOnly && Verdict != EMemorialVerdict::Read) { return Why(TEXT("Command.MemorialReadOnly")); }
	if (!bReadOnly && Verdict == EMemorialVerdict::Read) { return Why(TEXT("Command.MemorialNeedsVerdict")); }
	if (Verdict == EMemorialVerdict::Amend && M->Bundle.Num() > 0) { return Why(TEXT("Command.MemorialNoProposal")); }   // 谋划的献策：只准、驳、留中，不改
	if ((Verdict == EMemorialVerdict::Approve || Verdict == EMemorialVerdict::Amend) && !M->Proposal.IsSet() && M->Bundle.Num() == 0 && M->Cause != TEXT("SacrificePlea")) { return Why(TEXT("Command.MemorialNoProposal")); }   // 求情：准了就是不献，没有要下的令
	return true;
}

bool GetProposal(const FXWWorld& World, int32 Id, EMemorialVerdict Verdict, FXWCommand& Out)
{
	const FMemorial* M = Find(World, Id);
	if (!M) { return false; }
	static const FMemorialProposal None;
	const FMemorialProposal& P = Verdict == EMemorialVerdict::Reject ? M->OnReject : (Verdict == EMemorialVerdict::Approve || Verdict == EMemorialVerdict::Amend ? M->Proposal : None);
	if (!P.IsSet()) { return false; }
	Out = FXWCommand();
	Out.Verb = P.Verb;
	Out.Id = P.Id;
	Out.Target = P.Target;
	Out.Actor = P.Actor;
	Out.People = P.People;
	Out.TargetCiv = P.TargetCiv;
	Out.TargetCity = P.TargetCity;
	Out.bFlag = P.bFlag;
	Out.Amount = P.Amount;
	Out.Slot = P.Slot;
	Out.Ids = P.Ids;
	Out.Case = M->Case;   // 差事禀报归回这一卷
	const bool bPlayer = World.IsPlayerControlled(M->Civ);   // 别国的王批的：以那一国的王的名义、来源规则兜底
	Out.Issuer = bPlayer ? World.GetProtagonist() : World.GetRulerOf(M->Civ);
	Out.Source = bPlayer ? ECommandSource::Player : ECommandSource::Rule;
	Out.bRescripted = true;
	return true;
}

int32 SubmitSchemeAdvice(FXWWorld& World, int32 Scheme, FPersonHandle Author, const TArray<FXWCommand>& Edicts)
{
	const FScheme* S = World.Edicts.Schemes.FindByPredicate([Scheme](const FScheme& X) { return X.Id == Scheme; });
	if (!S || Edicts.Num() == 0 || HasOpenAdvice(World, Scheme)) { return INDEX_NONE; }
	FDraft D;
	D.Cause = TEXT("SchemeAdvice");
	D.Author = Author.IsSet() ? Author : Minister(World, S->Civ);
	D.Scheme = Scheme;
	D.bNoLie = true;
	FString Names;
	for (const FXWCommand& C : Edicts)
	{
		D.Bundle.Add(XWCommand::ToJson(World, C));
		const FEdictDef* Def = C.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(C.Id) : XWEdicts::FindByVerb(C.Verb);
		Names += (Names.IsEmpty() ? FString() : XWText::Str(TEXT("Common.ListSep"))) + (Def ? Def->DisplayName : FString(GetCommandVerbId(C.Verb)));
	}
	D.Args.Add(RawArg(TEXT("Goal"), XWData::Text(TEXT("SchemeGoals"), S->Goal.ToString(), TEXT("Name"))));
	D.Args.Add(NodeArg(TEXT("Target"), S->Target));
	D.Args.Add(RawArg(TEXT("Edicts"), Names));
	return Submit(World, D);
}

int32 SubmitCaseDraft(FXWWorld& World, int32 Thread, FPersonHandle Author, const TArray<FXWCommand>& Edicts)
{
	const FDocCase* Case = XWDocs::FindCase(World, Thread);
	if (!Case || !Case->IsOpen() || Edicts.Num() == 0 || !Author.IsSet()) { return INDEX_NONE; }
	FDraft D;
	D.Cause = TEXT("DraftOrder");
	D.Author = Author;
	D.bNoLie = true;
	D.Case = Thread;
	FString Names;
	for (const FXWCommand& C : Edicts)
	{
		D.Bundle.Add(XWCommand::ToJson(World, C));
		const FEdictDef* Def = C.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(C.Id) : XWEdicts::FindByVerb(C.Verb);
		Names += (Names.IsEmpty() ? FString() : XWText::Str(TEXT("Common.ListSep"))) + (Def ? Def->DisplayName : FString(GetCommandVerbId(C.Verb)));
	}
	D.Args.Add(RawArg(TEXT("Kind"), XWData::Text(TEXT("CaseKinds"), Case->Kind.ToString(), TEXT("Name"))));
	D.Args.Add(RawArg(TEXT("Edicts"), Names));
	return Submit(World, D);
}

namespace
{
	/** 给敕令的「改」查这一本：敕令那一层不往上调奏章 */
	XWEdicts::FAmendTarget LookupForAmend(const FXWWorld& World, int32 Id, FCivilizationHandle Civ)
	{
		XWEdicts::FAmendTarget T;
		const FMemorial* M = Find(World, Id);
		if (!M || M->Civ != Civ || M->Case == INDEX_NONE || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held))
		{
			UE_LOG(LogXWCore, Log, TEXT("[XW.Memorials] amend lookup %d refused: found %d, civ match %d, case %d, status %s"), Id, M ? 1 : 0, M && M->Civ == Civ ? 1 : 0, M ? M->Case : INDEX_NONE, M ? GetMemorialStatusId(M->Status) : TEXT("-"));
			return T;
		}
		T.Case = M->Case;
		T.Cause = M->Cause;
		if (M->Bundle.Num() == 0 && M->Proposal.Verb == ECommandVerb::IssueEdict) { T.ProposalEdict = M->Proposal.Id; }
		else if (M->Bundle.Num() == 0 && M->Proposal.IsSet()) { if (const FEdictDef* E = XWEdicts::FindByVerb(M->Proposal.Verb)) { T.ProposalEdict = E->Id; } }   // 包原指令的敕令（荐人的任命官职等）
		return T;
	}

	struct FAmendRegistrar { FAmendRegistrar() { XWEdicts::SetAmendHooks(&LookupForAmend, &XWMemorials::NoteAmended); } } GAmendHooks;
}

void NoteAmended(FXWWorld& World, int32 Id, FPersonHandle By)
{
	const FMemorial* M = Find(World, Id);
	if (!M) { return; }
	const int32 Thread = M->Case;
	Rescript(World, Id, EMemorialVerdict::Amend, By, true);
	if (Thread != INDEX_NONE) { XWCases::CloseIfDone(World, Thread, TEXT("Act.Amend")); }
}

bool HasOpenAdvice(const FXWWorld& World, int32 Scheme)
{
	return World.Memorials.List.ContainsByPredicate([Scheme](const FMemorial& M)
		{ return M.Scheme == Scheme && M.Cause == TEXT("SchemeAdvice") && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held); });
}

bool GetBundle(const FXWWorld& World, int32 Id, TArray<FXWCommand>& Out)
{
	Out.Reset();
	const FMemorial* M = Find(World, Id);
	if (!M || M->Bundle.Num() == 0) { return false; }
	const bool bPlayer = World.IsPlayerControlled(M->Civ);
	for (const FString& Json : M->Bundle)
	{
		FXWCommand C;
		FString Error;
		if (!XWCommand::FromJson(World, Json, C, Error)) { continue; }   // 对象没了（人死了、城没了）：这一道跳过
		C.Issuer = bPlayer && World.GetProtagonist().IsSet() ? World.GetProtagonist() : World.GetRulerOf(M->Civ);
		C.Source = bPlayer ? ECommandSource::Player : ECommandSource::Rule;
		C.Scheme = M->Scheme;   // 挂在这桩谋划下
		C.bRescripted = false;   // 每道照常下：路是 Edict 的占这次临世的次数
		Out.Add(MoveTemp(C));
	}
	return Out.Num() > 0;
}

void Rescript(FXWWorld& World, int32 Id, EMemorialVerdict Verdict, FPersonHandle By, bool bProposalWorks)
{
	FMemorial* M = FindMutable(World, Id);
	if (!M) { return; }
	const FMemorialParams& P = Params();
	const FPersonHandle King = World.GetRulerOf(M->Civ);
	const bool bDelegate = By.IsSet() && By != King;
	if (Verdict == EMemorialVerdict::Hold)
	{
		if (bDelegate) { M->Status = EMemorialStatus::Suppressed; M->Holder = By; return; }   // 代批的人压下：王看不到
		M->Status = EMemorialStatus::Held;
		if (M->HeldSince == INDEX_NONE) { M->HeldSince = M->Turn; }
		return;
	}
	const FNetNode Author = FNetNode::Of(M->Author);
	const bool bAlive = Alive(World, M->Author) != nullptr;
	switch (Verdict)
	{
	case EMemorialVerdict::Approve: if (bAlive) { XWNetwork::Add(World, Author, TEXT("Gratitude"), FNetNode::Of(King), P.ApproveGratitude, TEXT("MemorialApproved")); } break;
	case EMemorialVerdict::Amend:   if (bAlive) { XWNetwork::Add(World, Author, TEXT("Affection"), FNetNode::Of(King), -P.AmendAffection, TEXT("MemorialAmended")); } break;
	case EMemorialVerdict::Read:    if (bAlive) { XWNetwork::Add(World, Author, TEXT("Affection"), FNetNode::Of(King), P.ReadAffection, TEXT("MemorialRead")); } break;
	case EMemorialVerdict::Reject:   // 驳得有理不失恩：不实、或提议过不了检查
		if (bAlive && IsTruthful(World, *M) && (!M->Proposal.IsSet() || bProposalWorks) && !M->OnReject.IsSet())
		{
			Disappoint(World, *M, P.RejectAffection, P.RejectRespect, TEXT("MemorialRejected"));
		}
		break;
	default: break;
	}
	M->Status = EMemorialStatus::Done;
	M->Verdict = Verdict;
	if (M->Cause == TEXT("FactionPetition")) { XWFactions::OnPetitionAnswered(World, M->Proposal.Slot, Verdict == EMemorialVerdict::Approve || Verdict == EMemorialVerdict::Amend); }   // 联名上书
	if (M->Cause == TEXT("MarriagePlea") && Verdict == EMemorialVerdict::Reject && M->Proposal.TargetCiv.IsSet())   // 驳了和亲：那国对本国态度 −，来书了结
	{
		XWRelations::AddOpinion(World, M->Proposal.TargetCiv, M->Civ, EOpinionSource::RejectedDemand, -P.MarriageSnub);
		XWPacts::ClearMarriageOffer(World, M->Proposal.TargetCiv, M->Civ);
	}
	if (bDelegate && bAlive && M->Author != By)   // 代批揽权：上奏的人对代批的人尊敬 +（同一人一年最多几次）
	{
		int32& N = World.Memorials.SwayThisYear.FindOrAdd(M->Author);
		if (N < P.SwayPerYear) { ++N; XWNetwork::Add(World, Author, TEXT("Respect"), FNetNode::Of(By), P.SwayRespect, TEXT("DelegateRescript")); }
	}
	FWorldEvent E;
	E.Kind = EWorldEventKind::MemorialRescripted;
	E.Civ = M->Civ;
	E.Person = M->Author;
	E.Other = By;
	E.Id = M->Cause;
	E.Count = M->Id;
	E.Amount = static_cast<float>(Verdict);
	XWEvents::Note(World, MoveTemp(E));
}

bool ReadInner(FXWWorld& World, int32 Id)
{
	FMemorial* M = FindMutable(World, Id);
	if (!M) { return false; }
	const FPersonHandle King = World.GetRulerOf(M->Civ);
	M->bInnerRead = true;
	XWDocs::MarkSeen(World, M->Document, FNetNode::Of(King));
	if (!IsTruthful(World, *M))   // 用心声看穿了一本不实的奏章（星位图「王的耳目」的灵感听它）
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::MemorialSeenThrough;
		E.Civ = M->Civ;
		E.Person = M->Author;
		E.Count = M->Id;
		XWEvents::Note(World, MoveTemp(E));
	}
	return true;
}

// --- 代批 -------------------------------------------------------------------------

bool CanDelegate(const FXWWorld& World, FCivilizationHandle Civ, FName Group, FPersonHandle Person, FString* OutWhy)
{
	const bool bKnownGroup = CauseStorage().ContainsByPredicate([Group](const FMemorialCauseDef& D) { return D.Group == Group; }) || (FindCause(TEXT("ErrandProgress")) && CauseStorage().ContainsByPredicate([Group](const FMemorialCauseDef& D) { return D.Group == Group; }));
	if (!bKnownGroup) { if (OutWhy) { *OutWhy = XWText::Str(TEXT("Command.NoMemorialGroup")); } return false; }
	if (!Person.IsSet()) { return true; }   // 收回
	const FPerson* P = Alive(World, Person);
	if (!P || P->Civilization != Civ || P->bProtagonist || Person != XWOffices::GetHead(World, Civ, TEXT("Inst.Chamberlain")))   // 只能交给宫务大臣府办事的人
	{
		if (OutWhy) { *OutWhy = XWText::Str(TEXT("Command.BadDelegate")); }
		return false;
	}
	return true;
}

void SetDelegate(FXWWorld& World, FName Group, FPersonHandle Person)
{
	if (Person.IsSet()) { World.Memorials.Delegates.Add(Group, Person); }
	else { World.Memorials.Delegates.Remove(Group); }
}

FPersonHandle GetDelegateFor(const FXWWorld& World, const FMemorial& M)
{
	const FMemorialCauseDef* Cause = FindCause(M.Cause);
	const FPersonHandle* D = Cause ? World.Memorials.Delegates.Find(Cause->Group) : nullptr;
	const FPerson* P = D ? Alive(World, *D) : nullptr;
	return P && P->Civilization == M.Civ ? *D : FPersonHandle();   // 代批只有玩家设（别国的王自己批）
}

EMemorialVerdict DecideDelegated(const FXWWorld& World, const FMemorial& M, FPersonHandle Delegate, bool bProposalWorks)
{
	auto Close = [&](FPersonHandle H)   // 他自己、他在乎的人（好感 ≥ 40、恋人、配偶、结义）
	{
		if (!H.IsSet()) { return false; }
		if (H == Delegate) { return true; }
		const FRelationTie* T = XWNetwork::FindTie(World, FNetNode::Of(Delegate), FNetNode::Of(H));
		return T && (T->Get(TEXT("Affection")) >= XWParams::Get<FMemorialParams>().DelegateCloseAffection || T->HasLabel(TEXT("Lover")) || T->HasLabel(TEXT("Spouse")) || T->HasLabel(TEXT("SwornSibling")));
	};
	if ((M.Form == EMemorialForm::Impeach || M.Form == EMemorialForm::Confession) && Close(M.Subject)) { return EMemorialVerdict::Hold; }   // 揭他或他亲友的事：压下
	const FMemorialCauseDef* Cause = FindCause(M.Cause);
	if (Cause && Cause->bReadOnly) { return EMemorialVerdict::Read; }
	if (!M.Proposal.IsSet()) { return EMemorialVerdict::Read; }
	if (bProposalWorks && (Close(M.Proposal.Target) || Close(M.Author))) { return EMemorialVerdict::Approve; }   // 对他、他在乎的人有利就准
	return bProposalWorks ? EMemorialVerdict::Approve : EMemorialVerdict::Reject;   // 其余照准（不实的也照准不驳）
}

// --- 回合结束、年头 -----------------------------------------------------------------

void Lapse(FXWWorld& World, int32 Id)
{
	FMemorial* M = FindMutable(World, Id);
	if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { return; }
	M->Status = EMemorialStatus::Expired;
	if (M->Cause == TEXT("FactionPetition")) { XWFactions::OnPetitionAnswered(World, M->Proposal.Slot, false); }   // 联名上书没人理：反扑
}

void TickTurn(FXWWorld& World)
{
	const FCivilizationHandle Civ = PlayerCiv(World);
	const FMemorialParams& P = Params();
	const int32 Turn = World.GetCurrentTurn();
	const int32 Year = FMath::Max(1, World.AgingParams.TurnsPerYear);
	if (Civ.IsSet()) { CollectLetters(World, Civ); }
	for (FMemorial& M : World.Memorials.List)   // 每一国的都到期、留中（L8c5）
	{
		if ((M.Status != EMemorialStatus::Pending && M.Status != EMemorialStatus::Held)) { continue; }
		if (M.Case != INDEX_NONE) { continue; }   // 进了案的等临世或当场处理，不按奏章的期限过期、不留中失望
		if (M.Deadline > 0 && Turn >= M.Deadline)   // 过期：按「驳得没理」算一次
		{
			M.Status = EMemorialStatus::Expired;
			if (M.OnReject.IsSet() || !M.Proposal.IsSet() || IsTruthful(World, M)) { Disappoint(World, M, P.RejectAffection, P.RejectRespect, TEXT("MemorialExpired")); }
			if (M.Cause == TEXT("FactionPetition")) { XWFactions::OnPetitionAnswered(World, M.Proposal.Slot, false); }   // 联名上书过期：反扑
			continue;
		}
		const int32 Since = M.HeldSince != INDEX_NONE ? M.HeldSince : M.Turn;   // 不批就是留中
		const int32 Held = Turn - Since;
		if (Held == P.HoldTurns || (Held > P.HoldTurns && (Held - P.HoldTurns) % Year == 0)) { Disappoint(World, M, P.HoldAffection, 0.0f, TEXT("MemorialHeld")); }
	}
}

namespace
{
	void TickYearFor(FXWWorld& World, FCivilizationHandle Civ);
}

void TickYear(FXWWorld& World)
{
	World.Memorials.SwayThisYear.Reset();
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs) { if (World.GetRulerOf(Civ).IsSet()) { TickYearFor(World, Civ); } }   // 每一国的王都收（L8c5）
}

namespace
{
/** 年终：本国两个人互为恋人、都还没成婚，求王赐婚 */
void LoversYear(FXWWorld& World, FCivilizationHandle Civ, const FCivilization* CivData, FPersonHandle King)
{
	for (FPersonHandle A : CivData->People)
	{
		const FRelationBook* Book = Alive(World, A) ? XWNetwork::FindBook(World, FNetNode::Of(A)) : nullptr;
		if (!Book || A == King || Book->Ties.ContainsByPredicate([](const FRelationTie& T) { return T.HasLabel(TEXT("Spouse")); })) { continue; }
		for (const FRelationTie& T : Book->Ties)
		{
			const FPersonHandle B = T.Target.AsPerson();
			const FPerson* BP = Alive(World, B);
			if (!T.HasLabel(TEXT("Lover")) || !BP || BP->Civilization != Civ || B == King || !(A < B)) { continue; }
			const FRelationBook* BBook = XWNetwork::FindBook(World, FNetNode::Of(B));
			if (BBook && BBook->Ties.ContainsByPredicate([](const FRelationTie& X) { return X.HasLabel(TEXT("Spouse")); })) { continue; }
			if (FName Why; !XWFamily::CanMarry(World, A, B, &Why))   // 和赐婚同一套检查：近亲、未成年、婚俗不许的不递（不然准了也下不成）
			{
				UE_LOG(LogXWCore, Verbose, TEXT("[XW.Memorials] marriage petition skipped: %s + %s (%s)"), *World.GetEntities().FindPerson(A)->Name, *BP->Name, *Why.ToString());
				continue;
			}
			if (HasOpen(World, TEXT("Marriage"), A, B)) { continue; }
			FDraft D;
			D.Cause = TEXT("Marriage");
			D.Author = A;
			D.Subject = B;
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(B)));
			D.Proposal.Verb = ECommandVerb::ArrangeMarriage;
			D.Proposal.Target = A;
			D.Proposal.Actor = A;
			D.Proposal.People.Add(B);
			TrySubmit(World, MoveTemp(D));
		}
	}
}

/** 年终：官员请安、弹劾 */
void OfficialsYear(FXWWorld& World, FCivilizationHandle Civ, const FCivilization* CivData, FPersonHandle King, const FMemorialParams& P)
{
	TArray<FPersonHandle> Officials;
	for (FPersonHandle H : CivData->People)
	{
		if (H != King && Alive(World, H) && XWOffices::GetOffice(World, H)) { Officials.Add(H); }
	}
	for (FPersonHandle A : Officials)
	{
		const FKingRegard R = XWAuthority::GetRegard(World, A, King);
		if (R.Grace < P.GreetingGraceBelow)   // 恩低的更爱写表讨好
		{
			FDraft D;
			D.Cause = TEXT("Greeting");
			D.Author = A;
			TrySubmit(World, MoveTemp(D));
		}
		for (FPersonHandle B : Officials)   // 弹劾：恨同僚，或握着他的把柄，或嫉妒情敌
		{
			if (A == B) { continue; }
			const float Grudge = XWNetwork::Get(World, FNetNode::Of(A), TEXT("Hatred"), FNetNode::Of(B));
			const float Line = P.ImpeachGrudge * FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(Civ), TEXT("ImpeachLinePct")).Percent / 100.0f) - (XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("AimRevenge"), FNetNode::Of(B)) ? P.GoalRevengeImpeach : 0.0f);   // 复仇对着他：线降一截
			if (Grudge < Line && !XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("Leverage"), FNetNode::Of(B)) && !XWRomance::IsJealousEnough(World, A, B)) { continue; }
			if (HasOpen(World, TEXT("Impeach"), A, B) || !CanImpeach(World, Civ, A, B)) { continue; }
			FDraft D;
			D.Cause = TEXT("Impeach");
			D.Author = A;
			D.Subject = B;
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(B)));
			D.Proposal = EdictProposal(TEXT("Demote"), B);
			TrySubmit(World, MoveTemp(D));
			break;   // 一年弹劾一个
		}
	}
}

void TickYearFor(FXWWorld& World, FCivilizationHandle Civ)
{
	SecondBatchYear(World, Civ);   // 先判（动乱要比去年的民心档，年终奏报下面会把去年的换成今年的）
	const FMemorialParams& P = Params();
	const FPersonHandle King = World.GetRulerOf(Civ);
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData) { return; }

	// 年终奏报：每座城的城主一本，只报过线的变化（人口、民心档、城主换人）
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle CH : Cities)
	{
		const FCity* City = World.GetCities().Find(CH);
		if (!City) { continue; }
		FCityYearSnapshot Now;
		Now.Population = City->GetPopulation();
		Now.Morale = static_cast<uint8>(XWSerenity::ComputeCityMorale(CH, World).Level);
		Now.Governor = XWGovernor::GetGovernor(World, *City);
		if (const FCityYearSnapshot* Last = World.Memorials.LastYear.Find(CH); Last && Now.Governor.IsSet() && Now.Governor != King)
		{
			const int32 Delta = Now.Population - Last->Population;
			const bool bPop = Last->Population > 0 && FMath::Abs(static_cast<float>(Delta)) >= P.YearChangeShare * Last->Population;
			if (bPop || Now.Morale != Last->Morale || Now.Governor != Last->Governor)
			{
				FDraft D;
				D.Cause = TEXT("YearReport");
				D.Author = Now.Governor;
				D.Subject = Now.Governor;
				D.Amount = static_cast<float>(Delta);
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Args.Add(NumArg(TEXT("Population"), static_cast<float>(Now.Population)));
				D.Args.Add(RawArg(TEXT("Morale"), GetSerenityLevelName(static_cast<ESerenityLevel>(Now.Morale))));
				TrySubmit(World, MoveTemp(D));
			}
		}
		if (const FCityYearSnapshot* Old = World.Memorials.LastYear.Find(CH)) { Now.CultPct = Old->CultPct; }   // 外神信众占比由第二批事由记
		World.Memorials.LastYear.Add(CH, Now);

		// 请愿：民心跌到不安以下，城里推一个人出来
		if (Now.Morale >= static_cast<uint8>(ESerenityLevel::Uneasy))
		{
			for (FPersonHandle H : City->Citizens)
			{
				if (H == Now.Governor || H == King || !Alive(World, H)) { continue; }
				FDraft D;
				D.Cause = TEXT("Petition");
				D.Author = H;
				D.Subject = Now.Governor;
				D.Amount = static_cast<float>(Now.Morale);
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Proposal = EdictProposal(TEXT("Amnesty"), FPersonHandle());
				if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
				break;
			}
		}
	}

	// 官员：请安、弹劾（没有告老：本作求突破延寿）
	OfficialsYear(World, Civ, CivData, King, P);

	// 情爱：本国两个人互为恋人、都还没成婚，求王赐婚
	LoversYear(World, Civ, CivData, King);

	FirstBatchYear(World, Civ);
}
}

} // namespace XWMemorials
