// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Cases.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Errands.h"
#include "World/Factions.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "Entity/LifeStage.h"
#include "World/Authority.h"
#include "World/Governor.h"
#include "World/Institutions.h"
#include "World/Network.h"
#include "Core/XWText.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/YogStart.h"
#include "World/XWWorld.h"

namespace XWCases
{

namespace
{
	TArray<FCaseKindDef>& Kinds() { static TArray<FCaseKindDef> A; return A; }
	TArray<FCaseAskDef>& Asks() { static TArray<FCaseAskDef> A; return A; }
	TArray<FCaseActionDef>& Actions() { static TArray<FCaseActionDef> A; return A; }
	bool& ActionsLoaded() { static bool bValue = false; return bValue; }
	XWCases::FOwnerDecider& Decider() { static XWCases::FOwnerDecider D = nullptr; return D; }
	XWCases::FCaseDrafter& DrafterFn() { static XWCases::FCaseDrafter D = nullptr; return D; }

	void LoadActions(TArray<FString>& OutErrors)
	{
		TArray<FCaseActionDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("CaseActions.csv"), { TEXT("Id"), TEXT("Requires"), TEXT("Between"), TEXT("Via") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FCaseActionDef& D = Out.AddDefaulted_GetRef();
				D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				D.Requires = XWData::ParseIdCell(T, Row, TEXT("Requires"));
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Between")), D.bBetweenCourts, OutErrors);
				D.Via = XWData::ParseIdCell(T, Row, TEXT("Via"));
				if (!D.Via.IsNone() && D.Via != FName(TEXT("Edict"))) { OutErrors.Add(T.Where(Row, TEXT("Via")) + TEXT(" unknown via")); }
				D.DisplayName = XWData::Text(TEXT("CaseActions"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				if (!D.Requires.IsNone() && !XWInstitutions::Find(D.Requires)) { OutErrors.Add(T.Where(Row, TEXT("Requires")) + TEXT(" unknown institution")); }
			}
		}
		Actions() = MoveTemp(Out);
		ActionsLoaded() = true;
	}
	FXWDataTableRegistrar GActions(TEXT("CaseActions"), [](TArray<FString>& OutErrors) { LoadActions(OutErrors); });
	bool& KindsLoaded() { static bool bValue = false; return bValue; }
	bool& AsksLoaded() { static bool bValue = false; return bValue; }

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
					if (!S.StartsWith(TEXT("Inst.")) && !S.StartsWith(TEXT("Office.")) && !S.StartsWith(TEXT("Duty.")) && O != FName(TEXT("Subject.Governor")) && O != FName(TEXT("Rule.TopGeneral"))) { OutErrors.Add(T.Where(Row, TEXT("Owners")) + TEXT(" unknown owner ") + S); }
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

	/** 戏码：表只列有哪几条，怎么判由代码按 Id 认（同开战理由） */
	TArray<FName>& Dramas() { static TArray<FName> A; return A; }
	bool& DramasLoaded() { static bool bValue = false; return bValue; }
	void LoadDramas(TArray<FString>& OutErrors)
	{
		TArray<FName> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("CaseDramas.csv"), { TEXT("Id") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const FName Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				if (Id != FName(TEXT("Drama.Succession")) && Id != FName(TEXT("Drama.Overmighty")) && Id != FName(TEXT("Drama.Arrears"))) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" unknown drama")); continue; }
				XWData::Text(TEXT("CaseDramas"), Id.ToString(), TEXT("Name"), &OutErrors);
				Out.Add(Id);
			}
		}
		Dramas() = MoveTemp(Out);
		DramasLoaded() = true;
	}
	FXWDataTableRegistrar GDramas(TEXT("CaseDramas"), [](TArray<FString>& OutErrors) { LoadDramas(OutErrors); });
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

	bool HasCause(const FXWWorld& World, const FDocCase& Case, std::initializer_list<const TCHAR*> Causes)
	{
		for (int32 Id : Case.Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M) { continue; }
			for (const TCHAR* C : Causes) { if (M->Cause == FName(C)) { return true; } }
		}
		return false;
	}

	float AttrSum(const FPerson& P)
	{
		return P.GetEffectiveAttribute(EAttribute::Strength) + P.GetEffectiveAttribute(EAttribute::Endurance) + P.GetEffectiveAttribute(EAttribute::Intelligence) + P.GetEffectiveAttribute(EAttribute::Agility);
	}

	/** 袭爵之争：袭爵那一本的长子女，和比他能干（四维和高出线）的兄弟姐妹 */
	bool SuccessionPair(const FXWWorld& World, const FDocCase& Case, FPersonHandle& OutHeir, FPersonHandle& OutAble)
	{
		const FMemorialParams& P = XWParams::Get<FMemorialParams>();
		for (int32 Id : Case.Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			const FPerson* Heir = M && M->Cause == FName(TEXT("PeerSuccession")) ? World.GetEntities().FindPerson(M->Author) : nullptr;
			if (!Heir) { continue; }
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(M->Author));
			for (const FRelationTie& T : Book ? Book->Ties : TArray<FRelationTie>())
			{
				if (!T.HasLabel(TEXT("Father")) && !T.HasLabel(TEXT("Mother"))) { continue; }
				TArray<FNetNode> Kids;
				XWNetwork::FindSubjectsToward(World, T.Target, TEXT("Father"), Kids);
				XWNetwork::FindSubjectsToward(World, T.Target, TEXT("Mother"), Kids);
				for (const FNetNode& K : Kids)
				{
					const FPerson* Sib = World.GetEntities().FindPerson(K.AsPerson());
					if (!Sib || K.AsPerson() == M->Author || !Sib->IsStanding() || !XWLifeStage::IsAdult(*Sib) || Sib->Civilization != Case.Civ) { continue; }
					if (AttrSum(*Sib) >= AttrSum(*Heir) + P.HeirGapLine) { OutHeir = M->Author; OutAble = K.AsPerson(); return true; }
				}
			}
		}
		return false;
	}

	/** 尾大不掉（并进城主坐大）：案说的这个人多拿被查出过，或他管的城人口在本国前几、他对王的恩低于线 */
	bool IsOvermighty(const FXWWorld& World, const FDocCase& Case)
	{
		const FPersonHandle S = Case.Subject.AsPerson();
		if (!S.IsSet()) { return false; }
		const FMemorialParams& P = XWParams::Get<FMemorialParams>();
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Case.Civ, Cities);
		for (FCityHandle C : Cities)
		{
			const FCityRevenue* L = XWRevenue::Find(World, C);
			if (L && L->LastFiefSkimmer == S && XWOffices::GetFiefLord(World, C) == S) { return true; }
		}
		const FCityHandle Mine = World.GetCities().GetCityOf(S);
		if (!Mine.IsSet() || XWGovernor::GetGovernor(World, Mine) != S) { return false; }
		const FCity* MyCity = World.GetCities().Find(Mine);
		int32 Bigger = 0;
		for (FCityHandle C : Cities) { const FCity* X = World.GetCities().Find(C); if (X && MyCity && X->GetPopulation() > MyCity->GetPopulation()) { ++Bigger; } }
		return Bigger < P.SitBigTop && XWAuthority::GetRegard(World, S, World.GetRulerOf(Case.Civ)).Grace < P.SitBigGraceLine;
	}

	/** 欠俸成怨：欠着俸、对王恨过线的官 */
	bool IsAggrievedArrears(const FXWWorld& World, FPersonHandle H, FPersonHandle King, float Line)
	{
		if (!XWOffices::GetOffice(World, H)) { return false; }
		bool bOwed = false;
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& T : Book->Ties) { if (T.Target.Kind == ENetNodeKind::City && XWNetwork::GetCount(World, FNetNode::Of(H), T.Target, TEXT("Arrears")) > 0) { bOwed = true; break; } }   // 欠饷记在人对城上
		}
		return bOwed && XWNetwork::Get(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King)) >= Line;
	}

	TArray<FName> JudgeDramas(const FXWWorld& World, const FDocCase& Case)
	{
		TArray<FName> Out;
		FPersonHandle Heir, Able;
		if (SuccessionPair(World, Case, Heir, Able)) { Out.Add(TEXT("Drama.Succession")); }
		if (IsOvermighty(World, Case)) { Out.Add(TEXT("Drama.Overmighty")); }
		if (HasCause(World, Case, { TEXT("UnpaidSalary"), TEXT("TreasuryLow") }))
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Case.Civ);
			const FPersonHandle King = World.GetRulerOf(Case.Civ);
			const float Line = XWParams::Get<FMemorialParams>().ArrearsGrudgeLine;
			int32 N = 0;
			for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>()) { if (H != King && IsAggrievedArrears(World, H, King, Line)) { ++N; } }
			if (N >= 2) { Out.Add(TEXT("Drama.Arrears")); }
		}
		const TArray<FName>& Known = XWCases::GetDramas();
		Out.RemoveAll([&Known](FName D) { return !Known.Contains(D); });
		return Out;
	}

	/** 令查了、查的人还在路上：查明之前不走默认走向 */
	bool UnderInspection(const FXWWorld& World, const FDocCase& Case)
	{
		if (Case.InspectedTurn == INDEX_NONE) { return false; }
		const FName Goal(*FString::Printf(TEXT("InspectCase.%d"), Case.Thread));
		return World.Errands.List.ContainsByPredicate([&Goal](const FErrand& E) { return E.Goal == Goal && E.Status == EErrandStatus::Active; });
	}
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

