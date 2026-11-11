// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CourtDay.h"

#include "Core/XWData.h"
#include "World/Cases.h"
#include "World/Institutions.h"
#include "World/YogStart.h"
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
		if (XWData::LoadCsv(TEXT("CourtSegments.csv"), { TEXT("Id"), TEXT("Order"), TEXT("Requires"), TEXT("Limit"), TEXT("Tutorial") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FCourtSegmentDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				D.Order = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Order"))));
				D.Requires = XWData::ParseIdCell(T, Row, TEXT("Requires"));
				D.Limit = XWData::ParseIdCell(T, Row, TEXT("Limit"));
				D.Tutorial = XWData::ParseIdCell(T, Row, TEXT("Tutorial"));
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
	TArray<XWCourtDay::FOpenListener>& OpenListeners() { static TArray<XWCourtDay::FOpenListener> A; return A; }
}

FCalendar GetCalendarOfTurn(const FXWWorld& World, int32 Turn)
{
	const int32 PerYear = FMath::Max(1, World.AgingParams.TurnsPerYear);
	const int32 PerCourt = FMath::Max(1, World.AgingParams.TurnsPerCourt);
	const int32 Index = FMath::Max(0, Turn - 1);   // 第 1 回合是开局的第 1 年，也是第 1 朝
	FCalendar C;
	C.Year = Index / PerYear + 1;
	C.CourtNo = Index / PerCourt + 1;
	C.bCourtDay = Index % PerCourt == 0;
	return C;
}

bool IsCourtYear(const FXWWorld& World)
{
	return GetCalendarOfTurn(World, World.GetCurrentTurn()).bCourtDay;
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
	if (!C.bCourtDay || World.Court.CourtNo >= C.CourtNo || !PlayerCiv(World).IsSet()) { return false; }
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
	for (FOpenListener L : OpenListeners()) { L(World); }   // 神谕抽牌（C1-8）
	UE_LOG(LogTemp, Log, TEXT("[XW.Court] court %d opens (turn %d)"), World.Court.CourtNo, World.GetCurrentTurn());
}

void AddOpenListener(FOpenListener Listener)
{
	OpenListeners().AddUnique(Listener);
}

bool Next(FXWWorld& World)
{
	if (!IsInCourt(World)) { return false; }
	TArray<const FCourtSegmentDef*> Segs;
	GetSegments(World, PlayerCiv(World), Segs);
	if (++World.Court.Segment >= Segs.Num())
	{
		World.Court.Segment = INDEX_NONE;
		XWCases::OnCourtClosed(World, PlayerCiv(World));   // 还开着的案按诉求走默认走向（C1-5）
		UE_LOG(LogTemp, Log, TEXT("[XW.Court] court %d closes"), World.Court.CourtNo);
		return false;
	}
	return true;
}

} // namespace XWCourtDay
