// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/DistrictTypes.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/BuildingTypes.h"

bool FDistrict::HasBuilding(FName Id) const
{
	return Buildings.ContainsByPredicate(
		[Id](const FDistrictBuilding& B) { return XWBuilding::IsKind(B.Id, Id); });
}

const TCHAR* GetDistrictTypeName(EDistrictType Type)
{
	switch (Type)
	{
	case EDistrictType::CityCenter:      return XWText::Ptr(TEXT("Enum.EDistrictType.CityCenter"));
	case EDistrictType::HolySite:        return XWText::Ptr(TEXT("Enum.EDistrictType.HolySite"));
	case EDistrictType::Campus:          return XWText::Ptr(TEXT("Enum.EDistrictType.Campus"));
	case EDistrictType::Encampment:      return XWText::Ptr(TEXT("Enum.EDistrictType.Encampment"));
	case EDistrictType::Preserve:        return XWText::Ptr(TEXT("Enum.EDistrictType.Preserve"));
	case EDistrictType::GovernmentPlaza: return XWText::Ptr(TEXT("Enum.EDistrictType.GovernmentPlaza"));
	case EDistrictType::Commercial:      return XWText::Ptr(TEXT("Enum.EDistrictType.Commercial"));
	case EDistrictType::Harbor:          return XWText::Ptr(TEXT("Enum.EDistrictType.Harbor"));
	case EDistrictType::Workshop:        return XWText::Ptr(TEXT("Enum.EDistrictType.Workshop"));
	case EDistrictType::Arena:           return XWText::Ptr(TEXT("Enum.EDistrictType.Arena"));
	case EDistrictType::BardPlaza:       return XWText::Ptr(TEXT("Enum.EDistrictType.BardPlaza"));
	case EDistrictType::EnvoyQuarter:    return XWText::Ptr(TEXT("Enum.EDistrictType.EnvoyQuarter"));
	default:                             return XWText::Ptr(TEXT("Enum.EDistrictType.Default"));
	}
}

/**
 * ⭐ 区域的**英文 id** —— 进步树、内容表、存档里都用它。
 *
 * ⚠️ 之所以要单独有这么一个函数：早先 BoostDetector 与 PolicySystem
 *    各自手抄了一份 id 表。两份手抄表迟早会不一致，
 *    而症状是"某个尤里卡永远不触发"这种查不出来的毛病。
 */
const TCHAR* GetDistrictTypeId(EDistrictType Type)
{
	switch (Type)
	{
	case EDistrictType::CityCenter:      return TEXT("CityCenter");
	case EDistrictType::HolySite:        return TEXT("HolySite");
	case EDistrictType::Campus:          return TEXT("Campus");
	case EDistrictType::Encampment:      return TEXT("Encampment");
	case EDistrictType::Preserve:        return TEXT("Preserve");
	case EDistrictType::GovernmentPlaza: return TEXT("GovernmentPlaza");
	case EDistrictType::Commercial:      return TEXT("Commercial");
	case EDistrictType::Harbor:          return TEXT("Harbor");
	case EDistrictType::Workshop:        return TEXT("Workshop");
	case EDistrictType::Arena:           return TEXT("Arena");
	case EDistrictType::BardPlaza:       return TEXT("BardPlaza");
	case EDistrictType::EnvoyQuarter:    return TEXT("EnvoyQuarter");
	default:                             return TEXT("Unknown");
	}
}

bool IsSpecialtyDistrict(EDistrictType Type)
{
	// 文明6 的「专业区域」才占人口名额；政府广场不占。
	switch (Type)
	{
	case EDistrictType::HolySite:
	case EDistrictType::Campus:
	case EDistrictType::Encampment:
	case EDistrictType::Preserve:
	case EDistrictType::Commercial:
	case EDistrictType::Harbor:
	case EDistrictType::Workshop:
	case EDistrictType::Arena:
	case EDistrictType::BardPlaza:
	case EDistrictType::EnvoyQuarter:
		return true;
	default:
		return false;
	}
}