namespace
{
	/** 案类 Owners 的一项落到哪个人（Office 那一项从名单里挑第一个合格的） */
	template <typename TOk>
	FPersonHandle OwnerFrom(const FXWWorld& World, const FDocCase& Case, FName O, TOk&& Ok)
	{
		const FString S = O.ToString();
		if (S.StartsWith(TEXT("Inst."))) { return XWOffices::GetHead(World, Case.Civ, O); }
		if (S.StartsWith(TEXT("Office.")))
		{
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Case.Civ, FName(*S.RightChop(7)), Holders);
			for (FPersonHandle X : Holders) { if (Ok(X)) { return X; } }
			return FPersonHandle();
		}
		if (O == FName(TEXT("Subject.Governor"))) { return XWGovernor::GetGovernor(World, CityOf(World, Case)); }
		if (O == FName(TEXT("Rule.TopGeneral"))) { return TopGeneral(World, Case.Civ); }
		if (S.StartsWith(TEXT("Duty."))) { return XWNetwork::FindHolder(World, O, FNetNode::Of(Case.Civ)).AsPerson(); }   // 指派专人担这件职守的人
		return FPersonHandle();
	}
}

FPersonHandle ResolveOwner(const FXWWorld& World, const FDocCase& Case)
{
	const FCaseKindDef* Kind = FindKind(Case.Kind);
	if (!ensureMsgf(Kind, TEXT("[XW.Cases] unknown case kind %s"), *Case.Kind.ToString())) { return FPersonHandle(); }
	const FPersonHandle King = World.GetRulerOf(Case.Civ);
	const FPersonHandle Accused = Accuses(Case) && Case.Subject.Kind == ENetNodeKind::Person ? Case.Subject.AsPerson() : FPersonHandle();
	auto Ok = [&](FPersonHandle H) { return H.IsSet() && H != King && H != Accused; };
	for (FName O : Kind->Owners)
	{
		const FPersonHandle H = OwnerFrom(World, Case, O, Ok);
		if (Ok(H)) { return H; }
	}
	return FPersonHandle();
}

