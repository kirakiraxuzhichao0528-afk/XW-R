// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SequencePromotion.h"

#include "Core/XWData.h"

namespace XWSequencePromotion
{

namespace
{
	const TCHAR* File = TEXT("SequencePromotion.csv");

	TArray<FSequencePromotionDef>& Storage() { static TArray<FSequencePromotionDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("From"), TEXT("Tier"), TEXT("Count") };

		TArray<FSequencePromotionDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);

		TSet<ESequenceRank> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FSequencePromotionDef D;
			XWData::ParseEnumCell(T, Row, TEXT("From"), &GetSequenceRankId, D.From, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Tier"), &GetAppeasementTierId, D.Tier, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Count")), D.Count, OutErrors);
			const int32 AnyCol = T.FindColumn(TEXT("AnyAttribute"));   // 可选列
			if (AnyCol != INDEX_NONE) { D.bAnyAttribute = T.Get(Row, AnyCol).TrimStartAndEnd() == TEXT("Yes"); }
			if (OutErrors.Num() != Before) { continue; }

			if (Seen.Contains(D.From)) { OutErrors.Add(T.Where(Row, TEXT("From")) + TEXT(" duplicate")); continue; }
			if (D.From >= ESequenceRank::QuasiGod) { OutErrors.Add(T.Where(Row, TEXT("From")) + TEXT(" QuasiGod and God have no next rank")); continue; }
			if (D.Count <= 0) { OutErrors.Add(T.Where(Row, TEXT("Count")) + TEXT(" at least 1 piece")); continue; }
			Seen.Add(D.From);
			Out.Add(D);
		}

		// 凡人到天使每一阶都要有一行
		for (int32 R = static_cast<int32>(ESequenceRank::Mortal); R < static_cast<int32>(ESequenceRank::QuasiGod); ++R)
		{
			if (!Seen.Contains(static_cast<ESequenceRank>(R)))
			{
				OutErrors.Add(FString::Printf(TEXT("%s missing rank %s"), File, GetSequenceRankName(static_cast<ESequenceRank>(R))));
			}
		}

		Out.Sort([](const FSequencePromotionDef& A, const FSequencePromotionDef& B) { return A.From < B.From; });
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("SequencePromotion"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

const TArray<FSequencePromotionDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("SequencePromotion"), Errors);
	}
	return Storage();
}

const FSequencePromotionDef* FindFor(ESequenceRank Rank)
{
	const TArray<FSequencePromotionDef>& All = GetAll();
	const FSequencePromotionDef* Best = nullptr;
	for (const FSequencePromotionDef& D : All)   // 已按阶排序：取不超过这一阶的最高一行
	{
		if (D.From <= Rank) { Best = &D; }
	}
	return Best;
}

} // namespace XWSequencePromotion
