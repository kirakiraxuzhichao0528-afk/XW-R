// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AppeasementKinds.h"

#include "Core/XWData.h"
#include "World/Items.h"

namespace XWAppeasementKinds
{

namespace
{
	const TCHAR* File = TEXT("AppeasementKinds.csv");

	TArray<FAppeasementKindDef>& Storage() { static TArray<FAppeasementKindDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Features"), TEXT("Elevations"), TEXT("Terrains"), TEXT("Attributes") };
		TArray<FAppeasementKindDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);

		TSet<FName> Ids;
		TSet<FString> Names;
		TSet<EFeatureType> SeenFeatures;
		TSet<EElevationType> SeenElevations;
		TSet<ETerrainType> SeenTerrains;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FAppeasementKindDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Name = XWData::Text(TEXT("AppeasementKinds"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Features"), &GetFeatureId, D.Features, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Elevations"), &GetElevationId, D.Elevations, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Terrains"), &GetTerrainId, D.Terrains, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Attributes"), &GetAttributeId, D.Attributes, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			{
				TSet<EAttribute> Distinct(D.Attributes);
				if (D.Attributes.Num() != static_cast<int32>(EAttribute::Num) || Distinct.Num() != static_cast<int32>(EAttribute::Num))
				{
					OutErrors.Add(T.Where(Row, TEXT("Attributes")) + TEXT(" must list each attribute once"));
					continue;
				}
			}
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" empty or duplicate")); continue; }
			bool bDup = false;
			for (EFeatureType F : D.Features) { if (SeenFeatures.Contains(F)) { bDup = true; } SeenFeatures.Add(F); }
			for (EElevationType E : D.Elevations) { if (SeenElevations.Contains(E)) { bDup = true; } SeenElevations.Add(E); }
			for (ETerrainType Te : D.Terrains) { if (SeenTerrains.Contains(Te)) { bDup = true; } SeenTerrains.Add(Te); }
			if (bDup) { OutErrors.Add(T.Where(Row) + TEXT(" a tile type already belongs to another kind (each tile type yields one kind)")); continue; }
			Ids.Add(D.Id);
			Names.Add(D.Name);
			Out.Add(MoveTemp(D));
		}

		// 覆盖：除了「无」、平地、大洋，每种地貌 / 起伏 / 地形都要有对应的一种
		for (int32 F = 0; F < static_cast<int32>(EFeatureType::Num); ++F)
		{
			if (static_cast<EFeatureType>(F) != EFeatureType::None && !SeenFeatures.Contains(static_cast<EFeatureType>(F)))
			{
				OutErrors.Add(FString::Printf(TEXT("%s no kind for feature \"%s\""), File, GetFeatureName(static_cast<EFeatureType>(F))));
			}
		}
		for (int32 E = 0; E < static_cast<int32>(EElevationType::Num); ++E)
		{
			if (static_cast<EElevationType>(E) != EElevationType::Flat && !SeenElevations.Contains(static_cast<EElevationType>(E)))
			{
				OutErrors.Add(FString::Printf(TEXT("%s no kind for elevation \"%s\""), File, GetElevationName(static_cast<EElevationType>(E))));
			}
		}
		for (int32 Te = 0; Te < static_cast<int32>(ETerrainType::Num); ++Te)
		{
			if (static_cast<ETerrainType>(Te) != ETerrainType::Ocean && !SeenTerrains.Contains(static_cast<ETerrainType>(Te)))
			{
				OutErrors.Add(FString::Printf(TEXT("%s no kind for terrain \"%s\""), File, GetTerrainName(static_cast<ETerrainType>(Te))));
			}
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("AppeasementKinds"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FAppeasementKindDef& D : Storage()) { D.Name = XWData::Text(TEXT("AppeasementKinds"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字
}

const TArray<FAppeasementKindDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("AppeasementKinds"), Errors);
	}
	return Storage();
}

const FAppeasementKindDef* Find(FName Id)
{
	for (const FAppeasementKindDef& D : GetAll())
	{
		if (D.Id == Id) { return &D; }   // 只认 Id（数据、剧情、场景都写 Id）
	}
	return nullptr;
}

FName FindForTile(const FTile& Tile)
{
	for (const FAppeasementKindDef& D : GetAll()) { if (Tile.Feature != EFeatureType::None && D.Features.Contains(Tile.Feature)) { return D.Id; } }
	for (const FAppeasementKindDef& D : GetAll()) { if (Tile.Elevation != EElevationType::Flat && D.Elevations.Contains(Tile.Elevation)) { return D.Id; } }
	for (const FAppeasementKindDef& D : GetAll()) { if (D.Terrains.Contains(Tile.Terrain)) { return D.Id; } }
	return NAME_None;
}

} // namespace XWAppeasementKinds

// ---------------------------------------------------------------------------
// 登记进道具内容表：道具不回头调安抚物
// ---------------------------------------------------------------------------

namespace
{
	// 安抚物种类：`AppeasementKinds.csv` 一种一行。
	// 能力位对所有安抚物都一样，差别在实例上（品级、凝固的理性），因为它是掷出来的。
	void AppendAppeasementItemDefs(TArray<FItemDef>& Out)
	{
		for (const FAppeasementKindDef& Kind : XWAppeasementKinds::GetAll())
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Kind.Id;
			Def.DisplayName = Kind.Name;
			Def.Category = XWItems::GetAppeasementCategory();
			Def.Tags.Add(FName(TEXT("Lootable")));

			Def.bStorable = true;
			Def.bDroppable = true;
			Def.bContainable = false;   // 安抚物不能被容纳
			Def.SlotCost = 1;           // 一件占一格
		}
	}

	FXWItemKindRegistrar GAppeasementItems(1, &AppendAppeasementItemDefs);
}