void GetNominees(const FXWWorld& World, const FDocCase& Case, TArray<FPersonHandle>& Out, FName* OutOffice)
{
	Out.Reset();
	TArray<FName> Offices;   // 本子先后序（确定）
	TArray<TArray<FPersonHandle>> Picks;
	for (int32 Id : Case.Memorials)
	{
		const FMemorial* M = XWMemorials::Find(World, Id);
		if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held) || M->Proposal.Verb != ECommandVerb::AppointOffice || !M->Proposal.Target.IsSet()) { continue; }
		int32 I = Offices.Find(M->Proposal.Id);
		if (I == INDEX_NONE) { I = Offices.Add(M->Proposal.Id); Picks.AddDefaulted(); }
		Picks[I].AddUnique(M->Proposal.Target);
	}
	for (int32 I = 0; I < Offices.Num(); ++I)
	{
		if (Picks[I].Num() < 2) { continue; }
		Out = Picks[I];
		if (OutOffice) { *OutOffice = Offices[I]; }
		return;
	}
}

void GetDelegates(const FXWWorld& World, const FDocCase& Case, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	const FPersonHandle King = World.GetRulerOf(Case.Civ);
	const FPersonHandle Accused = Accuses(Case) && Case.Subject.Kind == ENetNodeKind::Person ? Case.Subject.AsPerson() : FPersonHandle();
	TSet<FPersonHandle> Governors;
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Case.Civ, Cities);
		for (FCityHandle City : Cities) { const FPersonHandle G = XWGovernor::GetGovernor(World, City); if (G.IsSet()) { Governors.Add(G); } }
	}
	auto Eligible = [&](FPersonHandle H)   // 本国有圣职或管城的成年人；不是王、不是被告
	{
		if (!H.IsSet() || H == King || H == Accused) { return false; }
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->Civilization == Case.Civ && XWLifeStage::IsAdult(*P) && (XWOffices::GetOffice(World, H) != nullptr || Governors.Contains(H));
	};
	auto Add = [&](FPersonHandle H) { if (Eligible(H)) { Out.AddUnique(H); } };
	Add(Case.Owner);   // ① 负责人
	if (const FCaseKindDef* Kind = FindKind(Case.Kind))   // ② 案类 Owners 里找得到的
	{
		for (FName O : Kind->Owners) { Add(OwnerFrom(World, Case, O, Eligible)); }
	}
	for (int32 Id : Case.Memorials) { if (const FMemorial* M = XWMemorials::Find(World, Id)) { Add(M->Author); } }   // ③ 递这卷奏章的人
	TArray<FPersonHandle> Rest;   // ④ 其余：位阶高的在前，同位阶没在办差事的在前，再按注册表序
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson&) { if (Eligible(H) && !Out.Contains(H)) { Rest.Add(H); } });
	auto GradeOf = [&World](FPersonHandle H) { const FOfficeDef* O = XWOffices::GetOffice(World, H); return O ? O->Grade : 99; };
	Rest.StableSort([&](FPersonHandle A, FPersonHandle B)
	{
		const int32 GA = GradeOf(A), GB = GradeOf(B);
		if (GA != GB) { return GA < GB; }
		return !XWErrands::IsBusy(World, A) && XWErrands::IsBusy(World, B);
	});
	Out.Append(Rest);
}

int32 Append(FXWWorld& World, FMemorial& M, int32 Thread)
{
	FDocCase* Case = XWDocs::FindCaseMutable(World, Thread);
	if (!Case || !Case->IsOpen() || Case->Civ != M.Civ) { return INDEX_NONE; }
	if (const FMemorialCauseDef* Cause = XWMemorials::FindCause(M.Cause))
	{
		for (FName A : Cause->Asks) { Case->Asks.AddUnique(A); }
		Case->bSudden |= Cause->bSudden;
	}
	Case->Memorials.Add(M.Id);
	Case->Owner = ResolveOwner(World, *Case);
	M.Case = Thread;
	return Thread;
}

