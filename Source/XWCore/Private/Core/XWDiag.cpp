// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWDiag.h"
#include "Core/XWLog.h"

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
	/** 被调的 → 调它的那一段 → 次数（键都是字面量地址） */
	TMap<const void*, TMap<const void*, int32>>& Callers() { static TMap<const void*, TMap<const void*, int32>> M; return M; }
	TMap<const void*, const TCHAR*>& CalleeNames() { static TMap<const void*, const TCHAR*> M; return M; }
}

namespace XWDiag
{

bool IsOn() { return DiagOn(); }

const TCHAR*& CurrentScopeRef() { static const TCHAR* Current = nullptr; return Current; }

void CountCaller(const TCHAR* Callee)
{
	if (!DiagOn()) { return; }
	CalleeNames().FindOrAdd(Callee) = Callee;
	++Callers().FindOrAdd(Callee).FindOrAdd(CurrentScopeRef());
}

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
	UE_LOG(LogXWCore, Display, TEXT("[XW.Perf] turn %d: the last %d turns, ms per turn and calls per turn (nested items overlap)"), Turn, Turns);
	for (int32 I = 0; I < FMath::Min(Top, Sorted.Num()); ++I)
	{
		UE_LOG(LogXWCore, Display, TEXT("[XW.Perf]   %9.2f ms  %9.1f calls  %s"), Sorted[I].Seconds * Per, Sorted[I].Calls / static_cast<double>(FMath::Max(1, Turns)), Sorted[I].Name);
	}
	Times().Reset();
	for (const TPair<const void*, TMap<const void*, int32>>& C : Callers())   // 调它最多的几段（每回合平均次数）
	{
		TArray<TPair<const void*, int32>> Rows;
		for (const TPair<const void*, int32>& R : C.Value) { Rows.Add(R); }
		Rows.Sort([](const TPair<const void*, int32>& A, const TPair<const void*, int32>& B) { return A.Value > B.Value; });
		FString Line;
		for (int32 I = 0; I < FMath::Min(10, Rows.Num()); ++I)
		{
			const TCHAR* From = static_cast<const TCHAR*>(Rows[I].Key);
			Line += FString::Printf(TEXT("%s%s %.0f"), I > 0 ? TEXT(" | ") : TEXT(""), From ? From : TEXT("(top)"), Rows[I].Value / static_cast<double>(FMath::Max(1, Turns)));
		}
		UE_LOG(LogXWCore, Display, TEXT("[XW.Perf] callers of %s: %s"), CalleeNames().FindRef(C.Key), *Line);
	}
	Callers().Reset();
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
