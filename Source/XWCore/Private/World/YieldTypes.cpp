// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/YieldTypes.h"
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/DistrictTypes.h"

#include "World/ImprovementTypes.h"
#include "World/Modifiers.h"
#include "World/LandmarkTypes.h"
#include "World/ResourceTypes.h"
#include "World/WorldMap.h"
#include "Core/XWText.h"

const TCHAR* GetYieldName(EYieldType Yield)
{
	switch (Yield)
	{
	case EYieldType::Food:       return XWText::Ptr(TEXT("Enum.EYieldType.Food"));
	case EYieldType::Production: return XWText::Ptr(TEXT("Enum.EYieldType.Production"));
	case EYieldType::Gold:       return XWText::Ptr(TEXT("Enum.EYieldType.Gold"));
	case EYieldType::Science:    return XWText::Ptr(TEXT("Enum.EYieldType.Science"));
	case EYieldType::Culture:    return XWText::Ptr(TEXT("Enum.EYieldType.Culture"));
	case EYieldType::Faith:      return XWText::Ptr(TEXT("Enum.EYieldType.Faith"));
	case EYieldType::Divinity:   return XWText::Ptr(TEXT("Enum.EYieldType.Divinity"));
	default:                     return XWText::Ptr(TEXT("Enum.EYieldType.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetYieldName */
const TCHAR* GetYieldId(EYieldType Value)
{
	switch (Value)
	{
	case EYieldType::Food: return TEXT("Food");
	case EYieldType::Production: return TEXT("Production");
	case EYieldType::Gold: return TEXT("Gold");
	case EYieldType::Science: return TEXT("Science");
	case EYieldType::Culture: return TEXT("Culture");
	case EYieldType::Faith: return TEXT("Faith");
	case EYieldType::Divinity: return TEXT("Divinity");
	default: return TEXT("?");
	}
}

FString FYields::ToString() const
{
	TArray<FString> Parts;
	for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
	{
		if (!FMath::IsNearlyZero(Values[Index]))
		{
			Parts.Add(FString::Printf(TEXT("%s %.1f"),
				GetYieldName((EYieldType)Index), Values[Index]));
		}
	}
	return Parts.Num() > 0 ? FString::Join(Parts, TEXT("  ")) : XWText::Str(TEXT("Yield.None"));
}

FYields FYieldTable::ComputeTileYields(const FTile& Tile,
	const FCivilizationProgress* Viewer) const
{
	FYields Result;

	// ⭐ 神迹格（2026-09-25，ER-4-5a）：可工作的给神迹表的产出，**取代**地形 / 地貌 / 资源；
	//    不可工作的（不可通行）没有产出。神迹格上也不会有改良。
	if (Tile.Landmark.IsValid())
	{
		if (const FLandmarkDef* Landmark = XWLandmarks::Find(Tile.Landmark))
		{
			return Landmark->bWorkable ? Landmark->TileYields : Result;
		}
	}

	// 三层逐项相加，与移动消耗的处理方式一致：
	// 起伏定基础、地貌叠加。这样"丘陵森林"自然等于两者之和，
	// 不用为每种组合单独列表。
	Result += TerrainYields[(int32)Tile.Terrain];
	Result += FeatureYields[(int32)Tile.Feature];
	Result += ElevationYields[(int32)Tile.Elevation];

	// ⭐ 泛滥平原按底下的地形给（2026-09-24，ER-1-4，civilopedia 三个泛滥平原页）：
	//    沙漠泛滥平原 +2 食物；草原 / 平原泛滥平原与底地形相同，不加。
	//    ⚠️ 本作只有一种泛滥平原地貌，所以不能走 FeatureYields 这张定长表。
	if (Tile.Feature == EFeatureType::Floodplains && (int32)Tile.Terrain < (int32)ETerrainType::Num)
	{
		Result += FloodplainYields[(int32)Tile.Terrain];   // L9c-E1：沙漠 + 2 食物原来写死在这里，挪进 TerrainYields.csv 的 Floodplain 行
	}

	// ⭐ 资源的产出（M5.1）。
	//
	// ⚠️ 安抚物那一类的 Yields 恒为空 —— 它产出的是"走过去能采到一件实物"，
	//    不是地块产出。所以这里不需要按类分支，加上去就是了。
	const FImprovementDef* Improvement =   // 被破坏的不算（d4-c）
		Tile.GetWorkingImprovement().IsValid() ? XWImprovements::Find(Tile.Improvement) : nullptr;

	if (Tile.Resource.IsValid())
	{
		const FResourceDefinition* Resource = XWResources::Find(Tile.Resource);
		if (Resource && XWResources::IsVisibleTo(*Resource, Viewer))
		{
			Result += Resource->Yields;

			// ⭐ 文明6：资源**改良之后才给全额**。
			// ⚠️ 只有"配得上"的改良才算 —— 在铁矿上盖农场不给加成。
			if (Improvement && Improvement->Improves(Resource->Name))
			{
				Result += Resource->Yields;
			}
		}
	}

	// ⭐ 改良设施本身的产出（与资源加成是两回事）
	if (Improvement)
	{
		Result += Improvement->Yields;
		Result += XWModifiers::SumTileYields(Improvement->Effects, Tile);   // 改良给自己这一格的加成（Effects 列，如麦田临河 +1 生产；3d-3b）
	}

	// 产出不应为负。地貌可以扣（比如雨林扣生产力），但不能扣成负数。
	for (float& Value : Result.Values)
	{
		Value = FMath::Max(0.0f, Value);
	}

	return Result;
}

FYields FYieldTable::ComputeTileYields(const FWorldMap& Map, int32 TileIndex,
	const FCivilizationProgress* Viewer) const
{
	const FTile& Tile = Map.GetTile(TileIndex);
	FYields Result = ComputeTileYields(Tile, Viewer);
	if (Tile.Landmark.IsValid())
	{
		return Result;   // 神迹格自己不吃相邻神迹
	}
	Result += ComputeSameNeighborYields(Map, TileIndex, Tile.GetWorkingImprovement());

	// ⭐ 相邻神迹：同一个神迹对这一格只算一次（它可能有好几格挨着这格）
	TArray<int32> Neighbors;
	Map.GetGrid().GetNeighbors(TileIndex, Neighbors);
	TArray<FLandmarkId, TInlineAllocator<6>> Seen;
	for (int32 Near : Neighbors)
	{
		const FLandmarkId Id = Map.GetTile(Near).Landmark;
		if (!Id.IsValid() || Seen.Contains(Id)) { continue; }
		Seen.Add(Id);

		const FLandmarkDef* Landmark = XWLandmarks::Find(Id);
		if (!Landmark) { continue; }

		Result += Landmark->AdjacentYields;

		// 骨田（百内国家公园）：相邻格的**地形**产出翻倍 —— 再加一份地形产出
		if (Landmark->HasEffect(ELandmarkEffect::DoubleAdjacentTerrain))
		{
			Result += TerrainYields[(int32)Tile.Terrain];
		}
	}

	// ⭐ 相邻改良给的产出（神的特色 L9b，改良表 `Specials` 的 `NeighborYield.*`：梦花园附近改良生产 −1、黄花田相邻麦田食物 −1）——
	//    只给有改良（没被破坏）的格；条件「改良」在这一格上判断；每个相邻的那种改良各算一次；扣完不为负
	const FImprovementId Mine = Tile.GetWorkingImprovement();
	if (Mine.IsValid())
	{
		static const FString NeighborPrefix(TEXT("NeighborYield."));
		bool bTouched = false;
		for (int32 Near : Neighbors)
		{
			const FImprovementDef* NearDef = Near != INDEX_NONE ? XWImprovements::Find(Map.GetTile(Near).GetWorkingImprovement()) : nullptr;
			if (!NearDef) { continue; }
			for (const FModifierEntry& E : NearDef->Specials)
			{
				const FString Id = E.Effect.ToString();
				EYieldType Type = EYieldType::Food;
				if (!Id.StartsWith(NeighborPrefix) || !XWData::FindEnumByName(Id.RightChop(NeighborPrefix.Len()), &GetYieldId, Type)) { continue; }
				bool bAll = true;
				for (const FModifierCondition& C : E.Conditions)
				{
					const bool bHolds = C.Kind == TEXT("Improvement") && XWImprovements::IsKind(Mine, C.Name);
					bAll &= C.bNegate ? !bHolds : bHolds;
				}
				if (bAll) { Result.Values[(int32)Type] += E.Value; bTouched = true; }
			}
		}
		if (bTouched) { for (float& Value : Result.Values) { Value = FMath::Max(0.0f, Value); } }
	}
	return Result;
}

FYields FYieldTable::ComputeSameNeighborYields(const FWorldMap& Map, int32 TileIndex, FImprovementId Improvement)
{
	const FImprovementDef* Def = XWImprovements::Find(Improvement);
	if (!Def || Def->SameNeighborYields.IsZero()) { return FYields(); }
	TArray<int32> Neighbors;
	Map.GetGrid().GetNeighbors(TileIndex, Neighbors);
	int32 Same = 0;
	for (int32 Near : Neighbors)
	{
		if (Near != INDEX_NONE && XWImprovements::IsKind(Map.GetTile(Near).GetWorkingImprovement(), Def->GetBaseKind())) { ++Same; }
	}
	const int32 Times = FMath::Min(Same / 2, FMath::Max(0, XWParams::Get<FDistrictParams>().SameNeighborMaxTimes));
	return Times > 0 ? Def->SameNeighborYields * (float)Times : FYields();
}

namespace
{
	// 地块的基础产出（第一版落地 L9c-E1 从这里挪进 TerrainYields.csv，数不变）：地形、地貌、起伏各一行，泛滥平原按底下的地形另加
	FYieldTable& TerrainTable() { static FYieldTable T; return T; }
	bool& TerrainTableLoaded() { static bool b = false; return b; }

	void LoadTerrainYields(TArray<FString>& OutErrors)
	{
		FYieldTable Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("TerrainYields.csv"), { TEXT("Kind"), TEXT("Id") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const FString Kind = T.Get(Row, T.FindColumn(TEXT("Kind")));
				const FString Id = T.Get(Row, T.FindColumn(TEXT("Id")));
				FYields* Y = nullptr;
				ETerrainType Terrain = ETerrainType::Num;
				EFeatureType Feature = EFeatureType::Num;
				EElevationType Elevation = EElevationType::Num;
				if ((Kind == TEXT("Terrain") || Kind == TEXT("Floodplain")) && XWData::FindEnumByName(Id, &GetTerrainId, Terrain)) { Y = Kind == TEXT("Terrain") ? &Out.TerrainYields[(int32)Terrain] : &Out.FloodplainYields[(int32)Terrain]; }
				else if (Kind == TEXT("Feature") && XWData::FindEnumByName(Id, &GetFeatureId, Feature)) { Y = &Out.FeatureYields[(int32)Feature]; }
				else if (Kind == TEXT("Elevation") && XWData::FindEnumByName(Id, &GetElevationId, Elevation)) { Y = &Out.ElevationYields[(int32)Elevation]; }
				if (!Y) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" unknown ") + Kind + TEXT(": ") + Id); continue; }
				for (int32 K = 0; K < (int32)EYieldType::Num; ++K)
				{
					const int32 Col = T.FindColumn(GetYieldId((EYieldType)K));
					if (Col == INDEX_NONE || T.Get(Row, Col).TrimStartAndEnd().IsEmpty()) { continue; }
					float V = 0.0f;
					XWData::ParseFloat(T, Row, Col, V, OutErrors);
					Y->Set((EYieldType)K, V);
				}
			}
		}
		TerrainTable() = MoveTemp(Out);
		TerrainTableLoaded() = true;
	}

	FXWDataTableRegistrar GTerrainYields(TEXT("TerrainYields"), [](TArray<FString>& OutErrors) { LoadTerrainYields(OutErrors); });
}

const FYieldTable& FYieldTable::GetPlaceholder()
{
	if (!TerrainTableLoaded()) { TArray<FString> Errors; LoadTerrainYields(Errors); XWData::LogErrors(TEXT("TerrainYields"), Errors); }
	return TerrainTable();
}