int32 File(FXWWorld& World, FMemorial& M, int32 Ref)
{
	const FMemorialCauseDef* Cause = XWMemorials::FindCause(M.Cause);
	if (!Cause || Cause->CaseKind.IsNone() || M.Civ != XWYogStart::FindYogCivilization(World)) { return INDEX_NONE; }   // 只有犹格之国有案
	bool bAllReport = true;
	for (FName A : Cause->Asks) { const FCaseAskDef* D = FindAsk(A); if (!D || !D->bToReport) { bAllReport = false; } }
	if (bAllReport) { return INDEX_NONE; }   // 只有知悉：不进案（并进年报）
	if (Cause->CaseKind == FName(TEXT("FromErrand")))   // 随差事归回原案：差事记着出自哪卷案的归回那一卷，结了的重新打开
	{
		const FErrand* E = XWErrands::Find(World, Ref);
		FDocCase* Back = E && E->Case != INDEX_NONE ? XWDocs::FindCaseMutable(World, E->Case) : nullptr;
		if (Back && Back->Civ == M.Civ)
		{
			if (!Back->IsOpen())
			{
				Back->Status = ECaseStatus::Open;
				Back->Outcome = NAME_None;
				Back->ClosedTurn = INDEX_NONE;
				Back->Court = XWCourtDay::GetCalendarOfTurn(World, World.GetCurrentTurn()).CourtNo;
			}
			return Append(World, M, Back->Thread);
		}
	}

	// 主题
	FDocCase Draft;
	Draft.Civ = M.Civ;
	Draft.Kind = Cause->CaseKind == FName(TEXT("FromErrand")) ? FName(TEXT("Case.Court")) : Cause->CaseKind;   // 平常下的敕令派的差事（没记原案）：归朝局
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
	if (M.Cause == FName(TEXT("Marriage"))) { Draft.SubjectRef = M.Id; }   // 请婚一人一卷：几个人同求一人并成一卷的话，准了第一份后面的都下不成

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
	/** 诉求的急缓（数小的在前）：检举、请拨钱粮、请求定夺、求情、自保、邀功、试探、知悉 */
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
		// 递上来之后已经办不成的请婚（两人里有谁已婚、过世……）、夺爱（两人已不是恋人）作罢；卷里没有还等着批的本子（作罢、已批、过期、压下）就按默认结掉，不进册
		// 只阅的表（问候、谢恩、贺表）：呈册时自动阅掉、不进册（年报列一行收到几份；用户 12-08 定甲，免得册子被问候塞满）
		for (int32 Id : TArray<int32>(C.Memorials))
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			const FMemorialCauseDef* Cause = M ? XWMemorials::FindCause(M->Cause) : nullptr;
			if (M && Cause && Cause->bReadOnly && M->Form == EMemorialForm::Memo && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held))
			{
				XWMemorials::Rescript(World, Id, EMemorialVerdict::Read, King, true);
			}
		}
		TArray<int32> Stale;
		for (int32 Id : C.Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { continue; }
			if (M->Cause == FName(TEXT("Marriage")) && !XWFamily::CanMarry(World, M->Author, M->Subject)) { Stale.Add(Id); }
			if (M->Cause == FName(TEXT("RivalPlea")) && (M->Proposal.People.Num() == 0 || !XWNetwork::HasLabel(World, FNetNode::Of(M->Proposal.Target), TEXT("Lover"), FNetNode::Of(M->Proposal.People[0])))) { Stale.Add(Id); }   // 夺爱：两人已不是恋人
			if (M->Cause == FName(TEXT("WarWeary")) && XWRelations::GetState(World, Civ, M->Proposal.TargetCiv) != EDiplomaticState::War) { Stale.Add(Id); }   // 厌战告急：那场仗已经停了
		}
		for (int32 Id : Stale) { XWMemorials::Lapse(World, Id); }
		if (!C.Memorials.ContainsByPredicate([&World](int32 Id) { const FMemorial* M = XWMemorials::Find(World, Id); return M && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held); }))
		{
			Close(World, C.Thread, FName(TEXT("Act.Ignore")), true);
			continue;
		}
		C.Owner = ResolveOwner(World, C);
		C.Suggest = SuggestFor(World, C);
		C.Dramas = JudgeDramas(World, C);   // 戏码
		// 压下：牵连宫务大臣自己、他又不向着王
		C.bWithheld = Chamberlain.IsSet() && Chamberlain != King && C.Subject == FNetNode::Of(Chamberlain) && Will(World, Chamberlain, King) < 0.0f;
		if (C.bWithheld || !Chamberlain.IsSet() || Chamberlain == King) { continue; }
		// 宫务大臣写一段：几本、负责的是谁、建议怎么办
		FDocument Doc;
		Doc.Kind = TEXT("CaseBrief");
		Doc.Speaker = FNetNode::Of(Chamberlain);
		Doc.Audience.Add(FNetNode::Of(King));
		FDocFact Fact;
		Fact.Key = TEXT("Count");
		Fact.About = FNetNode::Of(Chamberlain);
		Fact.TrueValue = Fact.StatedValue = static_cast<float>(C.Memorials.Num());
		Doc.Facts.Add(Fact);
		Doc.Said.Source = EWordingSource::Template;
		Doc.Said.Key = C.Owner.IsSet() ? FName(TEXT("Case.Brief.Said")) : FName(TEXT("Case.Brief.Said.Unowned"));
		FDocArg Kind; Kind.Name = TEXT("Kind"); Kind.Kind = FDocArg::EKind::TextKey; Kind.Key = FName(*FString::Printf(TEXT("CaseKinds.%s.Name"), *C.Kind.ToString()));
		FDocArg Owner; Owner.Name = TEXT("Owner"); Owner.Kind = FDocArg::EKind::Node; Owner.Node = FNetNode::Of(C.Owner);
		FDocArg Act; Act.Name = TEXT("Suggest"); Act.Kind = FDocArg::EKind::TextKey; Act.Key = FName(*FString::Printf(TEXT("Case.Suggest.%s"), *C.Suggest.ToString()));
		Doc.Said.Args = { Kind, Owner, Act };
		C.Brief = XWDocs::Write(World, MoveTemp(Doc));
		for (FName Drama : C.Dramas)   // 戏码：宫务大臣多一句（文字键 Case.Drama.<Id>）
		{
			FDocument Line;
			Line.Kind = TEXT("CaseBrief");
			Line.Speaker = FNetNode::Of(Chamberlain);
			Line.Audience.Add(FNetNode::Of(King));
			Line.Said.Source = EWordingSource::Template;
			Line.Said.Key = FName(*(TEXT("Case.") + Drama.ToString()));
			XWDocs::Write(World, MoveTemp(Line));
		}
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

