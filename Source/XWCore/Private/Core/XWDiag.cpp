// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWDiag.h"

namespace
{
	struct FTime
	{
		const TCHAR* Name = nullptr;
		double Seconds = 0.0;
		int32 Calls = 0;
	};

	bool& DiagOn() { static bool b = false; return b; }
	/** 键是 `XW_DIAG_SCOPE` 字面量的地址（同一处不变；按地址哈希，不按字符串） */
	TMap<const void*, FTime>& Times() { static TMap<const void*, FTime> M; return M; }
	TMap<FName, TMap<FName, XWDiag::FCount>>& Counts() { static TMap<FName, TMap<FName, XWDiag::FCount>> M; return M; }
}

namespace XWDiag
{

bool IsOn() { return DiagOn(); }

void SetOn(bool bOn)
{
	DiagOn() = bOn;
	if (bOn)
	{
		Times().Reset();
		Counts().Reset();
	}
}

void AddTime(const TCHAR* Name, double Seconds)
{
	FTime& T = Times().FindOrAdd(Name);
	T.Name = Name;
	T.Seconds += Seconds;
	++T.Calls;
}

void DumpTimes(int32 Turn, int32 Turns, int32 Top)
{
	if (Times().Num() == 0) { return; }
	TArray<FTime> Sorted;
	for (const TPair<const void*, FTime>& P : Times()) { Sorted.Add(P.Value); }
	Sorted.Sort([](const FTime& A, const FTime& B) { return A.Seconds > B.Seconds; });
	const double Per = 1000.0 / FMath::Max(1, Turns);
	UE_LOG(LogTemp, Display, TEXT("[XW.Perf] turn %d: the last %d turns, ms per turn and calls per turn (nested items overlap)"), Turn, Turns);
	for (int32 I = 0; I < FMath::Min(Top, Sorted.Num()); ++I)
	{
		UE_LOG(LogTemp, Display, TEXT("[XW.Perf]   %9.2f ms  %9.1f calls  %s"), Sorted[I].Seconds * Per, Sorted[I].Calls / (double)FMath::Max(1, Turns), Sorted[I].Name);
	}
	Times().Reset();
}

void Count(FName Category, FName Id, int32 CivIndex)
{
	if (!DiagOn()) { return; }
	FCount& C = Counts().FindOrAdd(Category).FindOrAdd(Id);
	++C.Total;
	++C.ByCiv.FindOrAdd(CivIndex);
}

const TMap<FName, TMap<FName, FCount>>& GetCounts() { return Counts(); }

} // namespace XWDiag
