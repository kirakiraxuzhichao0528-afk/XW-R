// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/PromotionRecipes.h"

#include "Core/XWData.h"
#include "Entity/GodTypes.h"
#include "World/AppeasementKinds.h"
#include "World/SequencePromotion.h"

namespace XWPromotionRecipes
{

namespace
{
	const TCHAR* File = TEXT("PromotionRecipes.csv");

	TArray<FPromotionRecipeDef>& Storage() { static TArray<FPromotionRecipeDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("From"), TEXT("Pathway"), TEXT("Kinds") };

		TArray<FPromotionRecipeDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);

		TSet<TPair<ESequenceRank, FName>> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FPromotionRecipeDef D;
			XWData::ParseEnumCell(T, Row, TEXT("From"), &GetSequenceRankId, D.From, OutErrors);
			D.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));
			TArray<FName> Names;
			XWData::ParseIdList(T, Row, TEXT("Kinds"), Names);
			for (FName Name : Names)
			{
				const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(Name);
				if (Kind) { D.Kinds.Add(Kind->Id); }
				else { OutErrors.Add(FString::Printf(TEXT("%s unknown appeasement \"%s\""), *T.Where(Row, TEXT("Kinds")), *Name.ToString())); }
			}
			if (OutErrors.Num() != Before) { continue; }

			if (!XWPantheonContent::FindPathway(D.Pathway)) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" is not a pathway in the pathway table")); continue; }
			if (Seen.Contains(TPair<ESequenceRank, FName>(D.From, D.Pathway))) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate rank for this pathway")); continue; }
			const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(D.From);
			if (D.Kinds.Num() > 0 && (!Cost || Cost->Count != D.Kinds.Num()))
			{
				OutErrors.Add(T.Where(Row, TEXT("Kinds")) + TEXT(" kind count must equal the piece count of that rank in SequencePromotion.csv"));
				continue;
			}
			Seen.Add(TPair<ESequenceRank, FName>(D.From, D.Pathway));
			Out.Add(MoveTemp(D));
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("PromotionRecipes"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

const TArray<FPromotionRecipeDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("PromotionRecipes"), Errors);
	}
	return Storage();
}

const FPromotionRecipeDef* Find(ESequenceRank From, FName Pathway)
{
	for (const FPromotionRecipeDef& D : GetAll())
	{
		if (D.From == From && D.Pathway == Pathway) { return &D; }
	}
	return nullptr;
}

} // namespace XWPromotionRecipes