namespace
{
	XWCases::FProposalChecker& ProposalChecker() { static XWCases::FProposalChecker V = nullptr; return V; }
}

void SetProposalChecker(FProposalChecker Checker) { ProposalChecker() = Checker; }

FName SuggestFor(const FXWWorld& World, const FDocCase& Case)
{
	if (Case.bFoundFalse) { return FName(TEXT("Act.Reject")); }   // 令查查出不实：建议驳
	bool bProposal = false, bNeedsProposal = false;   // 还等着批的本子里：有没有带提议的；有没有没提议、又不是只阅的（准不了）
	for (int32 Id : Case.Memorials)
	{
		const FMemorial* M = XWMemorials::Find(World, Id);
		if (!M || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { continue; }
		const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
		if (M->Proposal.IsSet()) { bProposal = true; }
		else if (!(Cause && Cause->bReadOnly) && M->Bundle.Num() == 0) { bNeedsProposal = true; }
	}
	if (bProposal)   // 提议下不成（近亲请婚、对象已不在……）：建议驳，不建议准了再被拦
	{
		const bool bBlocked = ProposalChecker() && !ProposalChecker()(World, Case.Thread).IsEmpty();
		return FName(bBlocked ? TEXT("Act.Reject") : TEXT("Act.Approve"));
	}
	if (!bNeedsProposal) { return FName(TEXT("Act.Approve")); }   // 卷里只有只阅的：建议「准」（= 阅），有没有负责人都一样
	if (!Case.Owner.IsSet()) { return FName(TEXT("Act.Ignore")); }
	const FCaseActionDef* Delegate = FindAction(FName(TEXT("Act.Delegate")));
	const bool bCanDelegate = Delegate && (Delegate->Requires.IsNone() || XWInstitutions::IsFounded(World, Case.Civ, Delegate->Requires));
	if (bCanDelegate) { return FName(TEXT("Act.Delegate")); }   // 委派要先立内政部
	return FName(bNeedsProposal ? TEXT("Act.Reject") : TEXT("Act.Approve"));   // 没立：只阅的照准（= 阅）；没提议的准不了（量刑轻到底不带的检举），建议驳
}

bool CanHandle(const FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FName Action, FString* OutWhy, FPersonHandle Delegate)
{
	auto No = [OutWhy](const TCHAR* Key) { if (OutWhy) { *OutWhy = XWText::Str(Key); } return false; };
	const FCaseActionDef* A = FindAction(Action);
	if (!A) { return No(TEXT("Command.NoCase")); }
	if (!A->Requires.IsNone() && !XWInstitutions::IsFounded(World, Civ, A->Requires))   // 写出要立哪个机构
	{
		if (OutWhy) { *OutWhy = XWText::Fmt(TEXT("Command.CaseActionLocked"), TEXT("Inst"), XWText::Get(*(TEXT("Institutions.") + A->Requires.ToString() + TEXT(".Name")))); }
		return false;
	}
	const bool bInCourt = XWCourtDay::IsInCourt(World);
	if (Action == FName(TEXT("Act.ApproveAll"))) { return bInCourt ? true : No(TEXT("Command.CaseNotNow")); }
	const FDocCase* C = XWDocs::FindCase(World, Thread);
	if (!C || !C->IsOpen() || C->Civ != Civ || C->bWithheld) { return No(TEXT("Command.NoCase")); }
	if (!bInCourt && (!C->bSudden || !A->bBetweenCourts)) { return No(TEXT("Command.CaseNotNow")); }
	if (A->Via == FName(TEXT("Edict"))) { return No(TEXT("Command.CaseViaEdict")); }   // 改、令查：下敕令（带案号），不走这条指令
	if (Action == FName(TEXT("Act.Draft")))   // 令拟案：一卷只拟一次，律典庭要有人
	{
		if (C->DraftTurn != INDEX_NONE) { return No(TEXT("Command.CaseDrafted")); }
		if (!XWOffices::GetHead(World, Civ, TEXT("Inst.Chancery")).IsSet()) { return No(TEXT("Command.CaseNoDrafter")); }
	}
	if (Action == FName(TEXT("Act.Delegate")) && Delegate.IsSet())   // 委派给挑的人
	{
		TArray<FPersonHandle> Cands;
		GetDelegates(World, *C, Cands);
		if (!Cands.Contains(Delegate)) { return No(TEXT("Command.CaseBadDelegate")); }
	}
	if (Action == FName(TEXT("Act.Approve")) && ProposalChecker() && Civ == XWYogStart::FindYogCivilization(World))   // 玩家准之前先试提议：印架上「准」灰着写原因（别国照旧，长跑不变）
	{
		const FString Blocked = ProposalChecker()(World, Thread);
		if (!Blocked.IsEmpty()) { if (OutWhy) { *OutWhy = XWText::Fmt(TEXT("Command.CaseProposalBlocked"), TEXT("Why"), FText::FromString(Blocked)); } return false; }
	}
	return true;
}

void Close(FXWWorld& World, int32 Thread, FName Outcome, bool bDefault)
{
	FDocCase* C = XWDocs::FindCaseMutable(World, Thread);
	if (!C || !C->IsOpen()) { return; }
	C->Status = bDefault ? ECaseStatus::Defaulted : ECaseStatus::Decided;
	C->Outcome = Outcome;
	C->ClosedTurn = World.GetCurrentTurn();
	if (!bDefault)   // 神谕牌听「这样处理了一卷」：事由取这卷第一本奏章的
	{
		const FMemorial* First = C->Memorials.Num() > 0 ? XWMemorials::Find(World, C->Memorials[0]) : nullptr;
		XWOracles::OnCaseHandled(World, First ? First->Cause : NAME_None, Outcome);
	}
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

FIgnoreOutcome GetIgnoreOutcome(const FDocCase& Case)
{
	auto IsBad = [](FName D)
	{
		return !(D.IsNone() || D == FName(TEXT("None")) || D == FName(TEXT("OwnerDecides")) || D == FName(TEXT("Conclude")));
	};
	FIgnoreOutcome Out;
	for (FName A : Case.Asks)
	{
		const FCaseAskDef* Def = FindAsk(A);
		if (!Def || Def->bToReport) { continue; }
		const bool bBad = IsBad(Def->Default);
		if (Out.Ask.IsNone() || (bBad && !Out.bBad)) { Out.Ask = A; Out.Default = Def->Default; Out.bBad = bBad; }
	}
	return Out;
}

FCasePreview Preview(const FXWWorld& World, int32 Thread, FName Action, FPersonHandle Delegate)
{
	FCasePreview P;
	const FDocCase* C = XWDocs::FindCase(World, Thread);
	if (!C) { return P; }
	const FMemorial* First = C->Memorials.Num() > 0 ? XWMemorials::Find(World, C->Memorials[0]) : nullptr;
	const FText Who = First ? FText::FromString(XWNetwork::GetNodeName(World, FNetNode::Of(First->Author))) : FText::GetEmpty();
	const FMemorial* Prop = nullptr;
	for (int32 Id : C->Memorials) { const FMemorial* M = XWMemorials::Find(World, Id); if (M && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held) && M->Proposal.Verb != ECommandVerb::Num) { Prop = M; break; } }   // 只看还等着批的（批过、作罢的不会再下）
	if (Delegate.IsSet() && Action == FName(TEXT("Act.Approve")))   // 人选之争挑了一位：照荐他的那一本
	{
		for (int32 Id : C->Memorials) { const FMemorial* M = XWMemorials::Find(World, Id); if (M && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held) && M->Proposal.Verb == ECommandVerb::AppointOffice && M->Proposal.Target == Delegate) { Prop = M; break; } }
	}
	const FString A = Action.ToString();
	if (A == TEXT("Act.Approve") || A == TEXT("Act.ApproveAll"))
	{
		FString Edict;
		const FEdictDef* PropDef = !Prop ? nullptr : Prop->Proposal.Verb == ECommandVerb::IssueEdict ? XWEdicts::Find(Prop->Proposal.Id) : XWEdicts::FindByVerb(Prop->Proposal.Verb);   // 包原指令的（任命官职）Id 是官职，敕令按动词找
		if (PropDef) { Edict = XWText::Str(*(TEXT("Edicts.") + PropDef->Id.ToString() + TEXT(".Name"))); }
		P.Exec = PropDef ? XWText::Fmt(TEXT("Case.Preview.Approve.ExecWith"), TEXT("Edict"), FText::FromString(Edict)) : XWText::Str(TEXT("Case.Preview.Approve.Exec"));
		P.People = XWText::Fmt(TEXT("Case.Preview.Approve.People"), TEXT("Who"), Who);
		if (Prop && Prop->Proposal.Amount > 0.0f && Prop->Proposal.TargetCity.IsSet())   // 钱照写（U3：数只写钱）
		{
			P.Local = XWText::Fmt(TEXT("Case.Preview.Approve.Local"), TEXT("City"), FText::FromString(XWNetwork::GetNodeName(World, FNetNode::Of(Prop->Proposal.TargetCity))), TEXT("Amount"), XWText::Int(FMath::RoundToInt(Prop->Proposal.Amount)));
		}
	}
	else if (A == TEXT("Act.Reject"))
	{
		P.Exec = XWText::Str(TEXT("Case.Preview.Reject.Exec"));
		P.People = XWText::Fmt(TEXT("Case.Preview.Reject.People"), TEXT("Who"), Who);
	}
	else if (A == TEXT("Act.Shelve") || A == TEXT("Act.Ignore"))   // 搁置与不予处理一样，临世结束照诉求走
	{
		const FIgnoreOutcome O = GetIgnoreOutcome(*C);
		const FString Key = FString(TEXT("UI.Court.Ignore.")) + (O.Ask.IsNone() ? FString(TEXT("Ask.Inform")) : O.Ask.ToString());
		P.Exec = XWText::Fmt(TEXT("Case.Preview.Ignore.Exec"), TEXT("Line"), FText::FromString(XWText::Fmt(*Key, TEXT("Who"), Who)));
	}
	else if (A == TEXT("Act.Delegate"))   // 照规则逐本预演
	{
		for (int32 Id : C->Memorials)
		{
			const FMemorial* M = XWMemorials::Find(World, Id);
			if (!M || !Delegate.IsSet()) { continue; }
			const EMemorialVerdict V = XWMemorials::DecideDelegated(World, *M, Delegate, true);
			if (V == EMemorialVerdict::Approve || V == EMemorialVerdict::Amend) { ++P.Approves; } else if (V == EMemorialVerdict::Reject) { ++P.Rejects; } else { ++P.Holds; }
		}
		const FText D = Delegate.IsSet() ? FText::FromString(XWNetwork::GetNodeName(World, FNetNode::Of(Delegate))) : FText::GetEmpty();
		P.Exec = XWText::Fmt(TEXT("Case.Preview.Delegate.Exec"), TEXT("Who"), D, TEXT("A"), XWText::Int(P.Approves), TEXT("R"), XWText::Int(P.Rejects));
		if (P.Holds > 0) { P.People = XWText::Fmt(TEXT("Case.Preview.Delegate.Hidden"), TEXT("N"), XWText::Int(P.Holds)); }
	}
	else if (A == TEXT("Act.Inspect"))
	{
		P.Exec = XWText::Str(TEXT("Case.Preview.Inspect.Exec"));
		P.People = XWText::Str(TEXT("Case.Preview.Inspect.People"));
	}
	else if (A == TEXT("Act.Draft")) { P.Exec = XWText::Str(TEXT("Case.Preview.Draft.Exec")); }
	else if (A == TEXT("Act.Amend")) { P.Exec = XWText::Str(TEXT("Case.Preview.Amend.Exec")); }
	P.bOracle = First && XWOracles::WouldCompleteCase(World, First->Cause, Action);
	return P;
}

