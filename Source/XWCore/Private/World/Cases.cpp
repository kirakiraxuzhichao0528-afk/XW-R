// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Cases.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Authority.h"
#include "World/Governor.h"
#include "World/Institutions.h"
#include "World/Network.h"
#include "Core/XWText.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"

namespace XWCases
{

namespace
{
	TArray<FCaseKindDef>& Kinds() { static TArray<FCaseKindDef> A; return A; }
	TArray<FCaseAskDef>& Asks() { static TArray<FCaseAskDef> A; return A; }
	TArray<FCaseActionDef>& Actions() { static TArray<FCaseActionDef> A; return A; }
	bool& ActionsLoaded() { static bool b = false; return b; }
	XWCases::FOwnerDecider& Decider() { static XWCases::FOwnerDecider D = nullptr; return D; }
	XWCases::FCloseListener& CloseListener() { static XWCases::FCloseListener L = nullptr; return L; }

	void LoadActions(TArray<FString>& OutErrors)
	{
		TArray<FCaseActionDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("CaseActions.csv"), { TEXT("Id"), TEXT("Requires"), TEXT("Between") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FCaseActionDef& D = Out.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				D.Requires = XWData::ParseIdCell(T, Row, TEXT("Requires"));
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Between")), D.bBetweenCourts, OutErrors);
				D.DisplayName = XWData::Text(TEXT("CaseActions"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				if (!D.Requires.IsNone() && !XWInstitutions::Find(D.Requires)) { OutErrors.Add(T.Where(Row, TEXT("Requires")) + TEXT(" unknown institution")); }
			}
		}
		Actions() = MoveTemp(Out);
		ActionsLoaded() = true;
	}
	FXWDataTableRegistrar GActions(TEXT("CaseActions"), [](TArray<FString>& OutErrors) { LoadActions(OutErrors); });
	bool& KindsLoaded() { static bool b = false; return b; }
	bool& AsksLoaded() { static bool b = false; return b; }

	void LoadKinds(TArray<FString>& OutErrors)
	{
		TArray<FCaseKindDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("CaseKinds.csv"), { TEXT("Id"), TEXT("Owners"), TEXT("Gate") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FCaseKindDef& D = Out.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				XWData::ParseIdList(T, Row, TEXT("Owners"), D.Owners);
				D.Gate = XWData::ParseIdCell(T, Row, TEXT("Gate"));
				D.DisplayName = XWData::Text(TEXT("CaseKinds"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				for (FName O : D.Owners)
				{
					const FString S = O.ToString();
					if (!S.StartsWith(TEXT("Inst.")) && !S.StartsWith(TEXT("Office.")) && O != FName(TEXT("Subject.Governor")) && O != FName(TEXT("Rule.TopGeneral"))) { OutErrors.Add(T.Where(Row, TEXT("Owners")) + TEXT(" unknown owner ") + S); }
				}
			}
		}
		Kinds() = MoveTemp(Out);
		KindsLoaded() = true;
	}

	void LoadAsks(TArray<FString>& OutErrors)
	{
		TArray<FCaseAskDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("CaseAsks.csv"), { TEXT("Id"), TEXT("ToReport"), TEXT("Default") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FCaseAskDef& D = Out.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("ToReport")), D.bToReport, OutErrors);
				D.Default = XWData::ParseIdCell(T, Row, TEXT("Default"));
				D.DisplayName = XWData::Text(TEXT("CaseAsks"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			}
		}
		Asks() = MoveTemp(Out);
		AsksLoaded() = true;
	}

	FXWDataTableRegistrar GKinds(TEXT("CaseKinds"), [](TArray<FString>& OutErrors) { LoadKinds(OutErrors); });
	FXWDataTableRegistrar GAsks(TEXT("CaseAsks"), [](TArray<FString>& OutErrors) { LoadAsks(OutErrors); });
	FXWTextRefreshRegistrar GText([]()
	{
		for (FCaseKindDef& D : Kinds()) { D.DisplayName = XWData::Text(TEXT("CaseKinds"), D.Id.ToString(), TEXT("Name")); }
		for (FCaseAskDef& D : Asks()) { D.DisplayName = XWData::Text(TEXT("CaseAsks"), D.Id.ToString(), TEXT("Name")); }
		for (FCaseActionDef& D : Actions()) { D.DisplayName = XWData::Text(TEXT("CaseActions"), D.Id.ToString(), TEXT("Name")); }
	});

	/** 主题落在哪座城：主题是城就是它；是人就是他所在的城 */
	FCityHandle CityOf(const FXWWorld& World, const FDocCase& Case)
	{
		if (Case.Subject.Kind == ENetNodeKind::City) { return Case.Subject.AsCity(); }
		if (Case.Subject.Kind == ENetNodeKind::Person) { return World.GetCities().GetCityOf(Case.Subject.AsPerson()); }
		return FCityHandle();
	}

	/** 本国品最高的武官（同品取名单里先的） */
	FPersonHandle TopGeneral(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return FPersonHandle(); }
		FPersonHandle Best;
		int32 BestGrade = MAX_int32;
		for (FPersonHandle H : C->People)
		{
			TArray<const FOfficeDef*> Offices;
			XWOffices::GetOffices(World, H, Offices);
			for (const FOfficeDef* O : Offices)
			{
				if (O->Line == EOfficeLine::Military && O->Grade < BestGrade) { BestGrade = O->Grade; Best = H; }
			}
		}
		return Best;
	}