const TCHAR* GetPlacementResultName(EDistrictPlacementResult Result)
{
	switch (Result)
	{
	case EDistrictPlacementResult::Ok:                        return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.Ok"));
	case EDistrictPlacementResult::InvalidCity:               return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.InvalidCity"));
	case EDistrictPlacementResult::InvalidTile:               return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.InvalidTile"));
	case EDistrictPlacementResult::TooFarFromCenter:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TooFarFromCenter"));
	case EDistrictPlacementResult::NotOwnedByCity:            return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NotOwnedByCity"));
	case EDistrictPlacementResult::TileAlreadyHasDistrict:    return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TileAlreadyHasDistrict"));
	case EDistrictPlacementResult::TileHasWonder:             return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TileHasWonder"));
	case EDistrictPlacementResult::CityAlreadyHasThisDistrict:
		return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.CityAlreadyHasThisDistrict"));
	case EDistrictPlacementResult::TileIsCityCenter:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TileIsCityCenter"));
	case EDistrictPlacementResult::TerrainNotAllowed:         return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TerrainNotAllowed"));
	case EDistrictPlacementResult::NeedsWater:                return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsWater"));
	case EDistrictPlacementResult::NeedsAdjacentLand:         return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsAdjacentLand"));
	case EDistrictPlacementResult::NeedsWaterSource:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsWaterSource"));
	case EDistrictPlacementResult::NeedsOpenWater:            return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsOpenWater"));
	case EDistrictPlacementResult::NeedsAdjacentCityCenter:   return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsAdjacentCityCenter"));
	case EDistrictPlacementResult::ForbiddenNextToCityCenter: return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.ForbiddenNextToCityCenter"));
	case EDistrictPlacementResult::NeedsFloodplains:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsFloodplains"));
	case EDistrictPlacementResult::NeedsFlatTerrain:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NeedsFlatTerrain"));
	case EDistrictPlacementResult::AlreadyHasOnePerCivilization:
		return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.AlreadyHasOnePerCivilization"));
	case EDistrictPlacementResult::PopulationTooLow:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.PopulationTooLow"));
	default:                                                  return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.Default"));
	}
}

namespace XWDistrict
{

/**
 * ⭐ 区域的放置规则。
 *
 * ⚠️⚠️ **2026-09-08 重建**：⭐ 这个函数被我一次 awk 批量替换误删了
 *    （匹配到了 `IsSpecialtyDistrict` 里的同名 case）。
 *    ⭐⭐ 已按 `docs/实施记录/M3-区域与建造.md` 里那两张表**逐行重建** ——
 *    ⚠️ 那两张表记的是**真文明6 的规则**，不是我拟的。
 *
 * ⭐ 绝大多数区域用默认值（陆地、非山、每城一个、两条轨道都走得）。
 */
const FDistrictPlacementRule& GetPlacementRule(EDistrictType Type)
{
	static const TMap<EDistrictType, FDistrictPlacementRule> Rules = []()
	{
		TMap<EDistrictType, FDistrictPlacementRule> Out;

		// --- ⚠️ 不能邻接市中心：英灵场 / 保护区 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bForbidsAdjacentToCityCenter = true;
			Out.Add(EDistrictType::Encampment, Rule);
			Out.Add(EDistrictType::Preserve, Rule);
		}

		// --- ⭐ 政府广场：每文明限 1 个 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bOnePerCivilization = true;
			Out.Add(EDistrictType::GovernmentPlaza, Rule);
		}

		// --- 港湾（3d-6）：建在挨着陆地的水格上 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bRequiresWater = true;
			Rule.bRequiresAdjacentLand = true;
			Out.Add(EDistrictType::Harbor, Rule);
		}

		// ⚠️ 2026-09-26：水上乐园、水渠、运河、邻里、堤坝、机场、太空港
		//    的放置规则随区域一并删除；做到那些时代时按星位图重加。

		return Out;
	}();

	static const FDistrictPlacementRule Default;
	const FDistrictPlacementRule* Found = Rules.Find(Type);
	return Found ? *Found : Default;
}

