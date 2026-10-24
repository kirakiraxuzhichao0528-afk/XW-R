// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/SequenceTable.h"

#include "Core/XWData.h"

namespace
{
	/** 序列表的一行（`Sequences.csv`，重做落地 3b） */
	struct FSeqRow
	{
		float DivinityThreshold = 0.0f;
		float Upkeep = 0.0f;
		float Clamor = 0.0f;
		float GarrisonWeight = 1.0f;
		float Lifespan = -1.0f;
		int32 Quota = 0;
		bool bFlying = false;
		ESequencePromoteNeed PromoteNeed = ESequencePromoteNeed::None;
		int32 PromoteServeTurns = 0;
		int32 ConstructSlots = 0;
		FName OpensEra;
		int32 Energy = 0;
	};

	const TCHAR* SeqFile = TEXT("Sequences.csv");
	TArray<FSeqRow>& SeqRows() { static TArray<FSeqRow> Rows; return Rows; }
	bool& SeqLoaded() { static bool b = false; return b; }

	void SeqLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Rank"), TEXT("DivinityThreshold"), TEXT("Upkeep"), TEXT("Clamor"), TEXT("GarrisonWeight"),
			TEXT("Lifespan"), TEXT("Quota"), TEXT("Flying"), TEXT("PromoteNeed"), TEXT("ConstructSlots"), TEXT("OpensEra"), TEXT("Energy") };
		FXWCsvTable T;
		XWData::LoadCsv(SeqFile, Required, T, OutErrors);
		TArray<FSeqRow> Out;
		Out.SetNum((int32)ESequenceRank::Num);
		TArray<bool> Seen;
		Seen.Init(false, (int32)ESequenceRank::Num);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			ESequenceRank Rank = ESequenceRank::Num;
			FSeqRow R;
			XWData::ParseEnumCell(T, Row, TEXT("Rank"), &GetSequenceRankId, Rank, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("DivinityThreshold")), R.DivinityThreshold, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Upkeep")), R.Upkeep, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Clamor")), R.Clamor, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("GarrisonWeight")), R.GarrisonWeight, OutErrors);
			const FString& Life = T.Get(Row, T.FindColumn(TEXT("Lifespan")));
			if (Life.IsEmpty()) { R.Lifespan = -1.0f; }   // 空 = 不老死
			else { XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Lifespan")), R.Lifespan, OutErrors); }
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Quota")), R.Quota, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Flying")), R.bFlying, OutErrors);
			// 晋升到这一阶考什么（重做落地 3c-2c）：Faith 有信仰 · Serve:N 在圣地当专家累计 N 回合 · Gazed 被主信的神注视过 · 空 = 不另考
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
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Energy")), R.Energy, OutErrors);
			if (R.Energy < 0) { OutErrors.Add(T.Where(Row, TEXT("Energy")) + TEXT(" must not be negative")); }
			if (OutErrors.Num() != Before) { continue; }
			if (Seen[(int32)Rank]) { OutErrors.Add(T.Where(Row, TEXT("Rank")) + TEXT(" duplicated")); continue; }
			Seen[(int32)Rank] = true;
			Out[(int32)Rank] = R;
		}
		for (int32 R = 0; R < (int32)ESequenceRank::Num; ++R)
		{
			if (!Seen[R]) { OutErrors.Add(FString(SeqFile) + TEXT(": missing rank ") + GetSequenceRankId((ESequenceRank)R)); }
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
		return SeqRows().IsValidIndex((int32)Rank) ? SeqRows()[(int32)Rank] : Fallback;
	}
}

float GetSequenceGarrisonWeight(ESequenceRank Rank) { return SeqRow(Rank).GarrisonWeight; }
float GetSequenceUpkeep(ESequenceRank Rank) { return SeqRow(Rank).Upkeep; }
float GetSequenceClamor(ESequenceRank Rank) { return SeqRow(Rank).Clamor; }
float GetSequenceLifespan(ESequenceRank Rank) { return SeqRow(Rank).Lifespan; }
bool CanSequenceFly(ESequenceRank Rank) { return SeqRow(Rank).bFlying; }
ESequencePromoteNeed GetSequencePromoteNeed(ESequenceRank Rank) { return SeqRow(Rank).PromoteNeed; }
int32 GetSequencePromoteServeTurns(ESequenceRank Rank) { return SeqRow(Rank).PromoteServeTurns; }
int32 GetSequenceConstructSlots(ESequenceRank Rank) { return SeqRow(Rank).ConstructSlots; }
FName GetSequenceOpensEra(ESequenceRank Rank) { return SeqRow(Rank).OpensEra; }
int32 GetSequenceEnergy(ESequenceRank Rank) { return SeqRow(Rank).Energy; }
int32 GetSequenceQuota(ESequenceRank Rank) { return SeqRow(Rank).Quota; }
bool IsSequenceQuotaLimited(ESequenceRank Rank) { return GetSequenceQuota(Rank) > 0; }
float GetDivinityThreshold(ESequenceRank Rank) { return SeqRow(Rank).DivinityThreshold; }

float GetDivinityCeilingForRank(ESequenceRank Rank)
{
	if (Rank >= ESequenceRank::God) { return GetGodDivinityCeiling(); }   // 神单独一档（旧 H-54）
	return Rank >= ESequenceRank::QuasiGod ? GetDivinityThreshold(ESequenceRank::QuasiGod) : GetDivinityThreshold((ESequenceRank)((int32)Rank + 1));
}