	bool Accuses(const FDocCase& Case) { return Case.Asks.Contains(FName(TEXT("Ask.Accuse"))); }
}

const TArray<FCaseKindDef>& GetKinds()
{
	if (!KindsLoaded()) { TArray<FString> E; LoadKinds(E); XWData::LogErrors(TEXT("CaseKinds"), E); }
	return Kinds();
}

const FCaseKindDef* FindKind(FName Id)
{
	return GetKinds().FindByPredicate([Id](const FCaseKindDef& D) { return D.Id == Id; });
}

const TArray<FCaseAskDef>& GetAsks()
{
	if (!AsksLoaded()) { TArray<FString> E; LoadAsks(E); XWData::LogErrors(TEXT("CaseAsks"), E); }
	return Asks();
}

const FCaseAskDef* FindAsk(FName Id)
{
	return GetAsks().FindByPredicate([Id](const FCaseAskDef& D) { return D.Id == Id; });
}

FPersonHandle ResolveOwner(const FXWWorld& World, const FDocCase& Case)
{
	const FCaseKindDef* Kind = FindKind(Case.Kind);
	if (!Kind) { return FPersonHandle(); }
	const FPersonHandle King = World.GetRulerOf(Case.Civ);
	const FPersonHandle Accused = Accuses(Case) && Case.Subject.Kind == ENetNodeKind::Person ? Case.Subject.AsPerson() : FPersonHandle();
	auto Ok = [&](FPersonHandle H) { return H.IsSet() && H != King && H != Accused; };
	for (FName O : Kind->Owners)
	{
		const FString S = O.ToString();
		FPersonHandle H;
		if (S.StartsWith(TEXT("Inst."))) { H = XWOffices::GetHead(World, Case.Civ, O); }
		else if (S.StartsWith(TEXT("Office.")))
		{
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Case.Civ, FName(*S.RightChop(7)), Holders);
			for (FPersonHandle X : Holders) { if (Ok(X)) { H = X; break; } }
		}
		else if (O == FName(TEXT("Subject.Governor"))) { H = XWGovernor::GetGovernor(World, CityOf(World, Case)); }
		else if (O == FName(TEXT("Rule.TopGeneral"))) { H = TopGeneral(World, Case.Civ); }
		if (Ok(H)) { return H; }
	}
	return FPersonHandle();
}