void NoteDelegated(FXWWorld& World, int32 Thread, FPersonHandle Delegate)
{
	const FDocCase* C = XWDocs::FindCase(World, Thread);
	const FCaseKindDef* Kind = C ? FindKind(C->Kind) : nullptr;
	if (!Kind || !Delegate.IsSet()) { return; }
	for (FName O : Kind->Owners)
	{
		if (!O.ToString().StartsWith(TEXT("Inst.")) || XWOffices::GetHead(World, C->Civ, O) != Delegate) { continue; }
		const int32 Org = XWInstitutions::GetOrganization(World, C->Civ, O);
		if (Org != INDEX_NONE) { XWNetwork::AddCount(World, FNetNode::OfOrganization(Org), FNetNode::Of(C->Civ), TEXT("InstSway"), 1); }
		return;
	}
}

const TArray<FName>& GetDramas()
{
	if (!DramasLoaded()) { TArray<FString> E; LoadDramas(E); XWData::LogErrors(TEXT("CaseDramas"), E); }
	return Dramas();
}

float DramaLean(const FXWWorld& World, const FDocCase& Case, FPersonHandle Person)
{
	const FMemorialParams& P = XWParams::Get<FMemorialParams>();
	const float AffLine = P.DraftCareLine;
	const FNetNode Me = FNetNode::Of(Person);
	float Lean = 0.0f;
	if (Case.Dramas.Contains(FName(TEXT("Drama.Succession"))))   // 袭爵之争：向着能干那个孩子的反对照立长，向着长子女的赞成
	{
		FPersonHandle Heir, Able;
		if (SuccessionPair(World, Case, Heir, Able))
		{
			if (XWNetwork::Get(World, Me, TEXT("Affection"), FNetNode::Of(Able)) >= AffLine) { Lean -= P.DramaLean; }
			if (XWNetwork::Get(World, Me, TEXT("Affection"), FNetNode::Of(Heir)) >= AffLine) { Lean += P.DramaLean; }
		}
	}
	if (Case.Dramas.Contains(FName(TEXT("Drama.Overmighty"))))   // 尾大不掉：他那一党护他，恨他过线的逼王
	{
		const FPersonHandle S = Case.Subject.AsPerson();
		const int32 Org = XWFactions::FindFactionOf(World, S);
		if (Org != INDEX_NONE && XWFactions::FindFactionOf(World, Person) == Org) { Lean -= P.DramaLean; }
		else if (XWNetwork::Get(World, Me, TEXT("Hatred"), FNetNode::Of(S)) >= P.DraftHateLine) { Lean += P.DramaLean; }
	}
	if (Case.Dramas.Contains(FName(TEXT("Drama.Arrears"))))   // 欠俸成怨：欠着俸的人互相附和，掌钱的辩解
	{
		const FPersonHandle King = World.GetRulerOf(Case.Civ);
		if (IsAggrievedArrears(World, Person, King, P.ArrearsGrudgeLine)) { Lean += P.DramaLean; }
		else if (XWOffices::GetHead(World, Case.Civ, TEXT("Inst.Treasury")) == Person) { Lean -= P.DramaLean; }
	}
	return Lean;
}