/** 区域自带的基础产出：`Districts.csv` 的 BaseYields 列（第一版落地 L9c-E1 从这里的 switch 挪过去，数不变；城市中心的 2 金币是税基，偏离文明6，原注释搬进表头） */
FYields GetBaseYields(EDistrictType Type)
{
	return XWDistrict::GetTableBaseYields(Type);
}

float GetDistrictHousing(EDistrictType Type, const FTile& Tile)
{
	// ⚠️ 2026-09-26：唯一给住房的区域「邻里」随清场删除（B8 已定社区不再是区域）。
	return 0.0f;
}

EDistrictPlacementResult CheckTerrain(EDistrictType Type, const FTile& Tile,
	const FDistrictNeighborInfo& Neighbors)
{
	const FDistrictPlacementRule& Rule = GetPlacementRule(Type);

	// --- 水域 / 陆地 ---
	if (Rule.bRequiresWater)
	{
		if (!Tile.IsWater())
		{
			return EDistrictPlacementResult::NeedsWater;
		}
		if (Rule.bRequiresAdjacentLand && !Neighbors.bAdjacentToLand)
		{
			return EDistrictPlacementResult::NeedsAdjacentLand;
		}
	}
	else if (Tile.IsWater())
	{
		return EDistrictPlacementResult::TerrainNotAllowed;
	}

	// ⭐ 神迹格上不能建区域（civilopedia：自然奇观不可改动；2026-09-25 ER-4-5a）
	if (Tile.Landmark.IsValid())
	{
		return EDistrictPlacementResult::TerrainNotAllowed;
	}

	// --- 起伏 ---
	// ⚠️ 文明6 里**没有任何区域**能建在山上
	if (Tile.Elevation == EElevationType::Mountains && !Rule.bAllowMountains)
	{
		return EDistrictPlacementResult::TerrainNotAllowed;
	}
	if (Tile.Elevation == EElevationType::Hills && !Rule.bAllowHills)
	{
		return EDistrictPlacementResult::TerrainNotAllowed;
	}
	if (Rule.bRequiresFlat && Tile.Elevation != EElevationType::Flat)
	{
		return EDistrictPlacementResult::NeedsFlatTerrain;
	}

	// --- 地形白名单 ---
	if (Rule.AllowedTerrains.Num() > 0 && !Rule.AllowedTerrains.Contains(Tile.Terrain))
	{
		return EDistrictPlacementResult::TerrainNotAllowed;
	}

	// --- 泛滥平原（堤坝） ---
	if (Rule.bRequiresFloodplains && Tile.Feature != EFeatureType::Floodplains)
	{
		return EDistrictPlacementResult::NeedsFloodplains;
	}

	// --- 与城市中心的关系 ---
	if (Rule.bRequiresAdjacentToCityCenter && !Neighbors.bAdjacentToCityCenter)
	{
		return EDistrictPlacementResult::NeedsAdjacentCityCenter;
	}
	if (Rule.bForbidsAdjacentToCityCenter && Neighbors.bAdjacentToCityCenter)
	{
		return EDistrictPlacementResult::ForbiddenNextToCityCenter;
	}

	// --- ⭐ 开阔水面（运河）—— ⚠️ 河流与绿洲不算，要的是船走得了的水 ---
	if (Rule.bRequiresOpenWater && !Neighbors.bAdjacentToOpenWater)
	{
		return EDistrictPlacementResult::NeedsOpenWater;
	}

	// --- 水源（水渠） ---
	if (Rule.bRequiresWaterSource && !Neighbors.bAdjacentToWaterSource)
	{
		return EDistrictPlacementResult::NeedsWaterSource;
	}

	return EDistrictPlacementResult::Ok;
}

} // namespace XWDistrict

// ---------------------------------------------------------------------------
// 区域数据表 `Districts.csv`（3d-6，2026-10-20）：区域种类还在代码里（枚举），表里先放标签
// ---------------------------------------------------------------------------

