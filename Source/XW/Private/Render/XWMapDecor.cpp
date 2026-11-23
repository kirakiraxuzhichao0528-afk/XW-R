// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapDecor.h"

#include "Core/XWData.h"

namespace
{
	const TCHAR* DecorFile = TEXT("MapDecor.csv");

	TArray<FXWMapDecorRow>& DecorStorage() { static TArray<FXWMapDecorRow> Rows; return Rows; }
	bool& DecorLoaded() { static bool b = false; return b; }

	/** 一行的 Kind 与 Id：认得的写进 R，不认得的记错误并返回 false */
	bool ParseDecorKind(const FXWCsvTable& T, int32 Row, const FString& Kind, const FString& Id, FXWMapDecorRow& R, TArray<FString>& OutErrors)
	{
		if (Kind == TEXT("Relief"))
		{
			R.bRelief = true;
			if (Id != TEXT("Hills") && Id != TEXT("Mountains"))
			{
				OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" relief must be Hills / Mountains: ") + Id);
				return false;
			}
		}
		else if (Kind == TEXT("Feature"))
		{
			bool bFound = false;
			for (int32 F = 1; F < static_cast<int32>(EFeatureType::Num); ++F) { bFound |= Id == GetFeatureId(static_cast<EFeatureType>(F)); }
			if (!bFound) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such feature: ") + Id); return false; }
		}
		else if (Kind == TEXT("Ground"))
		{
			R.bGround = true;
			bool bFound = false;
			for (int32 K = 0; K < static_cast<int32>(ETerrainType::Num); ++K) { bFound |= Id == GetTerrainId(static_cast<ETerrainType>(K)); }
			if (!bFound) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" ground Id must be a terrain: ") + Id); return false; }
		}
		else
		{
			OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be Feature / Relief / Ground: ") + Kind);
			return false;
		}
		return true;
	}

	/** 一行的 Models 列：「路径@倍数」用分号隔开 */
	void ParseDecorModels(const FXWCsvTable& T, int32 Row, int32 ModelsCol, FXWMapDecorRow& R, TArray<FString>& OutErrors)
	{
		TArray<FString> Parts;
		T.Get(Row, ModelsCol).ParseIntoArray(Parts, TEXT(";"));
		for (FString& P : Parts)
		{
			P.TrimStartAndEndInline();
			if (P.IsEmpty()) { continue; }
			FString Path = P, Mul;
			float Scale = 1.0f;
			if (P.Split(TEXT("@"), &Path, &Mul))
			{
				Scale = FCString::Atof(*Mul);
				if (Scale <= 0.0f) { OutErrors.Add(T.Where(Row, TEXT("Models")) + TEXT(" bad scale after @: ") + P); Scale = 1.0f; }
			}
			R.Models.Add(Path.TrimStartAndEnd());
			R.ModelScales.Add(Scale);
		}
	}

	void LoadDecor(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Id"), TEXT("Terrain"), TEXT("Models"),
			TEXT("ScaleMin"), TEXT("ScaleMax"), TEXT("CountMin"), TEXT("CountMax"), TEXT("Radius") };
		FXWCsvTable T;
		XWData::LoadCsv(DecorFile, Required, T, OutErrors);
		const int32 KindCol = T.FindColumn(TEXT("Kind"));
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 TerrainCol = T.FindColumn(TEXT("Terrain"));
		const int32 ModelsCol = T.FindColumn(TEXT("Models"));
		const int32 SMinCol = T.FindColumn(TEXT("ScaleMin"));
		const int32 SMaxCol = T.FindColumn(TEXT("ScaleMax"));
		const int32 CMinCol = T.FindColumn(TEXT("CountMin"));
		const int32 CMaxCol = T.FindColumn(TEXT("CountMax"));
		const int32 RadiusCol = T.FindColumn(TEXT("Radius"));
		const int32 CapCol = T.FindColumn(TEXT("GroundCap"));          // 可选
		const int32 UnderCol = T.FindColumn(TEXT("UnderFeature"));     // 可选

		TArray<FXWMapDecorRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FXWMapDecorRow R;
			const FString Kind = T.Get(Row, KindCol).TrimStartAndEnd();
			const FString Id = T.Get(Row, IdCol).TrimStartAndEnd();
			if (!ParseDecorKind(T, Row, Kind, Id, R, OutErrors)) { continue; }
			R.Id = FName(*Id);

			const FString Terrain = T.Get(Row, TerrainCol).TrimStartAndEnd();
			if (!Terrain.IsEmpty())
			{
				bool bFound = false;
				for (int32 K = 0; K < static_cast<int32>(ETerrainType::Num) && !bFound; ++K)
				{
					if (Terrain == GetTerrainId(static_cast<ETerrainType>(K))) { R.Terrain = static_cast<ETerrainType>(K); bFound = true; }
				}
				if (!bFound) { OutErrors.Add(T.Where(Row, TEXT("Terrain")) + TEXT(" no such terrain: ") + Terrain); continue; }
				R.bAnyTerrain = false;
			}

			ParseDecorModels(T, Row, ModelsCol, R, OutErrors);
			if (R.Models.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Models")) + TEXT(" must not be empty")); continue; }

			XWData::ParseFloatOrZero(T, Row, SMinCol, R.ScaleMin, OutErrors);
			XWData::ParseFloatOrZero(T, Row, SMaxCol, R.ScaleMax, OutErrors);
			XWData::ParseIntOrZero(T, Row, CMinCol, R.CountMin, OutErrors);
			XWData::ParseIntOrZero(T, Row, CMaxCol, R.CountMax, OutErrors);
			XWData::ParseFloatOrZero(T, Row, RadiusCol, R.Radius, OutErrors);
			if (R.ScaleMin <= 0.0f) { R.ScaleMin = 1.0f; }
			R.ScaleMax = FMath::Max(R.ScaleMax, R.ScaleMin);
			R.CountMin = FMath::Max(R.CountMin, 0);
			R.CountMax = FMath::Max(R.CountMax, R.CountMin);
			const FString Cap = T.Get(Row, CapCol).TrimStartAndEnd();
			if (!Cap.IsEmpty())
			{
				if (R.bGround || R.bRelief) { OutErrors.Add(T.Where(Row, TEXT("GroundCap")) + TEXT(" only Feature rows take GroundCap")); }
				else if (!Cap.IsNumeric()) { OutErrors.Add(T.Where(Row, TEXT("GroundCap")) + TEXT(" must be a number: ") + Cap); }
				else { R.GroundCap = FMath::Max(FCString::Atoi(*Cap), 0); }
			}
			TArray<FString> Under;
			T.Get(Row, UnderCol).ParseIntoArray(Under, TEXT(";"));
			for (FString& U : Under)
			{
				U.TrimStartAndEndInline();
				if (U.IsEmpty()) { continue; }
				if (!R.bGround) { OutErrors.Add(T.Where(Row, TEXT("UnderFeature")) + TEXT(" only Ground rows take UnderFeature")); break; }
				if (!R.Models.Contains(U)) { OutErrors.Add(T.Where(Row, TEXT("UnderFeature")) + TEXT(" not one of this row's models: ") + U); continue; }
				R.UnderFeature.Add(U);
			}
			Out.Add(MoveTemp(R));
		}
		DecorStorage() = MoveTemp(Out);
		DecorLoaded() = true;
	}

	FXWDataTableRegistrar GDecorTable(TEXT("MapDecor"), [](TArray<FString>& OutErrors) { LoadDecor(OutErrors); });

	const TArray<FXWMapDecorRow>& DecorRows()
	{
		if (!DecorLoaded())
		{
			TArray<FString> Errors;
			LoadDecor(Errors);
			XWData::LogErrors(TEXT("MapDecor"), Errors);
		}
		return DecorStorage();
	}

	const FXWMapDecorRow* FindDecorRow(bool bRelief, FName Id, ETerrainType Terrain, bool bGround = false)
	{
		const FXWMapDecorRow* Any = nullptr;
		for (const FXWMapDecorRow& R : DecorRows())
		{
			if (R.bRelief != bRelief || R.bGround != bGround || R.Id != Id) { continue; }
			if (!R.bAnyTerrain && R.Terrain == Terrain) { return &R; }
			if (R.bAnyTerrain) { Any = &R; }
		}
		return Any;
	}
}

namespace XWMapDecor
{
	const FXWMapDecorRow* FindFeature(EFeatureType Feature, ETerrainType Terrain)
	{
		if (Feature == EFeatureType::None || Feature == EFeatureType::Num) { return nullptr; }
		return FindDecorRow(false, FName(GetFeatureId(Feature)), Terrain);
	}

	const FXWMapDecorRow* FindGround(ETerrainType Terrain)
	{
		if (Terrain == ETerrainType::Num) { return nullptr; }
		return FindDecorRow(false, FName(GetTerrainId(Terrain)), Terrain, /*bGround*/ true);
	}

	const FXWMapDecorRow* FindRelief(EElevationType Elevation, ETerrainType Terrain)
	{
		if (Elevation == EElevationType::Hills) { return FindDecorRow(true, FName(TEXT("Hills")), Terrain); }
		if (Elevation == EElevationType::Mountains) { return FindDecorRow(true, FName(TEXT("Mountains")), Terrain); }
		return nullptr;
	}
}
