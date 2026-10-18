// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWWonderLook.h"

#include "Core/XWData.h"
#include "World/LandmarkTypes.h"

namespace
{
	const TCHAR* WonderLookFile = TEXT("WonderLook.csv");

	TArray<FXWWonderLookRow>& WonderLookStorage() { static TArray<FXWWonderLookRow> Rows; return Rows; }
	bool& WonderLookLoaded() { static bool b = false; return b; }

	void LoadWonderLook(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Piece"), TEXT("Models"), TEXT("Scale"), TEXT("Yaw") };
		FXWCsvTable T;
		XWData::LoadCsv(WonderLookFile, Required, T, OutErrors);
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 PieceCol = T.FindColumn(TEXT("Piece"));
		const int32 ModelsCol = T.FindColumn(TEXT("Models"));
		const int32 ScaleCol = T.FindColumn(TEXT("Scale"));
		const int32 YawCol = T.FindColumn(TEXT("Yaw"));
		const int32 CountCol = T.FindColumn(TEXT("Count"));   // 可选列

		TArray<FXWWonderLookRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FXWWonderLookRow R;
			const FString Id = T.Get(Row, IdCol).TrimStartAndEnd();
			if (!XWLandmarks::Find(FName(*Id)))
			{
				OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such natural wonder: ") + Id);
				continue;
			}
			R.Id = FName(*Id);

			const FString Piece = T.Get(Row, PieceCol).TrimStartAndEnd();
			if (Piece == TEXT("Whole")) { R.Piece = EXWWonderPiece::Whole; }
			else if (Piece == TEXT("PerTile")) { R.Piece = EXWWonderPiece::PerTile; }
			else if (Piece == TEXT("Scatter")) { R.Piece = EXWWonderPiece::Scatter; }
			else if (Piece == TEXT("Edge")) { R.Piece = EXWWonderPiece::Edge; }
			else if (Piece == TEXT("Ground")) { R.Piece = EXWWonderPiece::Ground; }
			else { OutErrors.Add(T.Where(Row, TEXT("Piece")) + TEXT(" must be Whole / PerTile / Scatter / Edge / Ground: ") + Piece); continue; }

			const FString Yaw = T.Get(Row, YawCol).TrimStartAndEnd();
			if (Yaw.IsEmpty() || Yaw == TEXT("Fixed")) { R.Yaw = EXWWonderYaw::Fixed; }
			else if (Yaw == TEXT("Random")) { R.Yaw = EXWWonderYaw::Random; }
			else if (Yaw == TEXT("Axis")) { R.Yaw = EXWWonderYaw::Axis; }
			else if (Yaw == TEXT("Out")) { R.Yaw = EXWWonderYaw::Out; }
			else { OutErrors.Add(T.Where(Row, TEXT("Yaw")) + TEXT(" must be Fixed / Random / Axis / Out: ") + Yaw); continue; }

			TArray<FString> Parts;
			T.Get(Row, ModelsCol).ParseIntoArray(Parts, TEXT(";"));
			for (FString& P : Parts)
			{
				P.TrimStartAndEndInline();
				if (!P.IsEmpty()) { R.Models.Add(P); }
			}
			if (R.Models.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Models")) + TEXT(" must not be empty")); continue; }

			XWData::ParseFloatOrZero(T, Row, ScaleCol, R.Scale, OutErrors);
			if (R.Scale <= 0.0f) { R.Scale = 1.0f; }
			if (CountCol != INDEX_NONE && !T.Get(Row, CountCol).TrimStartAndEnd().IsEmpty())
			{
				XWData::ParseIntOrZero(T, Row, CountCol, R.Count, OutErrors);
				R.Count = FMath::Max(R.Count, 1);
			}
			Out.Add(MoveTemp(R));
		}
		WonderLookStorage() = MoveTemp(Out);
		WonderLookLoaded() = true;
	}

	FXWDataTableRegistrar GWonderLookTable(TEXT("WonderLook"), [](TArray<FString>& OutErrors) { LoadWonderLook(OutErrors); });
}

namespace XWWonderLook
{
	void Find(FName Id, TArray<const FXWWonderLookRow*>& Out)
	{
		Out.Reset();
		if (!WonderLookLoaded())
		{
			TArray<FString> Errors;
			LoadWonderLook(Errors);
			XWData::LogErrors(TEXT("WonderLook"), Errors);
		}
		for (const FXWWonderLookRow& R : WonderLookStorage())
		{
			if (R.Id == Id) { Out.Add(&R); }
		}
	}
}
