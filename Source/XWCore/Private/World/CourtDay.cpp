// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CourtDay.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "World/Cases.h"
#include "World/Documents.h"
#include "World/Oracles.h"
#include "World/Institutions.h"
#include "World/YogStart.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWCourtDay
{

namespace
{
	TArray<FCourtSegmentDef>& Rows() { static TArray<FCourtSegmentDef> A; return A; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FCourtSegmentDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("CourtSegments.csv"), { TEXT("Id"), TEXT("Order"), TEXT("Requires"), TEXT("Limit"), TEXT("Tutorial"), TEXT("Fixed") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FCourtSegmentDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				D.Order = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Order"))));
				D.Requires = XWData::ParseIdCell(T, Row, TEXT("Requires"));
				D.Limit = XWData::ParseIdCell(T, Row, TEXT("Limit"));
				D.Tutorial = XWData::ParseIdCell(T, Row, TEXT("Tutorial"));
				XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Fixed")), D.bFixed, OutErrors);
				D.DisplayName = XWData::Text(TEXT("CourtSegments"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				if (!D.Requires.IsNone() && !XWInstitutions::Find(D.Requires)) { OutErrors.Add(T.Where(Row, TEXT("Requires")) + TEXT(" unknown institution")); }
			}
			Out.StableSort([](const FCourtSegmentDef& A, const FCourtSegmentDef& B) { return A.Order < B.Order; });
		}
		Rows() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("CourtSegments"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FCourtSegmentDef& D : Rows()) { D.DisplayName = XWData::Text(TEXT("CourtSegments"), D.Id.ToString(), TEXT("Name")); } });

	FCivilizationHandle PlayerCiv(const FXWWorld& World) { return XWYogStart::FindYogCivilization(World); }
}

FCalendar GetCalendarOfTurn(const FXWWorld& World, int32 Turn)
{
	const int32 PerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
	const int32 PerCourt = FMath::Max(1, World.AgingParams.TurnsPerCourt);
	const int32 Index = FMath::Max(0, Turn - 1);   // 第 1 回合是开局的第 1 年，也是第 1 朝
	FCalendar C;
	C.Year = Index / PerYear + 1;
	C.CourtNo = Index / PerCourt + 1;
	C.bCourtBefore = Index % PerCourt == 0;
	return C;
}

bool IsCourtDue(const FXWWorld& World)
{
	const FCalendar C = GetCalendarOfTurn(World, World.GetCurrentTurn());
	return C.bCourtBefore && World.Court.CourtNo < C.CourtNo && !IsInCourt(World) && PlayerCiv(World).IsSet();
}

bool IsCourtTurn(const FXWWorld& World)
{
	return GetCalendarOfTurn(World, World.GetCurrentTurn()).bCourtBefore;
}

const TArray<FCourtSegmentDef>& GetAllSegments()
{
	if (!Loaded()) { TArray<FString> E; Load(E); XWData::LogErrors(TEXT("CourtSegments"), E); }
	return Rows();
}

void GetSegments(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FCourtSegmentDef*>& Out)
{
	for (const FCourtSegmentDef& D : GetAllSegments())
	{
		if (D.Requires.IsNone() || XWInstitutions::IsFounded(World, Civ, D.Requires)) { Out.Add(&D); }
	}
}

bool IsInCourt(const FXWWorld& World)
{
	return World.Court.Segment != INDEX_NONE;
}

const FCourtSegmentDef* GetCurrentSegment(const FXWWorld& World)
{
	if (!IsInCourt(World)) { return nullptr; }
	TArray<const FCourtSegmentDef*> Segs;
	GetSegments(World, PlayerCiv(World), Segs);
	return Segs.IsValidIndex(World.Court.Segment) ? Segs[World.Court.Segment] : nullptr;
}

bool IsTutorial(const FXWWorld& World)
{
	return World.Court.CourtNo == 1;
}

bool Begin(FXWWorld& World)
{
	const FCalendar C = GetCalendarOfTurn(World, World.GetCurrentTurn());
	if (!IsCourtDue(World)) { return false; }
	World.Court.CourtNo = C.CourtNo - 1;
	Open(World);
	return true;
}

void Open(FXWWorld& World)
{
	++World.Court.CourtNo;
	World.Court.Segment = 0;
	World.Court.EdictsUsed = 0;
	World.Court.SummonsUsed = 0;
	XWCases::PrepareBook(World, PlayerCiv(World));   // 宫务大臣呈册（C1-4）
	XWOracles::OnCourtOpened(World);   // 神谕抽牌（C1-8）
	UE_LOG(LogTemp, Log, TEXT("[XW.Court] court %d opens (turn %d)"), World.Court.CourtNo, World.GetCurrentTurn());
}

bool Next(FXWWorld& World)
{
	if (!IsInCourt(World)) { return false; }
	TArray<const FCourtSegmentDef*> Segs;
	GetSegments(World, PlayerCiv(World), Segs);
	if (++World.Court.Segment >= Segs.Num())
	{
		Finish(World);
		return false;
	}
	return true;
}

bool GoTo(FXWWorld& World, FName Segment)
{
	if (!IsInCourt(World)) { return false; }
	TArray<const FCourtSegmentDef*> Segs;
	GetSegments(World, PlayerCiv(World), Segs);
	const int32 To = Segs.IndexOfByPredicate([Segment](const FCourtSegmentDef* D) { return D->Id == Segment; });
	if (To == INDEX_NONE || Segs[To]->bFixed) { return false; }   // 固定的三段只照次序走
	int32 LastFixed = INDEX_NONE;
	for (int32 I = 0; I < Segs.Num(); ++I) { if (Segs[I]->bFixed) { LastFixed = I; } }
	if (World.Court.Segment < LastFixed) { return false; }   // 固定的三段还没走完
	World.Court.Segment = To;
	return true;
}

bool CanNext(const FXWWorld& World, FString* OutWhy)
{
	auto No = [OutWhy](const TCHAR* Key) { if (OutWhy) { *OutWhy = XWText::Str(Key); } return false; };
	const FCourtSegmentDef* Cur = GetCurrentSegment(World);
	if (!Cur) { return No(TEXT("Command.EdictNotInCourt")); }
	if (!Cur->bFixed) { return No(TEXT("Command.CourtNoNext")); }
	return true;
}

bool CanGoTo(const FXWWorld& World, FName Segment, FString* OutWhy)
{
	auto No = [OutWhy](const FString& Why) { if (OutWhy) { *OutWhy = Why; } return false; };
	if (!IsInCourt(World)) { return No(XWText::Str(TEXT("Command.EdictNotInCourt"))); }
	const FCourtSegmentDef* Def = GetAllSegments().FindByPredicate([Segment](const FCourtSegmentDef& D) { return D.Id == Segment; });
	if (!Def) { return No(XWText::Str(TEXT("Command.CourtNoSegment"))); }
	if (Def->bFixed) { return No(XWText::Str(TEXT("Command.CourtFixedSegment"))); }   // 固定的三段只照次序走，走过的回不去
	if (!Def->Requires.IsNone() && !XWInstitutions::IsFounded(World, PlayerCiv(World), Def->Requires))
	{
		const FInstitutionDef* I = XWInstitutions::Find(Def->Requires);
		return No(XWText::Fmt(TEXT("Command.CourtSegmentLocked"), TEXT("Institution"), FText::FromString(I ? I->DisplayName : Def->Requires.ToString())));
	}
	TArray<const FCourtSegmentDef*> Segs;
	GetSegments(World, PlayerCiv(World), Segs);
	int32 LastFixed = INDEX_NONE;
	for (int32 I = 0; I < Segs.Num(); ++I) { if (Segs[I]->bFixed) { LastFixed = I; } }
	if (World.Court.Segment < LastFixed) { return No(XWText::Str(TEXT("Command.CourtFixedFirst"))); }
	return true;
}

int32 GetYearBeforeCourt(const FXWWorld& World)
{
	return FMath::Max(0, GetCalendarOfTurn(World, World.GetCurrentTurn()).Year - 1);
}

int32 CountUnhandled(const FXWWorld& World)
{
	TArray<const FDocCase*> Book;
	XWCases::GetBook(World, PlayerCiv(World), Book);
	return Book.Num();
}

void Finish(FXWWorld& World)
{
	if (!IsInCourt(World)) { return; }
	World.Court.Segment = INDEX_NONE;
	XWCases::OnCourtClosed(World, PlayerCiv(World));   // 还开着的案按诉求走默认走向（C1-5）
	UE_LOG(LogTemp, Log, TEXT("[XW.Court] court %d closes"), World.Court.CourtNo);
}

} // namespace XWCourtDay

namespace
{
	/** 神谕的「段」办不办得到：这一国有没有这一段（内容审核第 3 批；神谕 L3 不往上调临世 L5，由这里登记） */
	bool HasSegment(const FXWWorld& World, FCivilizationHandle Civ, FName Segment)
	{
		TArray<const FCourtSegmentDef*> Segs;
		XWCourtDay::GetSegments(World, Civ, Segs);
		return Segs.ContainsByPredicate([Segment](const FCourtSegmentDef* S) { return S && S->Id == Segment; });
	}

	/** 临世里下了一道敕令：算在这一段做了决定（密令那一段就靠它） */
	void OnCourtEdict(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::EdictIssued || Event.Civ != XWYogStart::FindYogCivilization(World)) { return; }
		if (const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(World)) { XWOracles::OnSegmentDone(World, Seg->Id); }
	}

	struct FOracleSegmentRegistrar { FOracleSegmentRegistrar() { XWOracles::SetSegmentChecker(&HasSegment); } } GOracleSegment;
	FXWEventListenerRegistrar GCourtEdictListen(&OnCourtEdict, nullptr);
}
