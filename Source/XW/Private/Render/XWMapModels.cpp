// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapModels.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "World/ResourceTypes.h"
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
		const int32 OffXCol = T.FindColumn(TEXT("OffsetX"));   // 以下可选
		const int32 OffYCol = T.FindColumn(TEXT("OffsetY"));
		const int32 YawCol = T.FindColumn(TEXT("Yaw"));
		const int32 HidesCol = T.FindColumn(TEXT("Hides"));
		const int32 TierCol = T.FindColumn(TEXT("Tier"));       // 档位（见头文件的表）
		const int32 OnTierCol = T.FindColumn(TEXT("OnTier"));
		const int32 PathwayCol = T.FindColumn(TEXT("Pathway"));
		const int32 LiftCol = T.FindColumn(TEXT("Lift"));       // 台面高（见头文件的表）
		auto ParseInt = [&](int32 Row, int32 Col, const TCHAR* Name, int32& Out)
		{
			const FString V = Col != INDEX_NONE ? T.Get(Row, Col).TrimStartAndEnd() : FString();
			if (V.IsEmpty()) { return true; }
			if (!V.IsNumeric()) { OutErrors.Add(T.Where(Row, Name) + TEXT(" must be a whole number: ") + V); return false; }
			Out = FCString::Atoi(*V);
			return true;
		};

		TSet<FString> DistrictIds;   // District 行的 Id 是楼线，Base 行另认城心 CityCenter
		for (const FBuildingDef& Def : XWBuilding::GetAll()) { DistrictIds.Add(Def.Line.ToString()); }
		DistrictIds.Add(TEXT("CityCenter"));
		TSet<FString> GroundIds;   // CityBody 的 Id：地形或地貌
		for (int32 K = 0; K < static_cast<int32>(ETerrainType::Num); ++K) { GroundIds.Add(GetTerrainId(static_cast<ETerrainType>(K))); }
		for (int32 F = 1; F < static_cast<int32>(EFeatureType::Num); ++F) { GroundIds.Add(GetFeatureId(static_cast<EFeatureType>(F))); }

		TArray<FXWMapModelRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FXWMapModelRow R;
			R.Kind = T.Get(Row, KindCol).TrimStartAndEnd();
			R.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			const FString ModelText = T.Get(Row, ModelCol).TrimStartAndEnd();
			if (ModelText != TEXT("-")) { SplitList(ModelText, R.Models); }   // `-` = 不单独画（只升档的楼）
			if (R.Models.Num() == 0 && ModelText != TEXT("-")) { OutErrors.Add(T.Where(Row, TEXT("Model")) + TEXT(" must not be empty (write - for none)")); continue; }
			if (R.Models.Num() > 0) { R.Model = R.Models[0]; }
			XWData::ParseFloatOrZero(T, Row, ScaleCol, R.Scale, OutErrors);
			if (R.Scale <= 0.0f) { R.Scale = 1.0f; }
			if (OffXCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, OffXCol, R.OffsetX, OutErrors); }
			if (OffYCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, OffYCol, R.OffsetY, OutErrors); }
			if (YawCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, YawCol, R.Yaw, OutErrors); }
			if (LiftCol != INDEX_NONE) { XWData::ParseFloatOrZero(T, Row, LiftCol, R.Lift, OutErrors); }
			TArray<FString> Hides;
			SplitList(T.Get(Row, HidesCol), Hides);
			for (const FString& H : Hides)
			{
				if (H == TEXT("Decor")) { R.bHidesDecor = true; continue; }
				if (H != TEXT("Base") && H != TEXT("CityBody") && !XWBuilding::Find(FName(*H))) { OutErrors.Add(T.Where(Row, TEXT("Hides")) + TEXT(" no such building: ") + H); continue; }
				R.Hides.Add(FName(*H));
			}
			if (!ParseInt(Row, TierCol, TEXT("Tier"), R.Tier) || !ParseInt(Row, OnTierCol, TEXT("OnTier"), R.OnTier)) { continue; }
			if (PathwayCol != INDEX_NONE)
			{
				const FString P = T.Get(Row, PathwayCol).TrimStartAndEnd();
				if (!P.IsEmpty()) { R.Pathway = FName(*P); }
			}

			if (R.Kind == TEXT("District") || R.Kind == TEXT("Base"))
			{
				if (!DistrictIds.Contains(R.Id.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such district: ") + R.Id.ToString()); continue; }
				if (R.Kind == TEXT("District") && R.Tier < 0) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" a district row needs a tier")); continue; }
				if (R.Models.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Model")) + TEXT(" needs a model")); continue; }
			}
			else if (R.Kind == TEXT("Building"))
			{
				if (!XWBuilding::Find(R.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such building: ") + R.Id.ToString()); continue; }
			}
			else if (R.Kind == TEXT("CityBody"))
			{
				if (!GroundIds.Contains(R.Id.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" city body Id must be a terrain or feature: ") + R.Id.ToString()); continue; }
				if (R.Tier < 1 || R.Models.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" a city body row needs a population tier (1+) and a model")); continue; }
			}
			else if (R.Kind == TEXT("Improvement"))
			{
				FString ImpId = R.Id.ToString(), ResId, Look;   // 「改良+资源」：这种改良建在这种资源上时的样子；「改良@Look」：神的地形底座上的变体
				{
					FString Head;
					if (ImpId.Split(TEXT("@"), &Head, &Look)) { ImpId = Head; }
				}
				ImpId.Split(TEXT("+"), &ImpId, &ResId);
				if (!XWImprovements::Find(FName(*ImpId))) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such improvement: ") + R.Id.ToString()); continue; }
				if (!ResId.IsEmpty() && !XWResources::Find(FName(*ResId))) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" no such resource: ") + ResId); continue; }
			}
			else if (R.Kind != TEXT("State") && R.Kind != TEXT("Path") && R.Kind != TEXT("HomeBase") && R.Kind != TEXT("Landmark"))
			{
				OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be District / CityBody / Base / Building / Path / Improvement / State / HomeBase / Landmark: ") + R.Kind);
				continue;
			}
			if ((R.Kind == TEXT("Improvement") || R.Kind == TEXT("State") || R.Kind == TEXT("Path") || R.Kind == TEXT("HomeBase") || R.Kind == TEXT("Landmark")) && R.Models.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Model")) + TEXT(" needs a model")); continue; }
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

	const FXWMapModelRow* FindDistrict(FName DistrictId, int32 Tier, FName Pathway)
	{
		for (int32 T = Tier; T >= 0; --T)
		{
			const FXWMapModelRow* Generic = nullptr;
			for (const FXWMapModelRow& R : GetRows())
			{
				if (R.Kind != TEXT("District") || R.Id != DistrictId || R.Tier != T) { continue; }
				if (!Pathway.IsNone() && R.Pathway == Pathway) { return &R; }
				if (R.Pathway.IsNone()) { Generic = &R; }
			}
			if (Generic) { return Generic; }
		}
		return nullptr;
	}

	const FXWMapModelRow* FindBuilding(FName BuildingId, int32 Tier)
	{
		const FXWMapModelRow* Any = nullptr;
		for (const FXWMapModelRow& R : GetRows())
		{
			if (R.Kind != TEXT("Building") || R.Id != BuildingId) { continue; }
			if (R.OnTier >= 0 && R.OnTier == Tier) { return &R; }
			if (R.OnTier < 0) { Any = &R; }
		}
		if (!Any && Tier < 0) { return Find(TEXT("Building"), BuildingId); }   // 只问有没有这栋（升档）：哪一行都行
		return Any;
	}

	const FXWMapModelRow* FindCityBody(FName TerrainOrFeatureId, int32 PopTier)
	{
		for (int32 T = PopTier; T >= 1; --T)
		{
			for (const FXWMapModelRow& R : GetRows())
			{
				if (R.Kind == TEXT("CityBody") && R.Id == TerrainOrFeatureId && R.Tier == T) { return &R; }
			}
		}
		return nullptr;
	}

	FString ResolvePath(const FString& Model, const TCHAR* ColorFolder, const TCHAR* ColorSuffix)
	{
		return Model.Replace(TEXT("{Color}"), ColorFolder, ESearchCase::CaseSensitive)
			.Replace(TEXT("{color}"), ColorSuffix, ESearchCase::CaseSensitive);
	}
}
