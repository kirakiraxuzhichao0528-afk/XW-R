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

/** ⭐ 区域自带的基础产出（⏳ 占位数值） */
FYields GetBaseYields(EDistrictType Type)
{
	FYields Result;

	switch (Type)
	{
	// --- ⏳⏳ **城市中心的基础税基**（M8.7-R，2026-09-09 用户要求：「加产出」）---
	//
	//   ⚠️⚠️ 这一条**偏离文明6** —— ⭐ 文明6 的城市中心不产金币，
	//      那里的金币来自**地块 + 商业中心 + 商路**，⚠️ 而亏损由**玩家**去管。
	//
	//   ⭐ 本作的实测问题：金币只从 海岸/湖泊地块 + 商业中心 + 市场 + 商路 来，
	//      ⚠️ 而 600 回合里**市场只建成过 1 座** —— ⭐⭐ 内陆城基本零收入，
	//      每栋楼却要 1–2 金币维护。⚠️ 于是每个文明都稳定欠债。
	//
	//   ⭐⭐ **文明6 的正解是把商业中心那条线开起来**（那是 AI 的问题，不是数值），
	//      ⏳ 这里先给一个税基把账面拉平，🔗 M8.8 真算经济模型时再回来。
	//   ⚠️ 记在这里，别让它变成"一直就是这样"。
	case EDistrictType::CityCenter:           Result.Set(EYieldType::Gold, 2.0f); break;

	case EDistrictType::HolySite:             Result.Set(EYieldType::Faith, 1.0f); break;
	case EDistrictType::Campus:               Result.Set(EYieldType::Science, 1.0f); break;
	case EDistrictType::Encampment:           Result.Set(EYieldType::Production, 1.0f); break;
	case EDistrictType::Workshop:             Result.Set(EYieldType::Production, 1.0f); break;   // 工匠区（4d，占位）
	// ⚠️ 2026-09-26：神性回廊（40 神性 / 回合）删除（旧 H-101）。
	//    神性改由王庭 +2、旧日方尖碑 +3 起步（建筑核定表 B1）。
	default:
		// 保护区、政府广场没有区域基础产出
		break;
	}

	// ⚠️ 2026-09-22：原先这里有「神迹轨产出 ×1.5 且额外渗神性」那一段 ——
	//    ⭐ 轨道已整个删除（用户：「现在不要神迹轨了」）。



	return Result;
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
		FName Constellation;   // 学者专长（2026-10-26）
	};

	TArray<FDistrictRow>& DistrictTagRows() { static TArray<FDistrictRow> Rows; return Rows; }
	bool& DistrictTagLoaded() { static bool b = false; return b; }

	void LoadDistrictTable(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Tags"), TEXT("GoldMaintenance"), TEXT("SpecialistYields") };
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

FName GetConstellation(EDistrictType Type)
{
	const FDistrictRow* Row = DistrictRowOf(Type);
	return Row ? Row->Constellation : FName();
}

} // namespace XWDistrict