namespace XWDistrict
{

namespace
{
	/** 区域表的一行：标签、维护费、每位专家的产出（L2a-5a） */
	struct FDistrictRow
	{
		TArray<FName> Tags;
		float GoldMaintenance = 0.0f;
		FYields SpecialistYields;
		/** 区域自带的基础产出（L9c-E1） */
		FYields BaseYields;
		FName Constellation;   // 学者专长（2026-10-26）
	};

	TArray<FDistrictRow>& DistrictTagRows() { static TArray<FDistrictRow> Rows; return Rows; }
	bool& DistrictTagLoaded() { static bool b = false; return b; }

	void LoadDistrictTable(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Tags"), TEXT("GoldMaintenance"), TEXT("SpecialistYields"), TEXT("BaseYields") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Districts.csv"), Required, T, OutErrors);
		TArray<FDistrictRow> Out;
		Out.SetNum((int32)EDistrictType::Num);
		TArray<bool> Seen;
		Seen.Init(false, (int32)EDistrictType::Num);
		TArray<FString> Ids;
		for (int32 I = 0; I < (int32)EDistrictType::Num; ++I) { Ids.Add(GetDistrictTypeId((EDistrictType)I)); }
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			int32 Index = 0;
			if (!XWData::ParseChoice(T, Row, T.FindColumn(TEXT("Id")), Ids, Index, OutErrors)) { continue; }
			if (Seen[Index]) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicated")); continue; }
			Seen[Index] = true;
			XWData::ParseIdList(T, Row, TEXT("Tags"), Out[Index].Tags);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("GoldMaintenance")), Out[Index].GoldMaintenance, OutErrors);
			XWData::ParseYieldsCell(T, Row, T.FindColumn(TEXT("SpecialistYields")), Out[Index].SpecialistYields, OutErrors);
			XWData::ParseYieldsCell(T, Row, T.FindColumn(TEXT("BaseYields")), Out[Index].BaseYields, OutErrors);
			Out[Index].Constellation = XWData::ParseIdCell(T, Row, TEXT("Constellation"));
		}
		for (int32 I = 0; I < (int32)EDistrictType::Num; ++I)
		{
			if (!Seen[I]) { OutErrors.Add(FString(TEXT("Districts.csv: missing district ")) + Ids[I]); }
		}
		DistrictTagRows() = MoveTemp(Out);
		DistrictTagLoaded() = true;
	}

	FXWDataTableRegistrar GDistrictTable(TEXT("Districts"), [](TArray<FString>& OutErrors) { LoadDistrictTable(OutErrors); });
}

namespace
{
	const FDistrictRow* DistrictRowOf(EDistrictType Type)
	{
		if (!DistrictTagLoaded())   // 没经过统一读表（测试）时第一次用自己读
		{
			TArray<FString> Errors;
			LoadDistrictTable(Errors);
			XWData::LogErrors(TEXT("Districts"), Errors);
		}
		const TArray<FDistrictRow>& Rows = DistrictTagRows();
		return Rows.IsValidIndex((int32)Type) ? &Rows[(int32)Type] : nullptr;
	}
}

const TArray<FName>& GetTags(EDistrictType Type)
{
	static const TArray<FName> Empty;
	const FDistrictRow* Row = DistrictRowOf(Type);
	return Row ? Row->Tags : Empty;
}

float GetGoldMaintenance(EDistrictType Type)
{
	const FDistrictRow* Row = DistrictRowOf(Type);
	return Row ? Row->GoldMaintenance : 0.0f;
}

FYields GetSpecialistYields(EDistrictType Type)
{
	const FDistrictRow* Row = DistrictRowOf(Type);
	return Row ? Row->SpecialistYields : FYields();
}

FYields GetTableBaseYields(EDistrictType Type)
{
	const FDistrictRow* Row = DistrictRowOf(Type);
	return Row ? Row->BaseYields : FYields();
}

FName GetConstellation(EDistrictType Type)
{
	const FDistrictRow* Row = DistrictRowOf(Type);
	return Row ? Row->Constellation : FName();
}

} // namespace XWDistrict
