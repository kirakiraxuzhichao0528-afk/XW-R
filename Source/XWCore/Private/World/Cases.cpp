// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Cases.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Governor.h"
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

} // namespace XWCases
