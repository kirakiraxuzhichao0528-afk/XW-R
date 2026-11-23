// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SequenceTable.h"

#include "Core/XWData.h"

namespace
{
	/** 序列表的一行（`Sequences.csv`） */
	struct FSeqRow
	{
		float DivinityThreshold = 0.0f;
		float CondenseCeiling = 0.0f;   // 凝聚的天花板
		float Upkeep = 0.0f;
		float GarrisonWeight = 1.0f;
		float Lifespan = -1.0f;
		int32 Quota = 0;
		bool bFlying = false;
		ESequencePromoteNeed PromoteNeed = ESequencePromoteNeed::None;
		int32 PromoteServeTurns = 0;
		int32 ConstructSlots = 0;
		FName OpensEra;
	};

	const TCHAR* SeqFile = TEXT("Sequences.csv");
	TArray<FSeqRow>& SeqRows() { static TArray<FSeqRow> Rows; return Rows; }
	bool& SeqLoaded() { static bool b = false; return b; }

	void SeqLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Rank"), TEXT("DivinityThreshold"), TEXT("Upkeep"), TEXT("GarrisonWeight"),
			TEXT("Lifespan"), TEXT("Quota"), TEXT("Flying"), TEXT("PromoteNeed"), TEXT("ConstructSlots"), TEXT("OpensEra"), TEXT("CondenseCeiling") };
		FXWCsvTable T;
		XWData::LoadCsv(SeqFile, Required, T, OutErrors);
		TArray<FSeqRow> Out;
		Out.SetNum(static_cast<int32>(ESequenceRank::Num));
		TArray<bool> Seen;
		Seen.Init(false, static_cast<int32>(ESequenceRank::Num));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			ESequenceRank Rank = ESequenceRank::Num;
			FSeqRow R;
			XWData::ParseEnumCell(T, Row, TEXT("Rank"), &GetSequenceRankId, Rank, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("DivinityThreshold")), R.DivinityThreshold, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("CondenseCeiling")), R.CondenseCeiling, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Upkeep")), R.Upkeep, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("GarrisonWeight")), R.GarrisonWeight, OutErrors);
			const FString& Life = T.Get(Row, T.FindColumn(TEXT("Lifespan")));
			if (Life.IsEmpty()) { R.Lifespan = -1.0f; }   // 空 = 不老死
			else { XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Lifespan")), R.Lifespan, OutErrors); }
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Quota")), R.Quota, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Flying")), R.bFlying, OutErrors);
			// 晋升到这一阶考什么：Faith 有主信的神 · Serve:N 在带「侍奉」标签的楼里工作累计 N 回合 · Gazed 被主信的神注视过 · Wonder 本国有本途径、没人绑的构筑神迹 · 空 = 不另考
			const FString Need = T.Get(Row, T.FindColumn(TEXT("PromoteNeed"))).TrimStartAndEnd();
			FString NeedKind = Need, NeedArg;
			Need.Split(TEXT(":"), &NeedKind, &NeedArg);
			if (Need.IsEmpty()) { R.PromoteNeed = ESequencePromoteNeed::None; }
			else if (NeedKind == TEXT("Faith")) { R.PromoteNeed = ESequencePromoteNeed::Faith; }
			else if (NeedKind == TEXT("Gazed")) { R.PromoteNeed = ESequencePromoteNeed::Gazed; }
			else if (NeedKind == TEXT("Wonder")) { R.PromoteNeed = ESequencePromoteNeed::Wonder; }
			else if (NeedKind == TEXT("Serve") && NeedArg.IsNumeric() && FCString::Atoi(*NeedArg) > 0) { R.PromoteNeed = ESequencePromoteNeed::Serve; R.PromoteServeTurns = FCString::Atoi(*NeedArg); }
			else { OutErrors.Add(T.Where(Row, TEXT("PromoteNeed")) + TEXT(" must be empty, Faith, Serve:<turns>, Gazed or Wonder")); }
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("ConstructSlots")), R.ConstructSlots, OutErrors);
			R.OpensEra = XWData::ParseIdCell(T, Row, TEXT("OpensEra"));   // 时代 Id 的校验在时代那边（Era.cpp，序列表不回头调时代）
			if (OutErrors.Num() != Before) { continue; }
			if (Seen[static_cast<int32>(Rank)]) { OutErrors.Add(T.Where(Row, TEXT("Rank")) + TEXT(" duplicated")); continue; }
			Seen[static_cast<int32>(Rank)] = true;
			Out[static_cast<int32>(Rank)] = R;
		}
		for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R)
		{
			if (!Seen[R]) { OutErrors.Add(FString(SeqFile) + TEXT(": missing rank ") + GetSequenceRankId(static_cast<ESequenceRank>(R))); }
		}
		SeqRows() = MoveTemp(Out);
		SeqLoaded() = true;
	}

	FXWDataTableRegistrar GSeqTable(TEXT("Sequences"), [](TArray<FString>& OutErrors) { SeqLoad(OutErrors); });

	const FSeqRow& SeqRow(ESequenceRank Rank)
	{
		static const FSeqRow Fallback;
		if (!SeqLoaded())   // 没经过统一读表（测试）时第一次用自己读
		{
			TArray<FString> Errors;
			SeqLoad(Errors);
			XWData::LogErrors(TEXT("Sequences"), Errors);
		}
		return SeqRows().IsValidIndex(static_cast<int32>(Rank)) ? SeqRows()[static_cast<int32>(Rank)] : Fallback;
	}
}

float GetSequenceGarrisonWeight(ESequenceRank Rank) { return SeqRow(Rank).GarrisonWeight; }
float GetSequenceUpkeep(ESequenceRank Rank) { return SeqRow(Rank).Upkeep; }
float GetSequenceLifespan(ESequenceRank Rank) { return SeqRow(Rank).Lifespan; }
bool CanSequenceFly(ESequenceRank Rank) { return SeqRow(Rank).bFlying; }
ESequencePromoteNeed GetSequencePromoteNeed(ESequenceRank Rank) { return SeqRow(Rank).PromoteNeed; }
int32 GetSequencePromoteServeTurns(ESequenceRank Rank) { return SeqRow(Rank).PromoteServeTurns; }
int32 GetSequenceConstructSlots(ESequenceRank Rank) { return SeqRow(Rank).ConstructSlots; }
FName GetSequenceOpensEra(ESequenceRank Rank) { return SeqRow(Rank).OpensEra; }
int32 GetSequenceQuota(ESequenceRank Rank) { return SeqRow(Rank).Quota; }
bool IsSequenceQuotaLimited(ESequenceRank Rank) { return GetSequenceQuota(Rank) > 0; }
float GetDivinityThreshold(ESequenceRank Rank) { return SeqRow(Rank).DivinityThreshold; }

float GetCondenseCeiling(ESequenceRank Rank) { return SeqRow(Rank).CondenseCeiling; }
