// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProductionLedger.h"

#include "Algo/Sort.h"
#include "Core/XWText.h"

const TCHAR* GetBuildBlockReasonName(EBuildBlockReason Reason)
{
	switch (Reason)
	{
	case EBuildBlockReason::None:          return XWText::Ptr(TEXT("Enum.EBuildBlockReason.None"));
	case EBuildBlockReason::DistrictSlots: return XWText::Ptr(TEXT("Enum.EBuildBlockReason.DistrictSlots"));
	case EBuildBlockReason::Prerequisite:  return XWText::Ptr(TEXT("Enum.EBuildBlockReason.Prerequisite"));
	case EBuildBlockReason::NotUnlocked:   return XWText::Ptr(TEXT("Enum.EBuildBlockReason.NotUnlocked"));
	case EBuildBlockReason::Resources:     return XWText::Ptr(TEXT("Enum.EBuildBlockReason.Resources"));
	case EBuildBlockReason::Placement:     return XWText::Ptr(TEXT("Enum.EBuildBlockReason.Placement"));
	case EBuildBlockReason::AlreadyHave:   return XWText::Ptr(TEXT("Enum.EBuildBlockReason.AlreadyHave"));
	case EBuildBlockReason::Other:         return XWText::Ptr(TEXT("Enum.EBuildBlockReason.Other"));
	default:                               return TEXT("?");
	}
}

EBuildBlockReason FBuildAccount::GetTopBlockReason() const
{
	EBuildBlockReason Top = EBuildBlockReason::None;
	int32 TopCount = 0;

	// ⚠️ 从 1 开始 —— ⭐ `None` 是"可行"，不是一条挡路理由
	// ⚠️ 按枚举序遍历、严格大于才换 —— ⭐ 同票取枚举值小的，确定性
	for (int32 Index = 1; Index < (int32)EBuildBlockReason::Num; ++Index)
	{
		if (BlockedBy[Index] > TopCount)
		{
			TopCount = BlockedBy[Index];
			Top = (EBuildBlockReason)Index;
		}
	}

	return Top;
}

void FProductionLedger::NoteConsidered(FName Id, bool bViable, EBuildBlockReason Reason)
{
	FBuildAccount& Account = Accounts.FindOrAdd(Id);
	++Account.Considered;

	if (bViable)
	{
		++Account.Viable;
		return;
	}

	// ⚠️ 可行时不该带理由，不可行时理由不该是 `None` ——
	//    ⭐ 真出现了就归到「其他」，⚠️⚠️ 让它在面板上**看得见**，
	//    ⭐⭐ 而不是悄悄记成一条"可行"。
	const int32 Slot = (Reason == EBuildBlockReason::None || Reason >= EBuildBlockReason::Num)
		? (int32)EBuildBlockReason::Other
		: (int32)Reason;

	++Account.BlockedBy[Slot];
}

void FProductionLedger::NoteChosen(FName Id)
{
	++Accounts.FindOrAdd(Id).Chosen;
}

void FProductionLedger::NoteInvested(FName Id, float Amount)
{
	if (Amount <= 0.0f) { return; }
	Accounts.FindOrAdd(Id).Invested += Amount;
}

void FProductionLedger::NoteCompleted(FName Id, int32 WaitTurns)
{
	FBuildAccount& Account = Accounts.FindOrAdd(Id);
	++Account.Completed;

	// ⚠️ 负数说明 `EnqueuedTurn` 没被填（旧存档 / 直接塞进队列的测试）——
	//    ⭐ 当 0 算，⚠️ 别让平均等待被一个 -1 拉成负的。
	Account.WaitTurnsTotal += FMath::Max(0, WaitTurns);
}


void FProductionLedger::GetSorted(TArray<TPair<FName, FBuildAccount>>& Out) const
{
	Out.Reset(Accounts.Num());
	for (const TPair<FName, FBuildAccount>& Pair : Accounts)
	{
		Out.Add(Pair);
	}

	// ⚠️⚠️ 按名字排 —— ⭐ `TMap` 的遍历是哈希序，⭐⭐ 不排的话面板每次都不一样
	Algo::Sort(Out,
		[](const TPair<FName, FBuildAccount>& A, const TPair<FName, FBuildAccount>& B)
		{
			return A.Key.LexicalLess(B.Key);
		});
}