int32 File(FXWWorld& World, FMemorial& M, int32 Ref)
{
	const FMemorialCauseDef* Cause = XWMemorials::FindCause(M.Cause);
	if (!Cause || Cause->CaseKind.IsNone() || M.Civ != XWYogStart::FindYogCivilization(World)) { return INDEX_NONE; }   // 只有犹格之国有案
	bool bAllReport = true;
	for (FName A : Cause->Asks) { const FCaseAskDef* D = FindAsk(A); if (!D || !D->bToReport) { bAllReport = false; } }
	if (bAllReport) { return INDEX_NONE; }   // 只有知悉：不进案（并进年报，C2）

	// 主题
	FDocCase Draft;
	Draft.Civ = M.Civ;
	Draft.Kind = Cause->CaseKind == FName(TEXT("FromErrand")) ? FName(TEXT("Case.Court")) : Cause->CaseKind;   // 随差事归回原案：差事还没记原案（C1-6），先归朝政
	const FPersonHandle Who = M.Subject.IsSet() ? M.Subject : M.Author;
	switch (Cause->Subject)
	{
	case ECaseSubject::Person: Draft.Subject = FNetNode::Of(Who); break;
	case ECaseSubject::City:
	{
		FCityHandle City = M.Proposal.TargetCity;
		if (!City.IsSet()) { City = World.GetCities().GetCityOf(Who); }
		Draft.Subject = FNetNode::Of(City);
		break;
	}
	case ECaseSubject::Civ: Draft.Subject = FNetNode::Of(M.Proposal.TargetCiv.IsSet() ? M.Proposal.TargetCiv : M.OnReject.TargetCiv); break;
	case ECaseSubject::Errand: Draft.SubjectRef = Ref; break;
	case ECaseSubject::Scheme: Draft.SubjectRef = M.Scheme != INDEX_NONE ? M.Scheme : Ref; break;
	case ECaseSubject::Institution: Draft.SubjectKey = M.Proposal.Id; break;
	case ECaseSubject::Clique: Draft.Subject = M.Proposal.Slot != INDEX_NONE ? FNetNode::OfOrganization(M.Proposal.Slot) : FNetNode::Of(Who); break;
	default: break;
	}

	// 并卷：同国、同案类、同主题、开着、最近几朝开的
	const int32 CourtNo = XWCourtDay::GetCalendarOfTurn(World, World.GetCurrentTurn()).CourtNo;
	const int32 Window = FMath::Max(1, XWParams::Get<FMemorialParams>().CaseMergeCourts);
	FDocCase* Case = World.Documents.Cases.FindByPredicate([&](const FDocCase& C)
	{
		return C.IsOpen() && C.Civ == Draft.Civ && C.Kind == Draft.Kind && C.Subject == Draft.Subject && C.SubjectRef == Draft.SubjectRef && C.SubjectKey == Draft.SubjectKey && C.Court > CourtNo - Window;
	});
	if (!Case)
	{
		Draft.Court = CourtNo;
		const int32 Thread = XWDocs::OpenCase(World, MoveTemp(Draft));
		Case = XWDocs::FindCaseMutable(World, Thread);
		if (!Case) { return INDEX_NONE; }
	}
	for (FName A : Cause->Asks) { Case->Asks.AddUnique(A); }
	Case->bSudden |= Cause->bSudden;
	Case->Memorials.Add(M.Id);
	Case->Owner = ResolveOwner(World, *Case);
	M.Case = Case->Thread;
	return Case->Thread;
}

void GetOpen(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FDocCase*>& Out)
{
	for (const FDocCase& C : World.Documents.Cases) { if (C.IsOpen() && C.Civ == Civ) { Out.Add(&C); } }
}

namespace
{
	/** 诉求的急缓（数小的在前）：告人、要钱要人、定夺、求情、自保、邀功、试探、知悉 */
	int32 AskRank(const FDocCase& C)
	{
		static const TCHAR* Order[] = { TEXT("Ask.Accuse"), TEXT("Ask.Resources"), TEXT("Ask.Decide"), TEXT("Ask.Plead"), TEXT("Ask.SelfGuard"), TEXT("Ask.Credit"), TEXT("Ask.Probe"), TEXT("Ask.Inform") };
		for (int32 I = 0; I < UE_ARRAY_COUNT(Order); ++I) { if (C.Asks.Contains(FName(Order[I]))) { return I; } }
		return UE_ARRAY_COUNT(Order);
	}

	bool BookBefore(const FDocCase& A, const FDocCase& B)
	{
		if (A.bSudden != B.bSudden) { return A.bSudden; }
		const int32 RA = AskRank(A), RB = AskRank(B);
		if (RA != RB) { return RA < RB; }
		if (A.Memorials.Num() != B.Memorials.Num()) { return A.Memorials.Num() > B.Memorials.Num(); }
		return A.Thread < B.Thread;
	}