void SetDrafter(FCaseDrafter In)
{
	DrafterFn() = In;
}

int32 Draft(FXWWorld& World, int32 Thread)
{
	const FDocCase* C = XWDocs::FindCase(World, Thread);
	if (!C || !C->IsOpen() || C->DraftTurn != INDEX_NONE || !DrafterFn()) { return INDEX_NONE; }
	const FPersonHandle Who = XWOffices::GetHead(World, C->Civ, TEXT("Inst.Chancery"));
	if (!Who.IsSet()) { return INDEX_NONE; }
	const int32 Id = DrafterFn()(World, Thread, Who);
	if (Id == INDEX_NONE) { return INDEX_NONE; }
	if (FDocCase* After = XWDocs::FindCaseMutable(World, Thread)) { After->DraftTurn = World.GetCurrentTurn(); }
	return Id;
}

void CloseIfDone(FXWWorld& World, int32 Thread, FName Outcome)
{
	const FDocCase* C = XWDocs::FindCase(World, Thread);
	if (!C || !C->IsOpen()) { return; }
	for (int32 Id : C->Memorials)
	{
		const FMemorial* M = XWMemorials::Find(World, Id);
		if (M && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held)) { return; }
	}
	Close(World, Thread, Outcome, false);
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
		if (UnderInspection(World, *C)) { continue; }   // 令查：查明之前不走默认走向、奏章不作罢
		TSet<FName> Defaults;
		for (FName Ask : C->Asks) { if (const FCaseAskDef* D = FindAsk(Ask)) { Defaults.Add(D->Default); } }
		if (Defaults.Contains(FName(TEXT("OwnerDecides"))) && C->Owner.IsSet() && Decider())   // 请求定夺：负责人照自己的心思办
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
		if (Defaults.Contains(FName(TEXT("Conclude"))))   // 得出结论：来使求见没人理，那国对本国态度 −
		{
			for (int32 Id : C->Memorials)
			{
				const FMemorial* M = XWMemorials::Find(World, Id);
				if (M && M->Cause == FName(TEXT("EnvoyAudience")) && M->Proposal.TargetCiv.IsSet() && (M->Status == EMemorialStatus::Pending || M->Status == EMemorialStatus::Held))
				{
					XWRelations::AddOpinion(World, M->Proposal.TargetCiv, Civ, EOpinionSource::RejectedDemand, -P.EnvoySnub);
				}
			}
		}
		const TArray<int32> Ids = C->Memorials;
		for (int32 Id : Ids) { XWMemorials::Lapse(World, Id); }
		Close(World, Thread, TEXT("Act.Ignore"), true);
	}
}

} // namespace XWCases

namespace
{
	/** 神谕「处理案」的牌办不办得到：这一国有一卷开着、能这样处理的案 */
	bool HasHandleableCase(const FXWWorld& World, FCivilizationHandle Civ, FName Action)
	{
		for (const FDocCase& Case : World.Documents.Cases)
		{
			if (Case.Civ == Civ && Case.IsOpen() && XWCases::CanHandle(World, Civ, Case.Thread, Action)) { return true; }
		}
		return false;
	}
	struct FOracleCaseRegistrar { FOracleCaseRegistrar() { XWOracles::SetCaseActionChecker(&HasHandleableCase); } } GOracleCaseChecker;
}
