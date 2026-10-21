// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapModels.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "World/Era.h"
#include "World/ImprovementTypes.h"
#include "World/TileTypes.h"

namespace
{
	const TCHAR* File = TEXT("MapModels.csv");

	TArray<FXWMapModelRow>& Storage() { static TArray<FXWMapModelRow> Rows; return Rows; }
	bool& Loaded() { static bool b = false; return b; }

	void SplitList(const FString& Text, TArray<FString>& Out)
	{
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(";"));
		for (FString& P : Parts)
		{
			P.TrimStartAndEndInline();
			if (!P.IsEmpty()) { Out.Add(P); }
		}
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Id"), TEXT("Model"), TEXT("Scale") };
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		const int32 KindCol = T.FindColumn(TEXT("Kind"));
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 ModelCol = T.FindColumn(TEXT("Model"));
		const int32 ScaleCol = T.FindColumn(TEXT("Scale"));
		const int32 OffXCol = T.FindColumn(TEXT("OffsetX"));   // 以下可选（M-8）
		const int32 OffYCol = T.FindColumn(TEXT("OffsetY"));
		const int32 YawCol = T.FindColumn(TEXT("Yaw"));
		const int32 HidesCol = T.FindColumn(TEXT("Hides"));
		const int32 EraCol = T.FindColumn(TEXT("Era"));

		TSet<FString> DistrictIds;
		for (int32 I = 0; I < (int32)EDistrictType::Num; ++I) { DistrictIds.Add(GetDistrictTypeId((EDistrictType)I)); }
		TSet<FString> GroundIds;   // House 的 Id：地形或地貌
		for (int32 K = 0; K < (int32)ETerrainType::Num; ++K) { GroundIds.Add(GetTerrainId((ETerrainType)K)); }
		for (int32 F = 1; F < (int32)EFeatureType::Num; ++F) { GroundIds.Add(GetFeatureId((EFeatureType)F)); }

		TArray<FXWMapModelRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FXWMapModelRow R;
			R.Kind = T.Get(Row, KindCol).TrimStartAndEnd();
			R.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			SplitList(T.Get(Row, ModelCol), R.Models);
			if (R.Models.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Model")) + TEXT(" must not be empty")); continue; }
			R.Model = R.Models[0];
			XWData::ParseFloatOrZero(T, Row, ScaleCol, R.Scale, OutErrors);
			if (R.Scale <= 0.0f) { R.Scale = 1.0f; }
			if (OffXCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, OffXCol, R.OffsetX, OutErrors); }
			if (OffYCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, OffYCol, R.OffsetY, OutErrors); }
			if (YawCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, YawCol, R.Yaw, OutErrors); }
			TArray<FString> Hides;
			SplitList(T.Get(Row, HidesCol), Hides);
			for (const FString& H : Hides)
			{
				if (!XWBuilding::Find(FName(*H))) { OutErrors.Add(T.Where(Row, TEXT("Hides")) + TEXT(" no such building: ") + H); continue; }
				R.Hides.Add(FName(*H));
			}
			const FString Era = T.Get(Row, EraCol).TrimStartAndEnd();
			if (!Era.IsEmpty())
			{
				for (int32 E = 0; E < (int32)EEra::Num; ++E) { if (Era == GetEraId((EEra)E)) { R.Era = E; } }
				if (R.Era < 0) { OutErrors.Add(T.Where(Row, TEXT("Era")) + TEXT(" no such era: ") + Era); continue; }
			}

			if (R.Kind == TEXT("District"))
			{
				if (!DistrictIds.Contains(R.Id.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such district: ") + R.Id.ToString()); continue; }
			}
			else if (R.Kind == TEXT("Building") || R.Kind == TEXT("Wall"))
			{
				if (!XWBuilding::Find(R.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such building: ") + R.Id.ToString()); continue; }
				if (R.Kind == TEXT("Wall") && R.Models.Num() < 2) { OutErrors.Add(T.Where(Row, TEXT("Model")) + TEXT(" a wall needs two models: straight;gate")); continue; }
			}
			else if (R.Kind == TEXT("House"))
			{
				if (!GroundIds.Contains(R.Id.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" house Id must be a terrain or feature: ") + R.Id.ToString()); continue; }
				if (R.Era < 0) { OutErrors.Add(T.Where(Row, TEXT("Era")) + TEXT(" a house row needs an era")); continue; }
			}
			else if (R.Kind == TEXT("Improvement"))
			{
				if (!XWImprovements::Find(R.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such improvement: ") + R.Id.ToString()); continue; }
			}
			else if (R.Kind != TEXT("State"))
			{
				OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be District / Building / Wall / House / Improvement / State: ") + R.Kind);
				continue;
			}
			Out.Add(MoveTemp(R));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("MapModels"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

namespace XWMapModels
{
	const TArray<FXWMapModelRow>& GetRows()
	{
		if (!Loaded())
		{
			TArray<FString> Errors;
			Load(Errors);
			XWData::LogErrors(TEXT("MapModels"), Errors);
		}
		return Storage();
	}

	const FXWMapModelRow* Find(const TCHAR* Kind, FName Id)
	{
		const FXWMapModelRow* Found = nullptr;
		for (const FXWMapModelRow& R : GetRows())
		{
			if (R.Kind == Kind && R.Id == Id) { Found = &R; }
		}
		return Found;
	}

	const FXWMapModelRow* FindDistrict(FName DistrictId)
	{
		return Find(TEXT("District"), DistrictId);
	}

	const FXWMapModelRow* FindBuilding(FName BuildingId)
	{
		if (const FXWMapModelRow* Wall = Find(TEXT("Wall"), BuildingId)) { return Wall; }
		return Find(TEXT("Building"), BuildingId);
	}

	const FXWMapModelRow* FindHouse(FName TerrainOrFeatureId, int32 Era)
	{
		const FXWMapModelRow* Found = nullptr;
		for (const FXWMapModelRow& R : GetRows())
		{
			if (R.Kind == TEXT("House") && R.Id == TerrainOrFeatureId && R.Era == Era) { Found = &R; }
		}
		return Found;
	}

	FString ResolvePath(const FString& Model, const TCHAR* ColorFolder, const TCHAR* ColorSuffix)
	{
		return Model.Replace(TEXT("{Color}"), ColorFolder, ESearchCase::CaseSensitive)
			.Replace(TEXT("{color}"), ColorSuffix, ESearchCase::CaseSensitive);
	}
}