	/** 他心里的王（同奏章的意愿：恩 + 0.5 威 − 恨，不算名分） */
	float Will(const FXWWorld& World, FPersonHandle Who, FPersonHandle King)
	{
		const FKingRegard R = XWAuthority::GetRegard(World, Who, King);
		return R.Grace + 0.5f * R.Dread - R.Hate;
	}
}

void PrepareBook(FXWWorld& World, FCivilizationHandle Civ)
{
	const FPersonHandle King = World.GetRulerOf(Civ);
	const FPersonHandle Chamberlain = XWOffices::GetHead(World, Civ, TEXT("Inst.Chamberlain"));
	for (FDocCase& C : World.Documents.Cases)
	{
		if (!C.IsOpen() || C.Civ != Civ) { continue; }
		C.Owner = ResolveOwner(World, C);
		C.Suggest = SuggestFor(World, C);
		// 压下：牵连宫务大臣自己、他又不向着王
		C.bWithheld = Chamberlain.IsSet() && Chamberlain != King && C.Subject == FNetNode::Of(Chamberlain) && Will(World, Chamberlain, King) < 0.0f;
		if (C.bWithheld || !Chamberlain.IsSet() || Chamberlain == King) { continue; }
		// 宫务大臣写一段：几本、负责的是谁、建议怎么办
		FDocument Doc;
		Doc.Kind = TEXT("CaseBrief");
		Doc.Speaker = FNetNode::Of(Chamberlain);
		Doc.Audience.Add(FNetNode::Of(King));
		Doc.Thread = C.Thread;
		FDocFact Fact;
		Fact.Key = TEXT("Count");
		Fact.About = FNetNode::Of(Chamberlain);
		Fact.TrueValue = Fact.StatedValue = (float)C.Memorials.Num();
		Doc.Facts.Add(Fact);
		Doc.Said.Source = EWordingSource::Template;
		Doc.Said.Key = C.Owner.IsSet() ? FName(TEXT("Case.Brief.Said")) : FName(TEXT("Case.Brief.Said.Unowned"));
		FDocArg Kind; Kind.Name = TEXT("Kind"); Kind.Kind = FDocArg::EKind::TextKey; Kind.Key = FName(*FString::Printf(TEXT("CaseKinds.%s.Name"), *C.Kind.ToString()));
		FDocArg Owner; Owner.Name = TEXT("Owner"); Owner.Kind = FDocArg::EKind::Node; Owner.Node = FNetNode::Of(C.Owner);
		FDocArg Act; Act.Name = TEXT("Suggest"); Act.Kind = FDocArg::EKind::TextKey; Act.Key = FName(*FString::Printf(TEXT("Case.Suggest.%s"), *C.Suggest.ToString()));
		Doc.Said.Args = { Kind, Owner, Act };
		C.Brief = XWDocs::Write(World, MoveTemp(Doc));
	}
}

void GetBook(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FDocCase*>& Out)
{
	for (const FDocCase& C : World.Documents.Cases) { if (C.IsOpen() && C.Civ == Civ && !C.bWithheld) { Out.Add(&C); } }
	Out.StableSort([](const FDocCase& A, const FDocCase& B) { return BookBefore(A, B); });
}

const TArray<FCaseActionDef>& GetActions()
{
	if (!ActionsLoaded()) { TArray<FString> E; LoadActions(E); XWData::LogErrors(TEXT("CaseActions"), E); }
	return Actions();
}

const FCaseActionDef* FindAction(FName Id)
{
	return GetActions().FindByPredicate([Id](const FCaseActionDef& D) { return D.Id == Id; });
}

FName SuggestFor(const FXWWorld& World, const FDocCase& Case)
{
	bool bProposal = false;
	for (int32 Id : Case.Memorials) { if (const FMemorial* M = XWMemorials::Find(World, Id); M && M->Proposal.IsSet()) { bProposal = true; } }
	return bProposal ? FName(TEXT("Act.Approve")) : Case.Owner.IsSet() ? FName(TEXT("Act.Delegate")) : FName(TEXT("Act.Ignore"));
}

