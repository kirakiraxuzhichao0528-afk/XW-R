// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Memorials.h"
#include "World/Modifiers.h"
#include "World/Institutions.h"
#include "Algo/StableSort.h"
#include "World/Commands.h"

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

const TCHAR* GetMemorialFormName(EMemorialForm Form)
{
	return XWText::Ptr(*FString::Printf(TEXT("Enum.EMemorialForm.%s"), GetMemorialFormId(Form)));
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
namespace
{
	const FMemorialParams& Params() { return XWParams::Get<FMemorialParams>(); }

	// --- 事由表 -------------------------------------------------------------------

	TArray<FMemorialCauseDef>& CauseStorage() { static TArray<FMemorialCauseDef> List; return List; }
	bool& CausesLoaded() { static bool b = false; return b; }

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
			D.CaseKind = XWData::ParseIdCell(T, Row, TEXT("CaseKind"));   // 案（2.0 落地 C1-2）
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

	// --- 人 -----------------------------------------------------------------------

	/** 玩家的文明（主角所在的那一国；外交来书、学者献策只递给它） */
	FCivilizationHandle PlayerCiv(const FXWWorld& World)
	{
		const FPerson* Hero = World.GetEntities().FindPerson(World.GetProtagonist());
		return Hero ? Hero->Civilization : FCivilizationHandle();
	}

	const FPerson* Alive(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() ? P : nullptr;
	}

	/** 首辅：本国第一个二级职位的人；没有就首都城主（例行的上奏、外交来书由他递） */
	FPersonHandle Minister(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (const FPersonHandle Chamberlain = XWOffices::GetHead(World, Civ, TEXT("Inst.Chamberlain")); Chamberlain.IsSet() && Chamberlain != King) { return Chamberlain; }   // 2.0 落地 B7：宫务大臣府办事的人
		if (const FCivilization* C = World.GetEntities().FindCivilization(Civ))
		{
			for (FPersonHandle H : C->People)
			{
				if (H != King && Alive(World, H) && XWOffices::IsHighOfficial(World, H)) { return H; }
			}
		}
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		const FPersonHandle Gov = Capital ? XWGovernor::GetGovernor(World, *Capital) : FPersonHandle();
		return Gov != King ? Gov : FPersonHandle();
	}

	FPersonHandle GovernorOf(const FXWWorld& World, FCityHandle City)
	{
		const FCity* C = World.GetCities().Find(City);
		return C ? XWGovernor::GetGovernor(World, *C) : FPersonHandle();
	}

	/** 往上一层：三级职位 → 他侍奉的二级；城里的人 → 城主；二级、城主 → 王 */
	FPersonHandle NextUp(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (XWOffices::GetOffice(World, H)) { return King; }   // 官直接递给王（2.0 落地 B7：没有主从三级了）
		const FCityHandle City = World.GetCities().GetCityOf(H);
		const FPersonHandle Gov = GovernorOf(World, City);
		if (Gov.IsSet() && Gov != H && Alive(World, Gov)) { return Gov; }
		return King;
	}

	/** 他心里的王：意愿（同过审：恩 + 0.5 威 − 恨 + 0.3 × (名分 − 50)） */
	float WillToward(const FXWWorld& World, FPersonHandle Who, FCivilizationHandle Civ)
	{
		const FKingRegard R = XWAuthority::GetRegard(World, Who, World.GetRulerOf(Civ));
		return R.Grace + XWParams::Get<FMemorialParams>().WillDreadWeight * R.Dread - R.Hate + XWParams::Get<FMemorialParams>().WillLegitimacyWeight * (XWAuthority::GetLegitimacy(World, Civ) - XWParams::Get<FMemorialParams>().WillLegitimacyMid);
	}

	/** 他自己的瞒意（C0-04：不掷骰） */
	float ConcealWill(const FXWWorld& World, FPersonHandle Author, FCivilizationHandle Civ, float Badness)
	{
		const FMemorialParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FKingRegard R = XWAuthority::GetRegard(World, Author, King);
		const int32 Flattery = FMath::Min(P.FlatteryMax, XWNetwork::GetCount(World, FNetNode::Of(Author), FNetNode::Of(King), TEXT("FlatteryPaid")));
		const bool bLeverage = XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Leverage"), FNetNode::Of(Author));
		return Badness + R.Hate - R.Grace + P.FlatteryStep * Flattery - (bLeverage ? P.ConcealLeverage : 0.0f);
	}

	/** 这本说的这件事牵不牵连他（他就是这件事说的人，或者是那人的上级、城主） */
	bool Involves(const FXWWorld& World, const FMemorial& M, FPersonHandle H)
	{
		if (!M.Subject.IsSet()) { return false; }
		return M.Subject == H;
	}

	FMemorial* FindMutable(FXWWorld& World, int32 Id)
	{
		return World.Memorials.List.FindByPredicate([Id](const FMemorial& M) { return M.Id == Id; });
	}

	/** 一本新奏章要的东西 */
	struct FDraft
	{
		FName Cause;
		FPersonHandle Author;
		FPersonHandle Subject;
		/** 那一条事实的真值（坏消息的大小、人口变化、进度……） */
		float Amount = 0.0f;
		/** 措辞的参数 */
		TArray<FDocArg> Args;
		FMemorialProposal Proposal;
		FMemorialProposal OnReject;
		/** 瞒不瞒：bForceLie = 一定瞒，说出口的值是 Stated（贪了的城主报年账，L4-4）；bNoLie = 没什么可瞒 */
		bool bForceLie = false;
		bool bNoLie = false;
		float Stated = 0.0f;
		/** 第二条事实「贪」：真值是他贪了多少、说出口的是 0（巡查查出来能追缴） */
		float Hidden = 0.0f;
		/** 王自己递也收（外交来书：没有首辅时直接到主角手上，2026-10-26 用户定） */
		bool bDirect = false;
		/** 谋划的献策：哪一桩谋划、献的那一组敕令 */
		int32 Scheme = INDEX_NONE;
		TArray<FString> Bundle;
		/** 案的主题是差事时差事的 Id（2.0 落地 C1-2） */
		int32 Ref = INDEX_NONE;
		/** 直接递进这一卷（令拟案拟回来的，内容审核第 2 批） */
		int32 Case = INDEX_NONE;
	};

	FDocArg NodeArg(const TCHAR* Name, FNetNode Node) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Node; A.Node = Node; return A; }
	FDocArg NumArg(const TCHAR* Name, float V) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Number; A.Number = V; return A; }
	FDocArg RawArg(const TCHAR* Name, const FString& S) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Raw; A.Raw = S; return A; }

	/** 递一本：写文书、上奏的人自己瞒不瞒、层层上递（压下 / 改写 / 照递）、密折直达 */
	/** 外交来书谁递：首辅；没有首辅（律令前）就直接到主角这里（2026-10-26 用户定），主角是王也照收 */
	void ForeignCourier(const FXWWorld& World, FCivilizationHandle Civ, FDraft& D)
	{
		D.Author = Minister(World, Civ);
		if (D.Author.IsSet()) { return; }
		D.Author = World.GetProtagonist();
		D.bDirect = true;
	}

	int32 Submit(FXWWorld& World, const FDraft& D)
	{
		const FMemorialCauseDef* Cause = FindCause(D.Cause);
		const FPerson* Author = Alive(World, D.Author);
		const FCivilizationHandle Civ = Author ? Author->Civilization : FCivilizationHandle();   // 递给上奏的人自己那一国的王（L8c5）
		if (Cause && Civ.IsSet() && !Cause->bAI && !World.IsPlayerControlled(Civ)) { return INDEX_NONE; }   // 别国只递要王拍板的（用户定 4 乙）
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!Cause || !Civ.IsSet() || !King.IsSet() || !Author || Author->Civilization != Civ || (D.Author == King && !D.bDirect)) { return INDEX_NONE; }
		const FMemorialParams& P = Params();

		// 文书：说出口的话与心声；瞒就把说出口的值往好里改
		FDocument Doc;
		Doc.Kind = TEXT("Memorial");
		Doc.Speaker = FNetNode::Of(D.Author);
		Doc.Audience.Add(FNetNode::Of(King));
		FDocFact Fact;
		Fact.Key = TEXT("Amount");
		Fact.About = D.Subject.IsSet() ? FNetNode::Of(D.Subject) : FNetNode::Of(D.Author);
		Fact.TrueValue = D.Amount;
		Fact.StatedValue = D.Amount;
		const bool bConceal = !D.bNoLie && Cause->Badness > 0.0f && ConcealWill(World, D.Author, Civ, Cause->Badness) >= P.ConcealLine;
		if (D.bForceLie)
		{
			Fact.StatedValue = D.Stated;
			Fact.Status = EFactStatus::Concealed;
		}
		else if (bConceal)
		{
			Fact.StatedValue = D.Amount * (1.0f - P.ConcealShare);
			Fact.Status = EFactStatus::Concealed;
		}
		Doc.Facts.Add(Fact);
		if (D.Hidden > 0.0f)
		{
			FDocFact Graft;
			Graft.Key = TEXT("Graft");
			Graft.About = FNetNode::Of(D.Author);
			Graft.TrueValue = D.Hidden;
			Graft.StatedValue = 0.0f;
			Graft.Status = EFactStatus::Concealed;
			Doc.Facts.Add(Graft);
		}
		const FString Base = FString::Printf(TEXT("Memo.%s"), *D.Cause.ToString());
		Doc.Said.Source = EWordingSource::Template;
		Doc.Said.Key = XWDocs::PickTemplateKey(Doc, *(Base + TEXT(".Said")));
		Doc.Said.Args = D.Args;
		Doc.Inner.Source = EWordingSource::Template;
		Doc.Inner.Key = XWDocs::PickTemplateKey(Doc, *(Base + TEXT(".Inner")));
		Doc.Inner.Args = D.Args;
		Doc.bPinned = true;

		FMemorial M;
		M.Id = World.Memorials.NextId++;
		M.Cause = D.Cause;
		M.Form = Cause->Form;
		M.Civ = Civ;
		M.Author = D.Author;
		M.Subject = D.Subject;
		M.bUrgent = Cause->bUrgent;
		M.Turn = World.GetCurrentTurn();
		M.Deadline = Cause->Turns > 0 ? M.Turn + Cause->Turns : 0;
		M.Proposal = D.Proposal;
		M.OnReject = D.OnReject;
		M.Scheme = D.Scheme;
		M.Bundle = D.Bundle;
		M.Original = XWDocs::Write(World, MoveTemp(Doc));
		M.Document = M.Original;
		M.Holder = King;

		// 密折：耳目直达；耳目越多越不密（每多一位，他上级知道的几率 +10%，知道了怨恨他）
		M.bSecret = XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Eyes"), FNetNode::Of(D.Author)) || XWOffices::ServesIn(World, D.Author, TEXT("Inst.Audit"));   // 审计院的官不用另外特许（原监察，2.0 落地 B7）
		if (M.bSecret)
		{
			int32 Eyes = 0;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(King))) { for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Eyes")) && Alive(World, T.Target.AsPerson())) { ++Eyes; } } }
			const float Leak = FMath::Max(0, Eyes - 1) * P.EyesLeakPct;
			const uint32 Hash = HashCombine(GetTypeHash(D.Author), ::GetTypeHash(M.Id * 2654435761u));
			const FPersonHandle Up = NextUp(World, Civ, D.Author);
			if (Leak > 0.0f && Up != King && (Hash % 10000u) / 100.0f < Leak) { XWNetwork::Add(World, FNetNode::Of(Up), TEXT("Hatred"), FNetNode::Of(D.Author), P.EyesLeakResentment, TEXT("SecretMemorialLeaked")); }
		}
		else
		{
			// 层层上递：牵连到自己、心里又不向着王的压下；牵连自己但还向着王的改写成「一切如常」
			FPersonHandle H = NextUp(World, Civ, D.Author);
			for (int32 Guard = 0; Guard < 6 && H.IsSet() && H != King; ++Guard)
			{
				if (Involves(World, M, H))
				{
					if (WillToward(World, H, Civ) < 0.0f)
					{
						M.Status = EMemorialStatus::Suppressed;
						M.Holder = H;
						break;
					}
					TArray<FDocFact> Changes;
					FDocFact Change;
					Change.Key = TEXT("Amount");
					Change.StatedValue = 0.0f;   // 坏消息整个不提
					Changes.Add(Change);
					FDocText Said;
					Said.Source = EWordingSource::Template;
					Said.Key = TEXT("Memo.AllWell.Said");
					FDocText EditorInner;
					EditorInner.Source = EWordingSource::Template;
					EditorInner.Key = TEXT("Memo.AllWell.EditorInner");
					const int32 Altered = XWDocs::Alter(World, M.Document, H, Changes, Said, EditorInner);
					if (Altered != INDEX_NONE) { M.Document = Altered; }
				}
				H = NextUp(World, Civ, H);
			}
		}
		const int32 Id = M.Id;
		const bool bArrived = M.Status == EMemorialStatus::Pending;
		if (bArrived) { if (D.Case != INDEX_NONE) { XWCases::Append(World, M, D.Case); } else { XWCases::File(World, M, D.Ref); } }   // 递到王手里的归卷（2.0 落地 C1-2；压下的不进；令拟案的直接进那一卷）
		World.Memorials.List.Add(MoveTemp(M));
		if (bArrived)
		{
			FWorldEvent E;
			E.Kind = EWorldEventKind::MemorialSubmitted;
			E.Civ = Civ;
			E.Person = D.Author;
			E.Other = D.Subject;
			E.Id = D.Cause;
			E.Count = Id;
			XWEvents::Note(World, MoveTemp(E));
		}
		return Id;
	}

	/** 这一回合同一事由、同一个人已经递过（同一回合挨了几下只递一本） */
	bool SubmittedThisTurn(const FXWWorld& World, FName Cause, FPersonHandle Author, FPersonHandle Subject)
	{
		const int32 Turn = World.GetCurrentTurn();
		const FPerson* A = World.GetEntities().FindPerson(Author);
		const FCivilizationHandle Civ = A ? A->Civilization : FCivilizationHandle();   // 换了国的不算（L8c5）
		return World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Turn == Turn && M.Cause == Cause && M.Author == Author && M.Subject == Subject && M.Civ == Civ; });
	}

	/** 这个事由同一个人在他现在那一国还有一本没批完（换了国的不算，L8c5：别国也收奏章） */
	bool HasOpen(const FXWWorld& World, FName Cause, FPersonHandle Author, FPersonHandle Subject)
	{
		const FPerson* A = World.GetEntities().FindPerson(Author);
		const FCivilizationHandle Civ = A ? A->Civilization : FCivilizationHandle();
		return World.Memorials.List.ContainsByPredicate([&](const FMemorial& M)
			{ return M.Cause == Cause && M.Author == Author && M.Subject == Subject && M.Civ == Civ && (M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held); });
	}

	void TrySubmit(FXWWorld& World, FDraft&& D)
	{
		if (!D.Author.IsSet() || SubmittedThisTurn(World, D.Cause, D.Author, D.Subject)) { return; }
		Submit(World, D);
	}

	/** 同上，返回奏章 Id（没递返回 INDEX_NONE；内容审核第 2 批：递了才记的计数用它） */
	int32 TrySubmitId(FXWWorld& World, FDraft&& D)
	{
		if (!D.Author.IsSet() || SubmittedThisTurn(World, D.Cause, D.Author, D.Subject)) { return INDEX_NONE; }
		return Submit(World, D);
	}

	/** 附带的提议：下一道敕令 */
	FMemorialProposal EdictProposal(FName Edict, FPersonHandle Target)
	{
		FMemorialProposal P;
		P.Verb = ECommandVerb::IssueEdict;
		P.Id = Edict;
		P.Target = Target;
		return P;
	}

	/** 这本奏章是不是这座城递上来的（上奏的人住在那座城，或说的是那座城的城主） */
	void Inspect(FXWWorld& World, FCivilizationHandle Civ, FCityHandle City, FPersonHandle Inspector);
	void InspectCase(FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FPersonHandle Inspector);

	/** 审计院每年巡察（2.0 落地 B7-4）：首都以外的城，按去年贪得多的先查，同样多的按登记序；一年查 Count 座 */
	void InspectDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		Cities.RemoveAll([&World](FCityHandle C) { const FCity* X = World.GetCities().Find(C); return !X || X->bIsCapital; });
		auto GraftOf = [&World](FCityHandle C) { const FCityRevenue* L = XWRevenue::Find(World, C); return L ? L->LastGraft.Get(EYieldType::Gold) : 0.0f; };
		Algo::StableSortBy(Cities, [&GraftOf](FCityHandle C) { return -GraftOf(C); });
		if (XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("InspectFiefFirst"), 0.0f) > 0.0f)   // 按田奉纳令：封地先查（内容审核第 5 批）
		{
			Algo::StableSortBy(Cities, [&World](FCityHandle C) { return XWOffices::GetFiefLord(World, C).IsSet() ? 0 : 1; });
		}
		for (int32 I = 0; I < FMath::Min(Count, Cities.Num()); ++I) { Inspect(World, Civ, Cities[I], Doer); }
	}

	struct FDutyRegistrar { FDutyRegistrar() { XWInstitutions::RegisterDuty(TEXT("Duty.Inspect"), &InspectDuty); } } GInspectDuty;

	/** 圣职监察院的弹劾（内容审核第 4 批）：巡察查出过贪的本国人，由主事写弹劾进案卷；对头党的先写；同一对人开着的不再递 */
	void ImpeachDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		const int32 DoerFaction = XWFactions::FindFactionOf(World, Doer);
		TArray<FPersonHandle> Targets;
		for (FPersonHandle H : C->People) { if (H != Doer && XWRevenue::GetExposed(World, H) > 0.0f && !HasOpen(World, TEXT("Impeach"), Doer, H)) { Targets.Add(H); } }
		Algo::StableSortBy(Targets, [&World, DoerFaction](FPersonHandle H) { const int32 F = XWFactions::FindFactionOf(World, H); return F != INDEX_NONE && F != DoerFaction ? 0 : 1; });   // 偏打对头的党
		int32 Filed = 0;
		for (FPersonHandle H : Targets)
		{
			if (Count > 0 && Filed >= Count) { break; }
			FDraft D;
			D.Cause = TEXT("Impeach");
			D.Author = Doer;
			D.Subject = H;
			D.Amount = XWRevenue::GetExposed(World, H);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(H)));
			D.Proposal = EdictProposal(TEXT("Demote"), H);
			TrySubmit(World, MoveTemp(D));
			++Filed;
		}
	}
	struct FImpeachRegistrar { FImpeachRegistrar() { XWInstitutions::RegisterDuty(TEXT("Duty.Impeach"), &ImpeachDuty); } } GImpeachDuty;

	bool FromCity(const FXWWorld& World, const FMemorial& M, FCityHandle City)
	{
		const FPerson* A = World.GetEntities().FindPerson(M.Author);
		const FCityHandle Home = World.GetCities().GetCityOf(M.Author).IsSet() ? World.GetCities().GetCityOf(M.Author) : (A ? A->FromCity : FCityHandle());
		return Home == City;
	}

	/**
	 * 巡察一事办成（内容审核第 1 批，用户 11-12 定甲）：这卷案里递上来的奏章逐份对事实，不实的王看到真数（心声算读过）；
	 * 有不实的就在案卷上记一笔（下一朝交定罪，不当场处置），写一份钉住的查明报告
	 */
	void InspectCase(FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FPersonHandle Inspector)
	{
		FDocCase* Case = World.Documents.Cases.FindByPredicate([Thread](const FDocCase& X) { return X.Thread == Thread; });
		if (!Case || Case->Civ != Civ) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		FDocument Report;
		Report.Kind = TEXT("InspectReport");
		Report.Thread = Thread;
		Report.Speaker = FNetNode::Of(Inspector);
		Report.Audience.Add(FNetNode::Of(King));
		Report.Said.Source = EWordingSource::Template;
		Report.Said.Key = TEXT("Memo.InspectCaseReport.Said");
		Report.bPinned = true;
		for (FMemorial& M : World.Memorials.List)
		{
			if (!Case->Memorials.Contains(M.Id) || IsTruthful(World, M)) { continue; }
			M.bInnerRead = true;   // 王看到真数
			Case->bFoundFalse = true;
			FDocFact Fact;
			Fact.Key = TEXT("Amount");
			Fact.About = FNetNode::Of(M.Author);
			if (const FDocument* Doc = XWDocs::Find(World, M.Document); Doc && Doc->Facts.Num() > 0) { Fact.TrueValue = Doc->Facts[0].TrueValue; }
			Fact.StatedValue = Fact.TrueValue;
			Report.Facts.Add(Fact);
			FWorldEvent E;
			E.Kind = EWorldEventKind::InspectFound;
			E.Civ = Civ;
			E.Person = M.Author;
			E.Other = Inspector;
			E.Count = M.Id;
			const FDocument* Original = XWDocs::Find(World, M.Original);
			E.Amount = Original && !XWDocs::IsTruthful(*Original) ? 1.0f : 0.0f;
			XWEvents::Note(World, MoveTemp(E));
		}
		Report.Said.Args.Add(NumArg(TEXT("Count"), (float)Report.Facts.Num()));
		XWDocs::Write(World, MoveTemp(Report));
	}

	/**
	 * 巡查办成（第一版落地 L3d-6）：这座城一年内递上来的奏章逐份对事实，不实的王看到真数（心声算读过）、写一份钉住的查明报告；
	 * 上奏的人自己瞒的（原件就不实）发「巡查查明」并让本国人对他轻蔑（贪污被揭发那一类；L4 起截留贪污也在这里查）
	 */
	void Inspect(FXWWorld& World, FCivilizationHandle Civ, FCityHandle City, FPersonHandle Inspector)
	{
		const int32 Since = World.GetCurrentTurn() - FMath::Max(1, World.AgingParams.TurnsPerYear);
		const FPersonHandle King = World.GetRulerOf(Civ);
		FDocument Report;
		Report.Kind = TEXT("InspectReport");
		Report.Speaker = FNetNode::Of(Inspector);
		Report.Audience.Add(FNetNode::Of(King));
		Report.Said.Source = EWordingSource::Template;
		Report.Said.Key = TEXT("Memo.InspectReport.Said");
		Report.Said.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(City)));
		Report.bPinned = true;
		TArray<FPersonHandle> Liars, Grafters;
		for (FMemorial& M : World.Memorials.List)
		{
			if (M.Civ != Civ || M.Turn < Since || !FromCity(World, M, City) || IsTruthful(World, M)) { continue; }
			M.bInnerRead = true;   // 王看到真数
			const FDocument* Original = XWDocs::Find(World, M.Original);
			const bool bLied = Original && !XWDocs::IsTruthful(*Original);
			if (bLied && M.Cause == TEXT("TaxReport"))   // 年账里瞒的贪污（L4-4）：记下能追缴的数
			{
				for (const FDocFact& F : Original->Facts) { if (F.Key == TEXT("Graft") && F.TrueValue > 0.0f) { XWRevenue::NoteExposed(World, M.Author, F.TrueValue); Grafters.AddUnique(M.Author); } }
			}
			FDocFact Fact;
			Fact.Key = TEXT("Amount");
			Fact.About = FNetNode::Of(M.Author);
			if (const FDocument* Doc = XWDocs::Find(World, M.Document); Doc && Doc->Facts.Num() > 0) { Fact.TrueValue = Doc->Facts[0].TrueValue; }
			Fact.StatedValue = Fact.TrueValue;
			Report.Facts.Add(Fact);
			FWorldEvent E;
			E.Kind = EWorldEventKind::InspectFound;
			E.Civ = Civ;
			E.City = City;
			E.Person = M.Author;
			E.Other = Inspector;
			E.Count = M.Id;
			E.Amount = bLied ? 1.0f : 0.0f;
			XWEvents::Note(World, MoveTemp(E));
			if (bLied) { Liars.AddUnique(M.Author); }
		}
		if (!World.IsPlayerControlled(Civ))   // 别国不收年账奏章（只阅的不递，L8c5）：巡查直接对这座城去年的年账，查出的贪污记进能追缴的数（L8c8-4）
		{
			const FCityRevenue* Ledger = XWRevenue::Find(World, City);
			const float Graft = Ledger ? Ledger->LastGraft.Get(EYieldType::Gold) : 0.0f;
			if (Ledger && Ledger->LastGrafter.IsSet() && Graft > 0.0f && XWRevenue::GetExposed(World, Ledger->LastGrafter) <= 0.0f)
			{
				XWRevenue::NoteExposed(World, Ledger->LastGrafter, Graft);
				Grafters.AddUnique(Ledger->LastGrafter);
				Liars.AddUnique(Ledger->LastGrafter);
				FWorldEvent E;
				E.Kind = EWorldEventKind::InspectFound;
				E.Civ = Civ;
				E.City = City;
				E.Person = Ledger->LastGrafter;
				E.Other = Inspector;
				E.Count = INDEX_NONE;
				E.Amount = 1.0f;
				XWEvents::Note(World, MoveTemp(E));
			}
		}
		if (World.IsPlayerControlled(Civ))   // 多抽（内容审核第 2 批）：去年年账里封君多拿的那一份，记进能追缴的数，圣职监察院（没有就首辅）告他
		{
			const FCityRevenue* L = XWRevenue::Find(World, City);
			const FPersonHandle Lord = L ? L->LastFiefSkimmer : FPersonHandle();
			if (Lord.IsSet() && L->LastFiefSkim > 0.0f && Alive(World, Lord) && XWRevenue::GetExposed(World, Lord) <= 0.0f)
			{
				XWRevenue::NoteExposed(World, Lord, L->LastFiefSkim);
				Grafters.AddUnique(Lord);
				Liars.AddUnique(Lord);
				FDraft D;
				D.Cause = TEXT("FiefSkim");
				D.Author = XWOffices::GetHead(World, Civ, TEXT("Inst.Audit"));
				if (!D.Author.IsSet() || D.Author == King) { D.Author = Minister(World, Civ); }
				D.Subject = Lord;
				D.bNoLie = true;
				D.Proposal = EdictProposal(TEXT("Recover"), Lord);
				D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Lord)));
				if (D.Author.IsSet() && D.Author != Lord) { TrySubmit(World, MoveTemp(D)); }
			}
		}
		Report.Said.Args.Add(NumArg(TEXT("Count"), (float)Report.Facts.Num()));
		XWDocs::Write(World, MoveTemp(Report));
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const float Contempt = XWParams::Get<FEdictParams>().ExposedLieContempt;
		for (FPersonHandle Liar : Liars)   // 故意瞒报：本国人看轻他；贪污被揭发看得更轻，王握他把柄（L4-4）
		{
			const bool bGraft = Grafters.Contains(Liar);
			const float Amount = bGraft ? XWParams::Get<FRevenueParams>().GraftContempt : Contempt;
			for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>()) { if (H != Liar && Alive(World, H)) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(Liar), Amount, bGraft ? FName(TEXT("GraftExposed")) : FName(TEXT("LieExposed"))); } }
			if (bGraft && King.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(King), TEXT("Leverage"), FNetNode::Of(Liar), true, TEXT("GraftExposed")); }
		}
		for (FPersonHandle Grafter : Grafters) { XWRevenue::Recover(World, Grafter); }   // 查出多少拿多少（内容审核第 8 批，D7-4 第三节）：巡察查出的贪当场追回国库，不再从奖池凭空给钱
	}

	/** 天灾（第一版落地 L7c）：受灾的城主报灾、分城再请赈济或减免；本国最高的祭司（司祭以上）递异象，心里信不信是天意看他向不向着王 */
	void OnDisaster(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		const FCity* City = World.GetCities().Find(Event.City);
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!City || City->Civilization != Civ) { return; }
		const EDisasterKind Kind = XWDisasters::KindOfChronicle(Event.Count);
		const FString KindId = GetDisasterKindId(Kind);
		const FString Name = XWText::Str(*(TEXT("Memo.Disaster.Kind.") + KindId));
		FPersonHandle Governor = GovernorOf(World, Event.City);
		if (!Alive(World, Governor) || Governor == King) { Governor = Minister(World, Civ); }
		if (Governor.IsSet())
		{
			FDraft D;
			D.Cause = TEXT("Disaster");
			D.Author = Governor;
			D.Subject = Governor;
			D.Amount = FMath::Max(1.0f, Event.Amount);
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Disaster"), Name));
			D.Args.Add(RawArg(TEXT("Loss"), XWText::Str(*(TEXT("Memo.Disaster.Loss.") + KindId))));
			TrySubmit(World, MoveTemp(D));
		}
		// 请示：请拨赈济金（估的数），估不出数的请减免上交；首都的库就是国库，不请
		if (!City->bIsCapital && Governor.IsSet() && GovernorOf(World, Event.City) == Governor)
		{
			FDraft D;
			D.Cause = TEXT("ReliefRequest");
			D.Author = Governor;
			D.Subject = Governor;
			D.bNoLie = true;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Disaster"), Name));
			const float Relief = FMath::RoundToFloat(Event.Amount);
			if (Relief > 0.0f)
			{
				D.Amount = Relief;
				D.Proposal = EdictProposal(TEXT("Subsidize"), FPersonHandle());
				D.Proposal.Amount = Relief;
				D.Args.Add(RawArg(TEXT("Ask"), XWText::Fmt(TEXT("Memo.ReliefRequest.Ask.Subsidize"), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Relief)))));
			}
			else if (XWRevenue::CanGrantRemission(World, Civ, Event.City))
			{
				D.Proposal = EdictProposal(TEXT("Remission"), FPersonHandle());
				D.Args.Add(RawArg(TEXT("Ask"), XWText::Str(TEXT("Memo.ReliefRequest.Ask.Remission"))));
			}
			D.Proposal.TargetCity = Event.City;
			if (D.Proposal.IsSet() && !HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
		}
		// 异象：本国序列最高的祭司（司祭以上，王除外）
		FPersonHandle Priest;
		ESequenceRank Best = ESequenceRank::Believer;
		if (const FCivilization* C = World.GetEntities().FindCivilization(Civ))
		{
			for (FPersonHandle H : C->People)   // 名单序：同序列取先入籍的
			{
				const FPerson* P = Alive(World, H);
				if (P && H != King && P->Rank > Best) { Best = P->Rank; Priest = H; }
			}
		}
		if (Priest.IsSet())
		{
			FDraft D;
			D.Cause = TEXT("DisasterOmen");
			D.Author = Priest;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Disaster"), Name));
			D.Args.Add(RawArg(TEXT("Belief"), XWText::Str(WillToward(World, Priest, Civ) < 0.0f ? TEXT("Memo.DisasterOmen.Believe") : TEXT("Memo.DisasterOmen.Doubt"))));
			TrySubmit(World, MoveTemp(D));
		}
	}

	// --- 第一批新事由（2.0 落地 C1-3，汇总第 43 条：只做读现有状态就能判的 10 条；只有犹格之国递） ---------------

	/** 机构办事的人；机构没立或没人就是首辅（宫务大臣） */
	FPersonHandle HeadOr(const FXWWorld& World, FCivilizationHandle Civ, const TCHAR* Institution)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FPersonHandle H = XWOffices::GetHead(World, Civ, Institution);
		return H.IsSet() && H != King ? H : Minister(World, Civ);
	}

	/**
	 * 量刑（内容审核第 2 批，用户 11-12 定甲）：瞒的比例低罚俸、中降职、高下狱；拟的人（戒律署，没立就圣职监察院，再没有就首辅）
	 * 在乎他就轻一档、恨他过线就重一档，轻到底就不带；没官可降的降职改罚俸。查不到原件的（城的年账直接查出的贪）按中间那档
	 */
	FMemorialProposal SentenceFor(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Accused, int32 MemorialId)
	{
		const FMemorialParams& P = Params();
		float Ratio = 0.5f * (P.SentenceDockRatio + P.SentenceDemoteRatio);
		if (const FMemorial* M = Find(World, MemorialId))
		{
			if (const FDocument* Doc = XWDocs::Find(World, M->Original); Doc && Doc->Facts.Num() > 0)
			{
				const FDocFact& F = Doc->Facts[0];
				Ratio = FMath::Abs(F.TrueValue - F.StatedValue) / FMath::Max(1.0f, FMath::Abs(F.TrueValue));
			}
		}
		int32 Step = Ratio < P.SentenceDockRatio ? 1 : Ratio < P.SentenceDemoteRatio ? 2 : 3;
		FPersonHandle Judge = XWOffices::GetHead(World, Civ, TEXT("Inst.Justice"));
		if (!Judge.IsSet()) { Judge = HeadOr(World, Civ, TEXT("Inst.Audit")); }
		if (Judge.IsSet() && Judge != Accused)
		{
			if (XWNetwork::Cares(World, Judge, Accused, P.DraftCareLine)) { --Step; }
			else if (XWNetwork::Get(World, FNetNode::Of(Judge), TEXT("Hatred"), FNetNode::Of(Accused)) >= P.DraftHateLine) { ++Step; }
		}
		Step = FMath::Min(Step, 3);
		if (Step == 2 && !XWOffices::GetOffice(World, Accused)) { Step = 1; }
		if (Step <= 0) { return FMemorialProposal(); }
		return EdictProposal(Step == 1 ? FName(TEXT("DockPay")) : Step == 2 ? FName(TEXT("Demote")) : FName(TEXT("Imprison")), Accused);
	}

	void FirstBatchOnEvent(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		auto PersonOfCiv = [&](FPersonHandle H) { const FPerson* P = Alive(World, H); return P && P->Civilization == Civ && H != King; };
		switch (Event.Kind)
		{
		case EWorldEventKind::CityChangedHands:   // 城破请示（突发）：本国攻下一座城，城主（没有就首辅）请示怎么处置
		{
			if (Event.Civ != Civ || Event.Count != 1) { break; }
			FDraft D;
			D.Cause = TEXT("CitySacked");
			D.Author = GovernorOf(World, Event.City);
			if (!PersonOfCiv(D.Author)) { D.Author = HeadOr(World, Civ, TEXT("Inst.War")); }
			D.Subject = D.Author;
			D.bNoLie = true;
			D.Proposal.TargetCity = Event.City;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::Captured:   // 俘虏处置（突发）：本国关押了别国的人，俘获他的人（没有就首辅）请示
		{
			if (Event.Civ != Civ || Event.OtherCiv == Civ) { break; }
			FDraft D;
			D.Cause = TEXT("CaptiveDisposal");
			D.Author = PersonOfCiv(Event.Other) ? Event.Other : HeadOr(World, Civ, TEXT("Inst.War"));
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::OfficialRetired:   // 告老：告老的官上表求恩
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Person)) { break; }
			FDraft D;
			D.Cause = TEXT("Retire");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.bNoLie = true;
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::InspectFound:   // 贪腐线索：巡查查明故意瞒报，审计院（没有就首辅）告他
		{
			if (Event.Civ != Civ || Event.Amount < 1.0f || !PersonOfCiv(Event.Person)) { break; }
			FDraft D;
			const FMemorial* Lie = Find(World, Event.Count);   // 瞒灾追责（内容审核第 2 批）：瞒的是报灾、请赈济、灾异的异象，同一套量刑
			const bool bDisaster = Lie && (Lie->Cause == TEXT("Disaster") || Lie->Cause == TEXT("ReliefRequest") || Lie->Cause == TEXT("DisasterOmen"));
			D.Cause = bDisaster ? FName(TEXT("DisasterCoverup")) : FName(TEXT("GraftLead"));
			D.Author = HeadOr(World, Civ, TEXT("Inst.Audit"));
			if (D.Author == Event.Person) { break; }
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Proposal = SentenceFor(World, Civ, Event.Person, Event.Count);   // 带量刑（内容审核第 2 批）：王准不占，改刑占
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::PactChanged:   // 施压的后续（突发）：别国对本国施压，外交（没有就首辅）请示
		{
			if (Event.OtherCiv != Civ || !Event.Id.ToString().StartsWith(TEXT("Pressure."))) { break; }
			FDraft D;
			D.Cause = TEXT("PressureFollowup");
			D.Author = HeadOr(World, Civ, TEXT("Inst.ForeignFaith"));
			D.Subject = D.Author;
			D.bNoLie = true;
			D.Proposal.TargetCiv = Event.Civ;
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Event.Civ)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::FiefVacant:   // 袭爵（袭爵与封地上限，用户 11-11）：世袭的封君死了，最年长的成年子女递一卷，准了他袭爵
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Other)) { break; }
			FDraft D;
			D.Cause = TEXT("PeerSuccession");
			D.Author = Event.Other;
			D.Subject = Event.Other;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("ConfirmFiefHeir"), Event.Other);
			D.Proposal.TargetCity = Event.City;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::ExploreFound:   // 神迹可闯：本国发现了一处探索点，管探索的（没有就首辅）请示派不派人
		{
			if (Event.Civ != Civ) { break; }
			FDraft D;
			D.Cause = TEXT("WonderOpen");
			D.Author = HeadOr(World, Civ, TEXT("Inst.ForeignFaith"));
			D.Subject = D.Author;
			D.bNoLie = true;
			D.Args.Add(RawArg(TEXT("Site"), Event.OtherName));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		default: break;
		}
	}

	/** 年头：请拨款、欠俸、荐人、机构主事 */
	void FirstBatchYear(FXWWorld& World, FCivilizationHandle Civ)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);

		// 请拨款：城库亏空的分城，城主请国库拨钱
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities)
		{
			const FPersonHandle Gov = GovernorOf(World, CH);
			if (CH == Capital || !Gov.IsSet() || Gov == King || XWHoldings::Get(World, FHolder::OfCity(CH), EYieldType::Gold) >= 0.0f || HasOpen(World, TEXT("FundRequest"), Gov, Gov)) { continue; }
			FDraft D;
			D.Cause = TEXT("FundRequest");
			D.Author = Gov;
			D.Subject = Gov;
			D.bNoLie = true;
			D.Proposal.TargetCity = CH;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
			TrySubmit(World, MoveTemp(D));
		}

		// 欠俸：欠着俸的官自己上书
		for (FPersonHandle H : CivData->People)
		{
			if (H == King || !Alive(World, H) || !XWOffices::GetOffice(World, H) || HasOpen(World, TEXT("UnpaidSalary"), H, H)) { continue; }
			bool bOwed = false;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
			{
				for (const FRelationTie& T : Book->Ties) { if (XWNetwork::GetCount(World, FNetNode::Of(H), T.Target, TEXT("Arrears")) > 0) { bOwed = true; break; } }
			}
			if (!bOwed) { continue; }
			FDraft D;
			D.Cause = TEXT("UnpaidSalary");
			D.Author = H;
			D.Subject = H;
			D.bNoLie = true;
			TrySubmit(World, MoveTemp(D));
		}

		// 机构主事：立了的机构主事空着，首辅请王定人；荐人：王任免的官有空缺，内政部（没有就首辅）荐一位（一年荐一位）
		bool bRecommended = false;
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (!XWOffices::IsKingLevel(O) || !XWOffices::IsOfficeOpen(World, Civ, O) || O.Line == EOfficeLine::Governor || O.Line == EOfficeLine::Envoy) { continue; }
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Civ, O.Id, Holders);
			if (Holders.Num() >= XWOffices::GetSeatLimit(World, Civ, O)) { continue; }
			if (O.bHead && !O.Institution.IsNone())
			{
				const FPersonHandle Author = Minister(World, Civ);
				if (!Author.IsSet() || XWOffices::GetHead(World, Civ, O.Institution) == Author) { continue; }
				FDraft D;
				D.Cause = TEXT("InstitutionHead");
				D.Author = Author;
				D.Subject = Author;
				D.bNoLie = true;
				D.Proposal.Id = O.Institution;   // 案的主题：哪个机构
				D.Args.Add(RawArg(TEXT("Office"), O.DisplayName));
				if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
				continue;
			}
			if (bRecommended || !XWOffices::HasOfficialRoom(World, Civ)) { continue; }
			const FPersonHandle Author = HeadOr(World, Civ, TEXT("Inst.Interior"));
			const FPersonHandle Pick = Author.IsSet() ? XWOffices::PickForOffice(World, Civ, O, Author) : FPersonHandle();
			if (!Pick.IsSet() || Pick == Author || HasOpen(World, TEXT("Recommend"), Author, Pick)) { continue; }
			FDraft D;
			D.Cause = TEXT("Recommend");
			D.Author = Author;
			D.Subject = Pick;
			D.bNoLie = true;
			D.Proposal.Verb = ECommandVerb::AppointOffice;   // 准了就任他（内容审核第 2 批）；案的主题是这个官（人选之争并进同一卷）
			D.Proposal.Target = Pick;
			D.Proposal.Id = O.Id;
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Pick)));
			D.Args.Add(RawArg(TEXT("Office"), O.DisplayName));
			TrySubmit(World, MoveTemp(D));
			bRecommended = true;
			// 人选之争（内容审核第 2 批）：别的朋党的头领照自己的挑法挑出的是他那一党的人，也递一本，进同一卷；王准哪本就任哪个
			const int32 PickOrg = XWFactions::FindFactionOf(World, Pick);
			TSet<int32> SeenOrgs;
			for (FPersonHandle H : CivData->People)
			{
				const int32 Org = XWFactions::FindFactionOf(World, H);
				if (Org == INDEX_NONE || Org == PickOrg || SeenOrgs.Contains(Org)) { continue; }
				SeenOrgs.Add(Org);
				const FPersonHandle Head = XWFactions::GetHead(World, Org);
				const FPerson* HP = Alive(World, Head);
				if (!HP || HP->Civilization != Civ || Head == King) { continue; }
				const FPersonHandle Own = XWOffices::PickForOffice(World, Civ, O, Head);
				if (!Own.IsSet() || Own == Pick || XWFactions::FindFactionOf(World, Own) != Org) { continue; }
				FDraft F;
				F.Cause = TEXT("AppointDispute");
				F.Author = Head;
				F.Subject = Own;
				F.bNoLie = true;
				F.Proposal.Verb = ECommandVerb::AppointOffice;
				F.Proposal.Target = Own;
				F.Proposal.Id = O.Id;
				F.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Own)));
				F.Args.Add(NodeArg(TEXT("Rival"), FNetNode::Of(Pick)));
				F.Args.Add(RawArg(TEXT("Office"), O.DisplayName));
				TrySubmit(World, MoveTemp(F));
			}
		}
	}

	// --- 第二批新事由（内容审核第 2 批，2026-11-12；方案 DevDocs/5-Flow/Plans/方案草稿/内容审核/批2-案与事由.md 第五、七节；只有犹格之国递） ---------

	void SecondBatchOnEvent(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FMemorialParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		auto Ours = [&](FPersonHandle H) { const FPerson* X = Alive(World, H); return X && X->Civilization == Civ && H != King ? X : nullptr; };
		switch (Event.Kind)
		{
		case EWorldEventKind::Promoted:   // 晋升之争：同一阶对他较劲最深、过线的那位求优先晋升
		{
			if (!Ours(Event.Person) || Event.Count <= 0) { break; }
			const ESequenceRank Was = (ESequenceRank)(Event.Count - 1);
			FPersonHandle Best;
			float BestRival = P.PromoteRivalLine;
			for (FPersonHandle H : CivData->People)
			{
				const FPerson* X = Ours(H);
				if (!X || H == Event.Person || X->Rank != Was || !XWLifeStage::IsAdult(*X)) { continue; }
				const float R = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Rivalry"), FNetNode::Of(Event.Person));
				if (R >= BestRival) { BestRival = R; Best = H; }
			}
			if (!Best.IsSet() || HasOpen(World, TEXT("PromotionDispute"), Best, Best)) { break; }
			FDraft D;
			D.Cause = TEXT("PromotionDispute");
			D.Author = Best;
			D.Subject = Best;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("PromoteFirst"), Best);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::RivalFound:   // 情敌：有官或有爵的人发现配偶有了第三者，告第三者（拆散）
		{
			const FPerson* Me = Ours(Event.Person);
			const FPerson* Third = Ours(Event.Other);
			const FPersonHandle Spouse = XWKin::GetSpouse(World, Event.Person);
			if (!Me || !Third || !Spouse.IsSet() || !XWLifeStage::IsRomanceAge(*Me) || !XWLifeStage::IsRomanceAge(*Third)) { break; }
			if (!XWOffices::GetOffice(World, Event.Person) && XWOffices::GetTitleRank(World, Event.Person) <= 0) { break; }
			FDraft D;
			D.Cause = TEXT("RivalPlea");
			D.Author = Event.Person;
			D.Subject = Event.Other;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("Separate"), Event.Other);
			D.Proposal.People.Add(Spouse);
			D.Proposal.Slot = 0;   // 流放第三者
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Other)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::ErrandEnded:   // 暗害案：本国人私下暗害本国人败露，戒律署（没有就受害人那座城的城主，再没有就首辅）告主谋
		{
			const FErrand* E = XWErrands::Find(World, Event.Count);
			if (!E || E->Goal != FName(TEXT("PrivatePlot")) || E->Exposures <= 0 || !Ours(E->Leader)) { break; }
			const FPersonHandle Victim = E->Target.AsPerson();
			if (!Ours(Victim) && !(Victim.IsSet() && World.Deceased.Find(Victim))) { break; }
			FDraft D;
			D.Cause = TEXT("PlotCase");
			D.Author = XWOffices::GetHead(World, Civ, TEXT("Inst.Justice"));
			if (!Ours(D.Author)) { D.Author = GovernorOf(World, World.GetCities().GetCityOf(Victim)); }
			if (!Ours(D.Author)) { D.Author = Minister(World, Civ); }
			if (!D.Author.IsSet() || D.Author == E->Leader) { break; }
			D.Subject = E->Leader;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("Imprison"), E->Leader);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(E->Leader)));
			D.Args.Add(NodeArg(TEXT("Victim"), E->Target));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::Captured:   // 喊冤：本国人进了本国的黯影地牢，对他好感过线的配偶、父母、子女递一次（求特赦）
		{
			if (Event.Civ != Civ || Event.OtherCiv != Civ || !Ours(Event.Person)) { break; }
			TArray<FPersonHandle> Kin;
			if (const FPersonHandle S = XWKin::GetSpouse(World, Event.Person); S.IsSet()) { Kin.Add(S); }
			TArray<FNetNode> Nodes;
			XWNetwork::FindSubjectsToward(World, FNetNode::Of(Event.Person), TEXT("Father"), Nodes);
			XWNetwork::FindSubjectsToward(World, FNetNode::Of(Event.Person), TEXT("Mother"), Nodes);
			for (const FNetNode& N : Nodes) { Kin.AddUnique(N.AsPerson()); }
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Event.Person)))
			{
				for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Father")) || T.HasLabel(TEXT("Mother"))) { Kin.AddUnique(T.Target.AsPerson()); } }
			}
			for (FPersonHandle K : Kin)
			{
				if (!Ours(K) || XWNetwork::Get(World, FNetNode::Of(K), TEXT("Affection"), FNetNode::Of(Event.Person)) < P.InnocenceLine) { continue; }
				FDraft D;
				D.Cause = TEXT("InnocencePlea");
				D.Author = K;
				D.Subject = Event.Person;
				D.bNoLie = true;
				D.Proposal = EdictProposal(TEXT("Pardon"), Event.Person);
				D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
				TrySubmit(World, MoveTemp(D));
				break;
			}
			break;
		}
		case EWorldEventKind::CityChangedHands:   // 请封：本国的人攻下一座城（新建的见下），那座城是王领、不是首都，他还封得
		case EWorldEventKind::CityFounded:
		{
			if (Event.Civ != Civ || (Event.Kind == EWorldEventKind::CityChangedHands && Event.Count != 1) || !Ours(Event.Person)) { break; }
			const FCity* City = World.GetCities().Find(Event.City);
			if (!City || City->bIsCapital || XWOffices::GetFiefLord(World, Event.City).IsSet() || !XWOffices::CanEnfeoffTo(World, Event.City, Event.Person)) { break; }
			FDraft D;
			D.Cause = TEXT("FiefPlea");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("Enfeoff"), Event.Person);
			D.Proposal.TargetCity = Event.City;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::Chronicle:   // 丧仪：本国重要的人死了（编年史「重要人物死去」），最年长的成年子女（没有就配偶）求赐葬
		{
			if ((EChronicleKind)Event.ChronicleKind != EChronicleKind::NotableDied || Event.Civ != Civ || Event.Person == King) { break; }
			FPersonHandle Author = XWOffices::GetEldestChild(World, Event.Person, Civ);
			if (!Ours(Author)) { Author = XWKin::GetSpouse(World, Event.Person); }
			if (!Ours(Author)) { break; }
			FDraft D;
			D.Cause = TEXT("FuneralPlea");
			D.Author = Author;
			D.Subject = Author;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("Funeral"), Event.Person);
			D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		default: break;
		}
	}

	/** 年头：请战、国库告急、拟罪、来使求见、替子孙求路、外神教门滋事、机构揽权、动乱、爱慕者陈情 */
	void SecondBatchYear(FXWWorld& World, FCivilizationHandle Civ)
	{
		if (Civ != XWYogStart::FindYogCivilization(World)) { return; }
		const FMemorialParams& P = Params();
		const FPersonHandle King = World.GetRulerOf(Civ);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { return; }
		auto Ours = [&](FPersonHandle H) { const FPerson* X = Alive(World, H); return X && X->Civilization == Civ && H != King ? X : nullptr; };
		const int32 Now = World.GetCurrentTurn();
		const int32 TurnsPerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		// 请战：本国对它记的怨到线、没在打；本国武官里对它的王恨最深、过线的那位请宣战
		for (FCivilizationHandle K : Civs)
		{
			if (K == Civ || XWRelations::IsAtWar(World.GetEntities(), Civ, K) || XWRelations::GetGrievance(World, Civ, K) < P.WarPleaGrievance) { continue; }
			const FPersonHandle Their = World.GetRulerOf(K);
			FPersonHandle Best;
			float BestHate = P.WarPleaHate;
			for (FPersonHandle H : CivData->People)
			{
				if (!Ours(H)) { continue; }
				TArray<const FOfficeDef*> Offices;
				XWOffices::GetOffices(World, H, Offices);
				if (!Offices.ContainsByPredicate([](const FOfficeDef* O) { return O->Line == EOfficeLine::Military; })) { continue; }
				const float Hate = Their.IsSet() ? XWNetwork::Get(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(Their)) : 0.0f;
				if (Hate >= BestHate) { BestHate = Hate; Best = H; }
			}
			if (!Best.IsSet() || HasOpen(World, TEXT("WarPlea"), Best, Best)) { continue; }
			FDraft D;
			D.Cause = TEXT("WarPlea");
			D.Author = Best;
			D.Subject = Best;
			D.bNoLie = true;
			FWarRecord Goal;
			if (!XWPacts::PickGoal(World, Civ, K, { EWarGoalKind::City, EWarGoalKind::Gold, EWarGoalKind::Person, EWarGoalKind::Vassal }, Goal)) { continue; }
			D.Proposal = EdictProposal(TEXT("DeclareWar"), Goal.Person);
			D.Proposal.TargetCiv = K;
			D.Proposal.TargetCity = Goal.City;
			D.Proposal.Amount = Goal.Amount;
			D.Proposal.Ids.Add(FName(GetWarGoalKindId((EWarGoalKind)Goal.Kind)));
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(K)));
			TrySubmit(World, MoveTemp(D));
		}

		// 国库告急：国库的金币不够下一年的官俸
		{
			float Payroll = 0.0f;
			for (FPersonHandle H : CivData->People) { if (Ours(H)) { Payroll += XWRevenue::GetSalary(World, H); } }
			Payroll *= TurnsPerYear * P.TreasuryLowYears;
			const FPersonHandle Author = HeadOr(World, Civ, TEXT("Inst.Treasury"));
			if (Payroll > 0.0f && Author.IsSet() && XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold) < Payroll && !HasOpen(World, TEXT("TreasuryLow"), Author, Author))
			{
				FDraft D;
				D.Cause = TEXT("TreasuryLow");
				D.Author = Author;
				D.Subject = Author;
				D.bNoLie = true;
				D.Args.Add(NumArg(TEXT("Gold"), FMath::RoundToFloat(Payroll)));
				TrySubmit(World, MoveTemp(D));
			}
		}

		// 拟罪：立了戒律署，黯影地牢里关着的本国人（年头判）；拟的人在乎他拟释放、恨他过线拟处死，都不是不递
		if (const FPersonHandle Judge = XWOffices::GetHead(World, Civ, TEXT("Inst.Justice")); XWInstitutions::IsFounded(World, Civ, TEXT("Inst.Justice")) && Ours(Judge))
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Civ, Cities);
			for (FCityHandle CH : Cities)
			{
				TArray<FPersonHandle> Held;
				XWCaptives::GetCaptivesIn(World, CH, Held);
				for (FPersonHandle H : Held)
				{
					if (!Ours(H) || H == Judge || HasOpen(World, TEXT("SentenceDraft"), Judge, H)) { continue; }
					FName Sentence;
					if (XWNetwork::Cares(World, Judge, H, P.DraftCareLine)) { Sentence = TEXT("Release"); }
					else if (XWNetwork::Get(World, FNetNode::Of(Judge), TEXT("Hatred"), FNetNode::Of(H)) >= P.DraftHateLine) { Sentence = TEXT("Execute"); }
					if (Sentence.IsNone()) { continue; }
					FDraft D;
					D.Cause = TEXT("SentenceDraft");
					D.Author = Judge;
					D.Subject = H;
					D.bNoLie = true;
					D.Proposal = EdictProposal(Sentence, H);
					D.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(H)));
					TrySubmit(World, MoveTemp(D));
				}
			}
		}

		// 来使求见：别国派驻在本国的驻使，那国对本国的态度比去年变了过线
		TArray<FNetNode> Envoys;
		XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), TEXT("Envoy"), Envoys);
		for (const FNetNode& N : Envoys)
		{
			const FPerson* E = Alive(World, N.AsPerson());
			if (!E || !E->Civilization.IsSet() || E->Civilization == Civ) { continue; }
			const FCivilizationHandle K = E->Civilization;
			const float Opinion = XWDiplomacy::GetOpinion(World, K, Civ);
			const float* Last = World.Memorials.EnvoyOpinion.Find(K);
			if (Last && FMath::Abs(Opinion - *Last) >= P.EnvoyShift && !HasOpen(World, TEXT("EnvoyAudience"), N.AsPerson(), N.AsPerson()))
			{
				FDraft D;
				D.Cause = TEXT("EnvoyAudience");
				D.Author = N.AsPerson();
				D.Subject = N.AsPerson();
				D.bNoLie = true;
				D.bDirect = true;
				D.Proposal.TargetCiv = K;   // 案的主题：那一国（不带提议）
				D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(K)));
				TrySubmit(World, MoveTemp(D));
			}
			World.Memorials.EnvoyOpinion.Add(K, Opinion);
		}

		// 替子孙求路：年纪到线的封君，爵还不世袭、有成年子女，求准世袭
		for (FPersonHandle H : CivData->People)
		{
			const FPerson* X = Ours(H);
			if (!X || X->Age < P.HeirPleaAge || XWOffices::GetTitleRank(World, H) <= 0 || XWOffices::IsHereditary(World, H) || !XWOffices::GetEldestChild(World, H, Civ).IsSet() || HasOpen(World, TEXT("HeirPlea"), H, H)) { continue; }
			FDraft D;
			D.Cause = TEXT("HeirPlea");
			D.Author = H;
			D.Subject = H;
			D.bNoLie = true;
			D.Proposal = EdictProposal(TEXT("GrantHereditary"), H);
			TrySubmit(World, MoveTemp(D));
		}

		// 外神教门滋事（并进了信仰动荡）、动乱：按城判，比去年（年终奏报存的去年）
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (!City) { continue; }
			FPersonHandle Gov = GovernorOf(World, CH);
			if (!Ours(Gov)) { Gov = FPersonHandle(); }
			int32 Believers = 0, Other = 0;
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* X = Alive(World, H);
				if (!X || !X->MainGod.IsSet()) { continue; }
				++Believers;
				if (X->MainGod != CivData->PrimaryGod) { ++Other; }
			}
			const uint8 Share = City->GetPopulation() > 0 ? (uint8)FMath::RoundToInt(100.0f * Other / City->GetPopulation()) : 0;
			FCityYearSnapshot& Snap = World.Memorials.LastYear.FindOrAdd(CH);
			const FPersonHandle CultAuthor = Gov.IsSet() ? Gov : HeadOr(World, Civ, TEXT("Inst.ForeignFaith"));
			if (Share >= FMath::RoundToInt(100.0f * P.CultShare) && Snap.CultPct < FMath::RoundToInt(100.0f * P.CultShare) && CultAuthor.IsSet())
			{
				FDraft D;
				D.Cause = TEXT("CultUnrest");
				D.Author = CultAuthor;
				D.Subject = CultAuthor;
				D.bNoLie = true;
				D.Proposal.TargetCity = CH;   // 案的主题：这座城（不带提议）
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Args.Add(NumArg(TEXT("Share"), (float)Share));
				TrySubmit(World, MoveTemp(D));
			}
			Snap.CultPct = Share;

			// 动乱（突发）：民心档掉到骚动或疯乱、去年还不是；城主请赈灾（他押运，数额照人口）
			const uint8 Level = (uint8)XWSerenity::ComputeCityMorale(CH, World).Level;
			const FPersonHandle UnrestAuthor = Gov.IsSet() ? Gov : Minister(World, Civ);
			if (Level >= (uint8)ESerenityLevel::Turmoil && Snap.Morale < (uint8)ESerenityLevel::Turmoil && UnrestAuthor.IsSet())
			{
				FDraft D;
				D.Cause = TEXT("Unrest");
				D.Author = UnrestAuthor;
				D.Subject = UnrestAuthor;
				D.bNoLie = true;
				D.Proposal = EdictProposal(TEXT("Relief"), FPersonHandle());
				D.Proposal.TargetCity = CH;
				D.Proposal.Actor = UnrestAuthor;
				D.Proposal.Amount = FMath::RoundToFloat(City->GetPopulation() * P.UnrestReliefPerPop);
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Args.Add(RawArg(TEXT("Morale"), GetSerenityLevelName((ESerenityLevel)Level)));
				TrySubmit(World, MoveTemp(D));
			}
		}

		// 机构揽权：立了的机构有主事的每年权势 +1（交办那一笔在处理案时加）；过线递一次、清零重攒
		for (const FInstitutionDef& I : XWInstitutions::GetAll())
		{
			if (!XWInstitutions::IsFounded(World, Civ, I.Id)) { continue; }
			const int32 Org = XWInstitutions::GetOrganization(World, Civ, I.Id);
			if (Org == INDEX_NONE) { continue; }
			const FNetNode OrgNode = FNetNode::OfOrganization(Org);
			if (XWOffices::GetHead(World, Civ, I.Id).IsSet()) { XWNetwork::AddCount(World, OrgNode, FNetNode::Of(Civ), TEXT("InstSway"), 1); }
			const int32 Sway = XWNetwork::GetCount(World, OrgNode, FNetNode::Of(Civ), TEXT("InstSway"));
			if (Sway < P.SwayLine) { continue; }
			FPersonHandle Author = I.Id == FName(TEXT("Inst.Audit")) ? Minister(World, Civ) : HeadOr(World, Civ, TEXT("Inst.Audit"));
			if (!Ours(Author)) { continue; }
			FDraft D;
			D.Cause = TEXT("InstitutionSway");
			D.Author = Author;
			D.Subject = Author;
			D.bNoLie = true;
			D.Proposal.Id = I.Id;   // 案的主题：这个机构（不带提议）
			D.Args.Add(RawArg(TEXT("Institution"), I.DisplayName));
			if (TrySubmitId(World, MoveTemp(D)) != INDEX_NONE) { XWNetwork::AddCount(World, OrgNode, FNetNode::Of(Civ), TEXT("InstSway"), -Sway); }
		}

		// 爱慕者陈情：满 18 岁的本国人对主角的爱慕过线，每人隔几年至多一次（记在他对主角的计数「上次陈情」）
		const FPersonHandle Hero = World.GetProtagonist();
		for (FPersonHandle H : CivData->People)
		{
			const FPerson* X = Alive(World, H);
			if (!X || H == Hero || X->Civilization != Civ || !XWLifeStage::IsRomanceAge(*X) || !Hero.IsSet()) { continue; }
			if (XWNetwork::Get(World, FNetNode::Of(H), TEXT("Love"), FNetNode::Of(Hero)) < P.AdmirerLine) { continue; }
			const int32 Last = XWNetwork::GetCount(World, FNetNode::Of(H), FNetNode::Of(Hero), TEXT("AdmirerPlea"));
			if (Last > 0 && Now - Last < P.AdmirerYears * TurnsPerYear) { continue; }
			FDraft D;
			D.Cause = TEXT("AdmirerPlea");
			D.Author = H;
			D.Subject = H;
			D.bNoLie = true;
			if (TrySubmitId(World, MoveTemp(D)) != INDEX_NONE) { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(Hero), TEXT("AdmirerPlea"), Now - Last); }
		}
	}

	// --- 听世界事件 -----------------------------------------------------------------

	void OnEventFor(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event)
	{
		const FPersonHandle King = World.GetRulerOf(Civ);
		auto PersonOfCiv = [&](FPersonHandle H) { const FPerson* P = Alive(World, H); return P && P->Civilization == Civ; };
		auto CityOfCiv = [&](FCityHandle C) { const FCity* City = World.GetCities().Find(C); return City && City->Civilization == Civ; };
		FirstBatchOnEvent(World, Civ, Event);   // 2.0 落地 C1-3
		SecondBatchOnEvent(World, Civ, Event);   // 内容审核第 2 批

		switch (Event.Kind)
		{
		case EWorldEventKind::ErrandAdvanced:
		case EWorldEventKind::ErrandEnded:   // 差事禀报：敕令派的（王下的令）才报
		{
			const FErrand* E = XWErrands::Find(World, Event.Count);
			if (!E || E->Issuer != FNetNode::Of(King) || E->Kind.ToString().StartsWith(TEXT("TileWork")) || !PersonOfCiv(E->Leader)) { break; }
			FDraft D;
			D.Ref = Event.Count;
			D.Author = E->Leader;
			D.Subject = E->Leader;
			D.Args.Add(RawArg(TEXT("Errand"), XWData::Text(TEXT("ErrandKinds"), E->Kind.ToString(), TEXT("Name"))));
			if (Event.Kind == EWorldEventKind::ErrandAdvanced) { D.Cause = TEXT("ErrandProgress"); D.Amount = E->Progress; }
			else if (Event.Amount >= 0.0f) { D.Cause = TEXT("ErrandDone"); D.Amount = Event.Amount + 1.0f; }
			else { D.Cause = E->Exposures > 0 ? FName(TEXT("ErrandExposed")) : FName(TEXT("ErrandFailed")); D.Amount = (float)E->Exposures; }
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::SchemeEnded:
		{
			if (Event.Civ != Civ) { break; }
			FDraft D;
			D.Cause = TEXT("SchemeEnded");
			D.Author = Minister(World, Civ);
			D.Amount = Event.Amount;
			D.Args.Add(RawArg(TEXT("Goal"), XWData::Text(TEXT("SchemeGoals"), Event.Id.ToString(), TEXT("Name"))));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::CityAttacked:   // 边警：本国的城挨打
		{
			if (!CityOfCiv(Event.City)) { break; }
			FDraft D;
			D.Cause = TEXT("CityAttacked");
			D.Author = GovernorOf(World, Event.City);
			D.Subject = D.Author;
			D.Amount = 1.0f;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::TaxYear:   // 年账（L4-4）：城主报这座城今年该交、交了多少；贪了的一定瞒（报的「该交」就是交了的数），只截留的按瞒意
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Person) || Event.Person == King) { break; }
			const FCityRevenue* R = XWRevenue::Find(World, Event.City);
			if (!R) { break; }
			FDraft D;
			D.Cause = TEXT("TaxReport");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.Amount = R->Due.Get(EYieldType::Gold);
			const float Graft = R->Graft.Get(EYieldType::Gold);
			if (Graft > 0.01f) { D.bForceLie = true; D.Stated = R->Paid.Get(EYieldType::Gold); D.Hidden = Graft; }
			else if (R->Withheld.Get(EYieldType::Gold) <= 0.01f) { D.bNoLie = true; }
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(NumArg(TEXT("Paid"), R->Paid.Get(EYieldType::Gold)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::CityPlanEmptied:   // 营建献策（L4-8，N5b）：新城有了城主、规划排空时，城主按自己的估分排一份
		{
			const FCity* City = World.GetCities().Find(Event.City);
			if (!City || City->Civilization != Civ || City->bIsCapital) { break; }
			const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
			if (!PersonOfCiv(Governor) || Governor == King) { break; }
			FCityPlan Plan;
			XWCityPlans::Suggest(World, Event.City, Plan.Items);
			if (Plan.Items.Num() == 0) { break; }
			FString List;
			for (const FCityPlanItem& I : Plan.Items) { if (!List.IsEmpty()) { List += XWText::Str(TEXT("Memo.BuildPlan.Join")); } List += XWCityPlans::Describe(I); }
			FDraft D;
			D.Cause = TEXT("BuildPlan");
			D.Author = Governor;
			D.Subject = Governor;
			D.Amount = (float)Plan.Items.Num();
			D.bNoLie = true;
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Args.Add(RawArg(TEXT("Plan"), List));
			D.Proposal = EdictProposal(TEXT("AdoptPlan"), FPersonHandle());
			D.Proposal.TargetCity = Event.City;
			if (HasOpen(World, D.Cause, D.Author, D.Subject)) { break; }
			XWCityPlans::SetProposed(World, Event.City, Plan);
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::RemissionRequested:   // 请示少交（L4-2）：城库连着几回合是负的，城主请降一档
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Person) || Event.Person == King) { break; }
			FDraft D;
			D.Cause = TEXT("RemissionRequest");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.Amount = -XWHoldings::Get(World, FHolder::OfCity(Event.City), EYieldType::Gold);
			D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City)));
			D.Proposal = EdictProposal(TEXT("Remission"), FPersonHandle());
			D.Proposal.TargetCity = Event.City;
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
			break;
		}
		case EWorldEventKind::SacrificePlea:   // 求情（第一版落地 L5b）：要被献上的本国人自己递；准了不献，驳了照献（不再求情）
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Person)) { break; }
			FDraft D;
			D.Cause = TEXT("SacrificePlea");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.bNoLie = true;
			D.Amount = 100.0f;
			D.Args.Add(RawArg(TEXT("God"), World.GetGods().Find(Event.God) ? World.GetGods().Find(Event.God)->Name : FString()));
			D.OnReject.Verb = ECommandVerb::Sacrifice;
			D.OnReject.Target = Event.Person;
			D.OnReject.Id = Event.Id;
			D.OnReject.bFlag = true;
			if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { Submit(World, D); }
			break;
		}
		case EWorldEventKind::FactionPetition:   // 派系联名上书（L3d-5）：头领递，提议就是要求（撤国策 / 立储），急
		{
			if (Event.Civ != Civ || !PersonOfCiv(Event.Person)) { break; }
			FDraft D;
			D.Cause = TEXT("FactionPetition");
			D.Author = Event.Person;
			D.Subject = Event.Person;
			D.Amount = 100.0f;
			D.Proposal.Verb = Event.Id.IsNone() ? ECommandVerb::NameHeir : Event.Id == TEXT("Dismiss") ? ECommandVerb::IssueEdict : ECommandVerb::RevokePolicy;
			D.Proposal.Id = Event.Id == TEXT("Dismiss") ? FName(TEXT("Demote")) : Event.Id;   // 罢官走敕令「降职」（2.0 落地 B7-8）
			D.Proposal.Target = Event.Other;
			D.Proposal.Slot = Event.Count;   // 派系组织 Id：批完告诉派系
			if (const FPolicyDef* Def = XWPolicies::Find(Event.Id)) { D.Args.Add(RawArg(TEXT("Demand"), XWText::Fmt(TEXT("Memo.FactionPetition.Revoke"), TEXT("Policy"), FText::FromString(Def->DisplayName)))); }
			else if (Event.Id == TEXT("Dismiss")) { D.Args.Add(RawArg(TEXT("Demand"), XWText::Fmt(TEXT("Memo.FactionPetition.Dismiss"), TEXT("Who"), FText::FromString(Alive(World, Event.Other) ? Alive(World, Event.Other)->Name : FString())))); }
			else { D.Args.Add(RawArg(TEXT("Demand"), XWText::Fmt(TEXT("Memo.FactionPetition.Heir"), TEXT("Who"), FText::FromString(Alive(World, Event.Other) ? Alive(World, Event.Other)->Name : FString())))); }
			if (Submit(World, D) == INDEX_NONE) { XWFactions::OnPetitionAnswered(World, Event.Count, false); }   // 递不上去（被压下也算递了）：当作驳
			// 两派互斗（内容审核第 2 批，犹格之国）：要罢的是别的朋党的头领，他反诉罢对方头领，进同一卷（主题是上书的那一党）
			if (Event.Id == TEXT("Dismiss") && Civ == XWYogStart::FindYogCivilization(World) && PersonOfCiv(Event.Other) && Event.Other != King)
			{
				const int32 OtherOrg = XWFactions::FindFactionOf(World, Event.Other);
				if (OtherOrg != INDEX_NONE && OtherOrg != Event.Count && XWFactions::GetHead(World, OtherOrg) == Event.Other)
				{
					FDraft F;
					F.Cause = TEXT("FactionFeud");
					F.Author = Event.Other;
					F.Subject = Event.Person;
					F.bNoLie = true;
					F.Proposal = EdictProposal(TEXT("Demote"), Event.Person);
					F.Proposal.Slot = Event.Count;
					F.Args.Add(NodeArg(TEXT("Target"), FNetNode::Of(Event.Person)));
					TrySubmit(World, MoveTemp(F));
				}
			}
			break;
		}
		case EWorldEventKind::GodGazed:   // 异象：本国的人被神注视
		{
			if (!PersonOfCiv(Event.Person) || Event.Person == King) { break; }
			FDraft D;
			D.Cause = TEXT("Omen");
			D.Author = Event.Person;
			D.Args.Add(NodeArg(TEXT("God"), FNetNode::Of(Event.God)));
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::Promoted:
		{
			if (!PersonOfCiv(Event.Person) || Event.Person == King) { break; }
			FDraft D;
			D.Cause = TEXT("Promoted");
			D.Author = Event.Person;
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::EdictDone:
			if (Event.Id == TEXT("Inspect") && Event.Civ == Civ) { Inspect(World, Event.Civ, Event.City, Event.Person); }   // 巡查办成（L3d-6）
			if (Event.Id == TEXT("Inspect")) { break; }
			if (Event.Id == TEXT("InspectCase") && Event.Civ == Civ) { InspectCase(World, Event.Civ, FMath::RoundToInt(Event.Amount), Event.Person); }   // 巡察一事（内容审核第 1 批；Amount = 案号）
			if (Event.Id == TEXT("InspectCase")) { break; }
			[[fallthrough]];   // 往下：谢恩
		case EWorldEventKind::GovernorAppointed:   // 谢恩：受了赏、恩宠、任命的人
		{
			if (Event.Civ != Civ) { break; }
			FPersonHandle Who = Event.Person;
			if (Event.Kind == EWorldEventKind::EdictDone)
			{
				static const TSet<FName> Grace = { TEXT("Reward"), TEXT("GrantAppeasement"), TEXT("Favor"), TEXT("GiftLuxury") };
				if (Event.Id == TEXT("Appoint")) { Who = Event.Other; }
				else if (!Grace.Contains(Event.Id)) { break; }
				// 见王赏好话：表递上来后几回合内赏了递表的人，本国的官员都看在眼里
				if (Event.Id == TEXT("Reward"))
				{
					const int32 Since = World.GetCurrentTurn() - Params().FlatteryTurns;
					const bool bFlattered = World.Memorials.List.ContainsByPredicate([&](const FMemorial& M) { return M.Form == EMemorialForm::Memo && M.Author == Event.Person && M.Turn >= Since; });
					if (bFlattered)
					{
						const int32 Year = FMath::Max(1, World.AgingParams.TurnsPerYear);
						for (FPersonHandle H : World.GetEntities().FindCivilization(Civ)->People)
						{
							const FOfficeDef* O = H != King && Alive(World, H) ? XWOffices::GetOffice(World, H) : nullptr;
							if (O && XWOffices::IsKingLevel(*O)) { XWNetwork::AddCount(World, FNetNode::Of(H), FNetNode::Of(King), TEXT("FlatteryPaid"), 1, Year); }
						}
					}
				}
			}
			if (!PersonOfCiv(Who) || Who == King) { break; }
			FDraft D;
			D.Cause = TEXT("Thanks");
			D.Author = Who;
			TrySubmit(World, MoveTemp(D));
			break;
		}
		case EWorldEventKind::Chronicle:
		{
			const EChronicleKind K = (EChronicleKind)Event.ChronicleKind;
			if (K == EChronicleKind::Disaster) { if (Event.Civ == Civ) { OnDisaster(World, Civ, Event); } break; }   // 天灾（L7c）
			FDraft D;
			if (K == EChronicleKind::CityCaptured && Event.OtherCiv == Civ) { D.Cause = TEXT("CityLost"); }
			else if (K == EChronicleKind::CityDefected && Event.OtherCiv == Civ) { D.Cause = TEXT("CityDefected"); }
			else if (K == EChronicleKind::WarDeclared && Event.OtherCiv == Civ) { D.Cause = TEXT("WarDeclared"); }
			else if (K == EChronicleKind::CityHeld && Event.Civ == Civ) { D.Cause = TEXT("CityHeld"); D.Author = GovernorOf(World, Event.City); }
			else { break; }
			if (!D.Author.IsSet()) { D.Author = Minister(World, Civ); }
			D.Amount = 1.0f;
			if (Event.City.IsSet()) { D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(Event.City))); }
			if (Event.Civ.IsSet()) { D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Event.Kind == EWorldEventKind::Chronicle && D.Cause == TEXT("CityHeld") ? Event.OtherCiv : Event.Civ))); }
			TrySubmit(World, MoveTemp(D));
			break;
		}
		default: break;
		}
	}

	/** 每一国的王都收（L8c5）：有王的国各看一遍 */
	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs) { if (World.GetRulerOf(Civ).IsSet()) { OnEventFor(World, Civ, Event); } }
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr);

	/** 失望：留中太久、过期 */
	void Disappoint(FXWWorld& World, const FMemorial& M, float Affection, float Respect, FName Reason)
	{
		const FPersonHandle King = World.GetRulerOf(M.Civ);
		if (!Alive(World, M.Author) || !King.IsSet()) { return; }
		if (Affection != 0.0f) { XWNetwork::Add(World, FNetNode::Of(M.Author), TEXT("Affection"), FNetNode::Of(King), -Affection, Reason); }
		if (Respect != 0.0f) { XWNetwork::Add(World, FNetNode::Of(M.Author), TEXT("Respect"), FNetNode::Of(King), -Respect, Reason); }
	}

	/** 外交来书：别国提交易、提议和 → 首辅递请示（准 = 答应） */
	void CollectLetters(FXWWorld& World, FCivilizationHandle Civ)
	{
		TSet<FString> Live;
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Other : Civs)
		{
			const FCivilization* O = World.GetEntities().FindCivilization(Other);
			if (!O || Other == Civ) { continue; }
			for (int32 Kind = 0; Kind < 2; ++Kind)
			{
				const bool bDeal = Kind == 0;
				const FDiplomaticTie* Tie = bDeal ? nullptr : O->Relations.Find(Civ);
				FDealOffer Offer;   // 交易提议是文书（L7a-1）
				if (bDeal ? !XWDiplomacy::FindDealOffer(World, Other, Civ, Offer) : !(Tie && Tie->PeaceOfferTurn != INDEX_NONE)) { continue; }
				const FString Key = FString::Printf(TEXT("%s:%d.%d"), bDeal ? TEXT("Deal") : TEXT("Peace"), Other.Index, Other.Generation);
				Live.Add(Key);
				if (World.Memorials.Letters.Contains(Key)) { continue; }
				FMemorialProposal Yes, No;
				Yes.TargetCiv = No.TargetCiv = Other;
				if (bDeal) { Yes.Verb = No.Verb = ECommandVerb::AnswerDeal; Yes.bFlag = true; No.bFlag = false; }
				else { Yes.Verb = ECommandVerb::AcceptPeace; No.Verb = ECommandVerb::RejectPeace; }
				FDraft D;
				D.Cause = bDeal ? FName(TEXT("ForeignDeal")) : FName(TEXT("ForeignPeace"));
				ForeignCourier(World, Civ, D);
				D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
				D.Proposal = Yes;
				D.OnReject = No;
				if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
			}
		}
		// 别国来请结盟（第一版落地 L8c7-2）：首辅递请示，准 = 下敕令「结盟」（对方先请的照答应），驳 = 不理
		for (FCivilizationHandle Other : Civs)
		{
			if (Other == Civ || XWNetwork::GetCount(World, FNetNode::Of(Other), FNetNode::Of(Civ), TEXT("PactAllianceOffer")) <= World.GetCurrentTurn() || XWPacts::AreAllies(World, Civ, Other)) { continue; }
			const FString Key = FString::Printf(TEXT("Alliance:%d.%d"), Other.Index, Other.Generation);
			Live.Add(Key);
			if (World.Memorials.Letters.Contains(Key)) { continue; }
			FDraft D;
			D.Cause = TEXT("ForeignAlliance");
			ForeignCourier(World, Civ, D);
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
			D.Proposal = EdictProposal(TEXT("Alliance"), FPersonHandle());
			D.Proposal.TargetCiv = Other;
			if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
		}
		// 别国来求和亲（突发，内容审核第 2 批）：首辅递请示，准 = 许和亲（照对方提的人），驳 = 回绝（那国对本国态度 −）
		for (FCivilizationHandle Other : Civs)
		{
			if (Other == Civ || XWNetwork::GetCount(World, FNetNode::Of(Other), FNetNode::Of(Civ), TEXT("PactMarriageOffer")) <= World.GetCurrentTurn()) { continue; }
			const FString Key = FString::Printf(TEXT("Marriage:%d.%d"), Other.Index, Other.Generation);
			Live.Add(Key);
			if (World.Memorials.Letters.Contains(Key)) { continue; }
			FDraft D;
			D.Cause = TEXT("MarriagePlea");
			ForeignCourier(World, Civ, D);
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Other)));
			D.Proposal = EdictProposal(TEXT("AcceptMarriage"), FPersonHandle());
			D.Proposal.TargetCiv = Other;
			if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
		}
		// 盟友被宣战、召集我们出兵（第一版落地 L7a-2）：首辅递请示，准 = 出兵援盟，驳 = 不去（背盟）
		for (const FAllyCall& Call : World.Pacts.Calls)
		{
			if (Call.Called != Civ) { continue; }
			const FString Key = FString::Printf(TEXT("AllyCall:%d.%d"), Call.Enemy.Index, Call.Enemy.Generation);
			Live.Add(Key);
			if (World.Memorials.Letters.Contains(Key)) { continue; }
			FDraft D;
			D.Cause = TEXT("AllyCall");
			ForeignCourier(World, Civ, D);
			D.Args.Add(NodeArg(TEXT("Civ"), FNetNode::Of(Call.Ally)));
			D.Args.Add(NodeArg(TEXT("Enemy"), FNetNode::Of(Call.Enemy)));
			D.Proposal = EdictProposal(TEXT("AidAlly"), FPersonHandle());
			D.Proposal.TargetCiv = Call.Enemy;
			D.OnReject = EdictProposal(TEXT("RefuseAlly"), FPersonHandle());
			D.OnReject.TargetCiv = Call.Enemy;
			if (D.Author.IsSet() && Submit(World, D) != INDEX_NONE) { World.Memorials.Letters.Add(Key); }
		}
		// 别国撤回或过期了：信也作废
		for (auto It = World.Memorials.Letters.CreateIterator(); It; ++It)
		{
			if (Live.Contains(*It)) { continue; }
			if (It->StartsWith(TEXT("Marriage:")))   // 求和亲过期：信作废（内容审核第 2 批）
			{
				for (FMemorial& M : World.Memorials.List)
				{
					if ((M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Cause == FName(TEXT("MarriagePlea")) && *It == FString::Printf(TEXT("Marriage:%d.%d"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation))
					{
						M.Status = EMemorialStatus::Expired;
						M.DecidedTurn = World.GetCurrentTurn();
					}
				}
				It.RemoveCurrent();
				continue;
			}
			if (It->StartsWith(TEXT("AllyCall")) || It->StartsWith(TEXT("Alliance:")))
			{
				const bool bAlliance = It->StartsWith(TEXT("Alliance:"));
				for (FMemorial& M : World.Memorials.List)
				{
					if ((M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Cause == FName(bAlliance ? TEXT("ForeignAlliance") : TEXT("AllyCall"))
						&& *It == (bAlliance ? FString::Printf(TEXT("Alliance:%d.%d"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation) : FString::Printf(TEXT("AllyCall:%d.%d"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation)))
					{
						M.Status = EMemorialStatus::Expired;
						M.DecidedTurn = World.GetCurrentTurn();
					}
				}
				It.RemoveCurrent();
				continue;
			}
			const bool bDeal = It->StartsWith(TEXT("Deal"));
			for (FMemorial& M : World.Memorials.List)
			{
				if ((M.Status == EMemorialStatus::Pending || M.Status == EMemorialStatus::Held) && M.Cause == (bDeal ? FName(TEXT("ForeignDeal")) : FName(TEXT("ForeignPeace"))) && *It == FString::Printf(TEXT("%s:%d.%d"), bDeal ? TEXT("Deal") : TEXT("Peace"), M.Proposal.TargetCiv.Index, M.Proposal.TargetCiv.Generation))
				{
					M.Status = EMemorialStatus::Expired;
					M.DecidedTurn = World.GetCurrentTurn();
				}
			}
			It.RemoveCurrent();
		}
	}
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
	if (Civ.IsSet() && Civ == XWYogStart::FindYogCivilization(World)) { return XWCases::CountOpenSudden(World, Civ); }   // 犹格之国：突发的案处理完才能结束这一年（用户 11-08，C1-5）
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
	if ((Verdict == EMemorialVerdict::Approve || Verdict == EMemorialVerdict::Amend) && !M->Proposal.IsSet() && M->Bundle.Num() == 0 && M->Cause != TEXT("SacrificePlea")) { return Why(TEXT("Command.MemorialNoProposal")); }   // 求情（L5b）：准了就是不献，没有要下的令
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
	Out.Case = M->Case;   // 差事禀报归回这一卷（内容审核第 2 批）
	const bool bPlayer = World.IsPlayerControlled(M->Civ);   // 别国的王批的：以那一国的王的名义、来源规则兜底（L8c5）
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
	/** 给敕令的「改」查这一本（内容审核第 2 批）：敕令那一层不往上调奏章 */
	XWEdicts::FAmendTarget LookupForAmend(const FXWWorld& World, int32 Id, FCivilizationHandle Civ)
	{
		XWEdicts::FAmendTarget T;
		const FMemorial* M = Find(World, Id);
		if (!M || M->Civ != Civ || M->Case == INDEX_NONE || (M->Status != EMemorialStatus::Pending && M->Status != EMemorialStatus::Held)) { return T; }
		T.Case = M->Case;
		T.Cause = M->Cause;
		if (M->Bundle.Num() == 0 && M->Proposal.Verb == ECommandVerb::IssueEdict) { T.ProposalEdict = M->Proposal.Id; }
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
		C.bRescripted = false;   // 每道各花各的精力（用户定）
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
		if (bDelegate) { M->Status = EMemorialStatus::Suppressed; M->Holder = By; M->DecidedBy = By; M->DecidedTurn = World.GetCurrentTurn(); return; }   // 代批的人压下：王看不到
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
	M->DecidedBy = By;
	M->DecidedTurn = World.GetCurrentTurn();
	if (M->Cause == TEXT("FactionPetition")) { XWFactions::OnPetitionAnswered(World, M->Proposal.Slot, Verdict == EMemorialVerdict::Approve || Verdict == EMemorialVerdict::Amend); }   // 联名上书（L3d-5）
	if (M->Cause == TEXT("MarriagePlea") && Verdict == EMemorialVerdict::Reject && M->Proposal.TargetCiv.IsSet())   // 驳了和亲（内容审核第 2 批）：那国对本国态度 −，来书了结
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
	E.Amount = (float)Verdict;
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
	if (!P || P->Civilization != Civ || P->bProtagonist || Person != XWOffices::GetHead(World, Civ, TEXT("Inst.Chamberlain")))   // 只能交给宫务大臣府办事的人（原近臣，2.0 落地 B7）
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
	return P && P->Civilization == M.Civ ? *D : FPersonHandle();   // 代批只有玩家设（别国的王精力不够时由规则兜底当场交近臣，L8c5）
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
	M->DecidedTurn = World.GetCurrentTurn();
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
		if (M.Case != INDEX_NONE) { continue; }   // 进了案的等临世或当场处理，不按奏章的期限过期、不留中失望（2.0 落地 C1-5）
		if (M.Deadline > 0 && Turn >= M.Deadline)   // 过期：按「驳得没理」算一次
		{
			M.Status = EMemorialStatus::Expired;
			M.DecidedTurn = Turn;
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
void TickYearFor(FXWWorld& World, FCivilizationHandle Civ)
{
	SecondBatchYear(World, Civ);   // 内容审核第 2 批：先判（动乱要比去年的民心档，年终奏报下面会把去年的换成今年的）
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
		Now.Morale = (uint8)XWSerenity::ComputeCityMorale(CH, World).Level;
		Now.Governor = XWGovernor::GetGovernor(World, *City);
		if (const FCityYearSnapshot* Last = World.Memorials.LastYear.Find(CH); Last && Now.Governor.IsSet() && Now.Governor != King)
		{
			const int32 Delta = Now.Population - Last->Population;
			const bool bPop = Last->Population > 0 && FMath::Abs((float)Delta) >= P.YearChangeShare * Last->Population;
			if (bPop || Now.Morale != Last->Morale || Now.Governor != Last->Governor)
			{
				FDraft D;
				D.Cause = TEXT("YearReport");
				D.Author = Now.Governor;
				D.Subject = Now.Governor;
				D.Amount = (float)Delta;
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Args.Add(NumArg(TEXT("Population"), (float)Now.Population));
				D.Args.Add(RawArg(TEXT("Morale"), GetSerenityLevelName((ESerenityLevel)Now.Morale)));
				TrySubmit(World, MoveTemp(D));
			}
		}
		if (const FCityYearSnapshot* Old = World.Memorials.LastYear.Find(CH)) { Now.CultPct = Old->CultPct; }   // 外神信众占比由第二批事由记
		World.Memorials.LastYear.Add(CH, Now);

		// 请愿：民心跌到不安以下，城里推一个人出来（2.0 落地 B5：惶惑并进不安）
		if (Now.Morale >= (uint8)ESerenityLevel::Uneasy)
		{
			for (FPersonHandle H : City->Citizens)
			{
				if (H == Now.Governor || H == King || !Alive(World, H)) { continue; }
				FDraft D;
				D.Cause = TEXT("Petition");
				D.Author = H;
				D.Subject = Now.Governor;
				D.Amount = (float)Now.Morale;
				D.Args.Add(NodeArg(TEXT("City"), FNetNode::Of(CH)));
				D.Proposal = EdictProposal(TEXT("Amnesty"), FPersonHandle());
				if (!HasOpen(World, D.Cause, D.Author, D.Subject)) { TrySubmit(World, MoveTemp(D)); }
				break;
			}
		}
	}

	// 官员：请安、弹劾（告老 L9c 删了：本作求突破延寿，2026-10-30 用户定）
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
		for (FPersonHandle B : Officials)   // 弹劾：恨同僚，或握着他的把柄，或嫉妒情敌（第一版落地 L6）
		{
			if (A == B) { continue; }
			const float Grudge = XWNetwork::Get(World, FNetNode::Of(A), TEXT("Hatred"), FNetNode::Of(B));   // 怨恨并进恨（2.0 落地 B4-4）
			const float Line = P.ImpeachGrudge * FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(Civ), TEXT("ImpeachLinePct")).Percent / 100.0f) - (XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("AimRevenge"), FNetNode::Of(B)) ? P.GoalRevengeImpeach : 0.0f);   // 复仇对着他：线降一截（L8c6-7）
			if (Grudge < Line && !XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("Leverage"), FNetNode::Of(B)) && !XWRomance::IsJealousEnough(World, A, B)) { continue; }
			if (HasOpen(World, TEXT("Impeach"), A, B)) { continue; }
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

	// 情爱：本国两个人互为恋人、都还没成婚，求王赐婚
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

	FirstBatchYear(World, Civ);   // 2.0 落地 C1-3
}
}

} // namespace XWMemorials
