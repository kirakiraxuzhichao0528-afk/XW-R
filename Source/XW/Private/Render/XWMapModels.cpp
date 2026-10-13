// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapModels.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "World/ImprovementTypes.h"

namespace
{
	const TCHAR* File = TEXT("MapModels.csv");

	TArray<FXWMapModelRow>& Storage() { static TArray<FXWMapModelRow> Rows; return Rows; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Id"), TEXT("Building"), TEXT("Model"), TEXT("Scale") };
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		const int32 KindCol = T.FindColumn(TEXT("Kind"));
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 BuildingCol = T.FindColumn(TEXT("Building"));
		const int32 ModelCol = T.FindColumn(TEXT("Model"));
		const int32 ScaleCol = T.FindColumn(TEXT("Scale"));

		TSet<FString> DistrictIds;
		for (int32 I = 0; I < (int32)EDistrictType::Num; ++I) { DistrictIds.Add(GetDistrictTypeId((EDistrictType)I)); }

		TArray<FXWMapModelRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FXWMapModelRow R;
			R.Kind = T.Get(Row, KindCol).TrimStartAndEnd();
			R.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			R.Building = FName(*T.Get(Row, BuildingCol).TrimStartAndEnd());
			R.Model = T.Get(Row, ModelCol).TrimStartAndEnd();
			XWData::ParseFloatOrZero(T, Row, ScaleCol, R.Scale, OutErrors);
			if (R.Scale <= 0.0f) { R.Scale = 1.0f; }

			if (R.Kind == TEXT("District"))
			{
				if (!DistrictIds.Contains(R.Id.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such district: ") + R.Id.ToString()); continue; }
				if (!R.Building.IsNone() && !XWBuilding::Find(R.Building)) { OutErrors.Add(T.Where(Row, TEXT("Building")) + TEXT(" no such building: ") + R.Building.ToString()); continue; }
			}
			else if (R.Kind == TEXT("Improvement"))
			{
				if (!XWImprovements::Find(R.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such improvement: ") + R.Id.ToString()); continue; }
			}
			else if (R.Kind != TEXT("State"))
			{
				OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be District / Improvement / State: ") + R.Kind);
				continue;
			}
			if (R.Model.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Model")) + TEXT(" must not be empty")); continue; }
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

	const FXWMapModelRow* FindDistrict(FName DistrictId, TFunctionRef<bool(FName)> HasBuilding)
	{
		const FXWMapModelRow* Default = nullptr;
		const FXWMapModelRow* WithBuilding = nullptr;
		for (const FXWMapModelRow& R : GetRows())
		{
			if (R.Kind != TEXT("District") || R.Id != DistrictId) { continue; }
			if (R.Building.IsNone()) { Default = &R; }
			else if (HasBuilding(R.Building)) { WithBuilding = &R; }
		}
		return WithBuilding ? WithBuilding : Default;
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

	FString ResolvePath(const FString& Model, const TCHAR* ColorFolder, const TCHAR* ColorSuffix)
	{
		return Model.Replace(TEXT("{Color}"), ColorFolder, ESearchCase::CaseSensitive)
			.Replace(TEXT("{color}"), ColorSuffix, ESearchCase::CaseSensitive);
	}
}