bool CanHandle(const FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FName Action, FString* OutWhy)
{
	auto No = [OutWhy](const TCHAR* Key) { if (OutWhy) { *OutWhy = XWText::Str(Key); } return false; };
	const FCaseActionDef* A = FindAction(Action);
	if (!A) { return No(TEXT("Command.NoCase")); }
	if (!A->Requires.IsNone() && !XWInstitutions::IsFounded(World, Civ, A->Requires)) { return No(TEXT("Command.CaseActionLocked")); }
	const bool bInCourt = XWCourtDay::IsInCourt(World);
	if (Action == FName(TEXT("Act.ApproveAll"))) { return bInCourt ? true : No(TEXT("Command.CaseNotNow")); }
	const FDocCase* C = XWDocs::FindCase(World, Thread);
	if (!C || !C->IsOpen() || C->Civ != Civ || C->bWithheld) { return No(TEXT("Command.NoCase")); }
	if (!bInCourt && (!C->bSudden || !A->bBetweenCourts)) { return No(TEXT("Command.CaseNotNow")); }
	return true;
}

void Close(FXWWorld& World, int32 Thread, FName Outcome, bool bDefault)
{
	FDocCase* C = XWDocs::FindCaseMutable(World, Thread);
	if (!C || !C->IsOpen()) { return; }
	C->Status = bDefault ? ECaseStatus::Defaulted : ECaseStatus::Decided;
	C->Outcome = Outcome;
	C->ClosedTurn = World.GetCurrentTurn();
	if (!bDefault && CloseListener())
	{
		const FMemorial* First = C->Memorials.Num() > 0 ? XWMemorials::Find(World, C->Memorials[0]) : nullptr;
		CloseListener()(World, First ? First->Cause : NAME_None, Outcome);
	}
}

void SetCloseListener(FCloseListener Listener)
{
	CloseListener() = Listener;
}

int32 CountOpenSudden(const FXWWorld& World, FCivilizationHandle Civ)
{
	int32 N = 0;
	for (const FDocCase& C : World.Documents.Cases) { if (C.IsOpen() && C.Civ == Civ && C.bSudden && !C.bWithheld) { ++N; } }
	return N;
}

void SetOwnerDecider(FOwnerDecider In)
{
	Decider() = In;
}

void OnCourtClosed(FXWWorld& World, FCivilizationHandle Civ)
{
	const FMemorialParams& P = XWParams::Get<FMemorialParams>();
	const FPersonHandle King = World.GetRulerOf(Civ);
	TArray<int32> Threads;
	for (const FDocCase& C : World.Documents.Cases) { if (C.IsOpen() && C.Civ == Civ) { Threads.Add(C.Thread); } }
	for (int32 Thread : Threads)
	{
		const FDocCase* C = XWDocs::FindCase(World, Thread);
		if (!C) { continue; }
		TSet<FName> Defaults;
		for (FName Ask : C->Asks) { if (const FCaseAskDef* D = FindAsk(Ask)) { Defaults.Add(D->Default); } }
		if (Defaults.Contains(FName(TEXT("OwnerDecides"))) && C->Owner.IsSet() && Decider())   // 定夺：负责人照自己的心思办
		{
			Decider()(World, Thread);
			C = XWDocs::FindCase(World, Thread);
			if (!C || !C->IsOpen()) { continue; }
		}
		TArray<FPersonHandle> Authors;
		for (int32 Id : C->Memorials) { if (const FMemorial* M = XWMemorials::Find(World, Id)) { Authors.AddUnique(M->Author); } }
		for (FPersonHandle A : Authors)
		{
			const FPerson* AP = World.GetEntities().FindPerson(A);
			if (!AP || AP->IsMonster() || A == King) { continue; }
			if (Defaults.Contains(FName(TEXT("GraceDown")))) { XWNetwork::Add(World, FNetNode::Of(A), TEXT("Gratitude"), FNetNode::Of(King), -P.CaseIgnoreGraceDown, TEXT("CaseIgnored")); }
			if (Defaults.Contains(FName(TEXT("Stall"))) || Defaults.Contains(FName(TEXT("Resent")))) { XWNetwork::Add(World, FNetNode::Of(A), TEXT("Hatred"), FNetNode::Of(King), P.CaseIgnoreResent, TEXT("CaseIgnored")); }
		}
		const TArray<int32> Ids = C->Memorials;
		for (int32 Id : Ids) { XWMemorials::Lapse(World, Id); }
		Close(World, Thread, TEXT("Act.Ignore"), true);
	}
}

} // namespace XWCases
