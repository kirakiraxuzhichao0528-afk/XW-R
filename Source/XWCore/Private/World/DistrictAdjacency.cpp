// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DistrictAdjacency.h"

#include "Entity/DistrictRegistry.h"
#include "Hex/HexGrid.h"
#include "World/ImprovementTypes.h"
#include "World/WorldMap.h"
#include "Core/XWData.h"
#include "World/LandmarkTypes.h"
#include "Core/XWText.h"

const TCHAR* GetAdjacencySourceName(EAdjacencySource Source)
{
	switch (Source)
	{
	case EAdjacencySource::Mountain:                    return XWText::Ptr(TEXT("Enum.EAdjacencySource.Mountain"));
	case EAdjacencySource::Woods:                       return XWText::Ptr(TEXT("Enum.EAdjacencySource.Woods"));
	case EAdjacencySource::Rainforest:                  return XWText::Ptr(TEXT("Enum.EAdjacencySource.Rainforest"));
	case EAdjacencySource::Reef:                        return XWText::Ptr(TEXT("Enum.EAdjacencySource.Reef"));
	case EAdjacencySource::River:                       return XWText::Ptr(TEXT("Enum.EAdjacencySource.River"));
	case EAdjacencySource::AnyDistrict:                 return XWText::Ptr(TEXT("Enum.EAdjacencySource.AnyDistrict"));
	case EAdjacencySource::CityCenterDistrict:          return XWText::Ptr(TEXT("Enum.EAdjacencySource.CityCenterDistrict"));
	case EAdjacencySource::HarborDistrict:              return XWText::Ptr(TEXT("Enum.EAdjacencySource.HarborDistrict"));
	case EAdjacencySource::WaterInfrastructureDistrict: return XWText::Ptr(TEXT("Enum.EAdjacencySource.WaterInfrastructureDistrict"));
	case EAdjacencySource::GovernmentPlazaDistrict:     return XWText::Ptr(TEXT("Enum.EAdjacencySource.GovernmentPlazaDistrict"));
	case EAdjacencySource::SpecificLandmark:            return XWText::Ptr(TEXT("Enum.EAdjacencySource.SpecificLandmark"));
	case EAdjacencySource::NaturalWonder:               return XWText::Ptr(TEXT("Enum.EAdjacencySource.NaturalWonder"));
	case EAdjacencySource::GeothermalFissure:           return XWText::Ptr(TEXT("Enum.EAdjacencySource.GeothermalFissure"));
	case EAdjacencySource::Wonder:                      return XWText::Ptr(TEXT("Enum.EAdjacencySource.Wonder"));
	case EAdjacencySource::SeaResource:                 return XWText::Ptr(TEXT("Enum.EAdjacencySource.SeaResource"));
	case EAdjacencySource::MineOrQuarry:                return XWText::Ptr(TEXT("Enum.EAdjacencySource.MineOrQuarry"));
	case EAdjacencySource::ArenaDistrict:               return XWText::Ptr(TEXT("Enum.EAdjacencySource.ArenaDistrict"));
	case EAdjacencySource::Water:                       return XWText::Ptr(TEXT("Enum.EAdjacencySource.Water"));
	case EAdjacencySource::Marsh:                       return XWText::Ptr(TEXT("Enum.EAdjacencySource.Marsh"));
	case EAdjacencySource::OpenPlains:                  return XWText::Ptr(TEXT("Enum.EAdjacencySource.OpenPlains"));
	default:                                            return XWText::Ptr(TEXT("Enum.EAdjacencySource.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAdjacencySourceName */
const TCHAR* GetAdjacencySourceId(EAdjacencySource Value)
{
	switch (Value)
	{
	case EAdjacencySource::Mountain: return TEXT("Mountain");
	case EAdjacencySource::Woods: return TEXT("Woods");
	case EAdjacencySource::Rainforest: return TEXT("Rainforest");
	case EAdjacencySource::Reef: return TEXT("Reef");
	case EAdjacencySource::River: return TEXT("River");
	case EAdjacencySource::AnyDistrict: return TEXT("AnyDistrict");
	case EAdjacencySource::CityCenterDistrict: return TEXT("CityCenterDistrict");
	case EAdjacencySource::HarborDistrict: return TEXT("HarborDistrict");
	case EAdjacencySource::WaterInfrastructureDistrict: return TEXT("WaterInfrastructureDistrict");
	case EAdjacencySource::GovernmentPlazaDistrict: return TEXT("GovernmentPlazaDistrict");
	case EAdjacencySource::SpecificLandmark: return TEXT("SpecificLandmark");
	case EAdjacencySource::NaturalWonder: return TEXT("NaturalWonder");
	case EAdjacencySource::GeothermalFissure: return TEXT("GeothermalFissure");
	case EAdjacencySource::Wonder: return TEXT("Wonder");
	case EAdjacencySource::SeaResource: return TEXT("SeaResource");
	case EAdjacencySource::MineOrQuarry: return TEXT("MineOrQuarry");
	case EAdjacencySource::ArenaDistrict: return TEXT("ArenaDistrict");
	case EAdjacencySource::Water: return TEXT("Water");
	case EAdjacencySource::Marsh: return TEXT("Marsh");
	case EAdjacencySource::OpenPlains: return TEXT("OpenPlains");
	default: return TEXT("?");
	}
}

bool IsAdjacencySourceImplemented(EAdjacencySource Source)
{
	// 全都接上了：最后一种「构筑神迹」第一版落地 L3a-3 接上（吟游者广场挨神迹 +2）。
	// ⚠️ 2026-09-11 把矿山/采石场从「没实现」里挪走时的教训照旧：「没人建得出来」和「规则没实现」长得一模一样
	return Source < EAdjacencySource::Num;
}

namespace XWAdjacency
{

namespace
{
	const TCHAR* File = TEXT("DistrictAdjacency.csv");

	TArray<TArray<FAdjacencyRule>>& Storage() { static TArray<TArray<FAdjacencyRule>> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	/** 区域相邻加成表（2026-10-02 从代码挪进数据；规则照文明6，英灵场没有相邻加成） */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("District"), TEXT("Source"), TEXT("Landmark"), TEXT("Yield"), TEXT("Amount"), TEXT("PerCount") };
		TArray<TArray<FAdjacencyRule>> Out;
		Out.SetNum((int32)EDistrictType::Num);
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			EDistrictType District = EDistrictType::CityCenter;
			FAdjacencyRule Rule;
			XWData::ParseEnumCell(T, Row, TEXT("District"), &GetDistrictTypeId, District, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Source"), &GetAdjacencySourceId, Rule.Source, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Yield"), &GetYieldId, Rule.Yield, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Amount")), Rule.Amount, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("PerCount")), Rule.PerCount, OutErrors);
			Rule.Landmark = XWData::ParseIdCell(T, Row, TEXT("Landmark"));
			Rule.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));   // 可以没有这一列（神的专属区域 起才有）
			if (OutErrors.Num() != Before) { continue; }
			if (Rule.PerCount < 1) { OutErrors.Add(T.Where(Row, TEXT("PerCount")) + TEXT(" must be >= 1")); continue; }
			if (Rule.Source == EAdjacencySource::SpecificLandmark && !XWLandmarks::Find(Rule.Landmark))
			{
				OutErrors.Add(T.Where(Row, TEXT("Landmark")) + TEXT(" is not a landmark Id in the landmark table")); continue;
			}
			Out[(int32)District].Add(Rule);
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("DistrictAdjacency"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

TArrayView<const FAdjacencyRule> GetRules(EDistrictType Type)
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("DistrictAdjacency"), Errors);
	}
	const TArray<TArray<FAdjacencyRule>>& Rules = Storage();
	const int32 Index = (int32)Type;
	if (!Rules.IsValidIndex(Index)) { return TArrayView<const FAdjacencyRule>(); }
	return Rules[Index];
}

int32 CountSource(EAdjacencySource Source, int32 DistrictTile,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictRegistry& Districts, FName Landmark)
{
	if (!Grid.IsValidIndex(DistrictTile))
	{
		return 0;
	}

	// ⏳ 还没有内容支撑的相邻源恒为 0 —— 规则写着但不生效
	if (!IsAdjacencySourceImplemented(Source))
	{
		return 0;
	}

	// ⚠️ 河流是**自己那一格临不临河**，不是数邻居。
	//    这是唯一一条不看邻居的规则，很容易被顺手写成"数邻接的河流格"。
	if (Source == EAdjacencySource::River)
	{
		return Map.GetTile(DistrictTile).IsAdjacentToRiver() ? 1 : 0;
	}

	// ⚠️ 只算第 1 环 —— 这是文明6 的规则
	TArray<int32> Ring;
	Grid.GetRing(DistrictTile, 1, Ring);

	int32 Count = 0;
	for (int32 Near : Ring)
	{
		const FTile& Tile = Map.GetTile(Near);

		// 断崖：和区域那一格高度层差两层以上的邻格不算（用户 2026-10-02 定）
		if (FMath::Abs((int32)Map.GetTerrace(Near).Tier - (int32)Map.GetTerrace(DistrictTile).Tier) >= 2)
		{
			continue;
		}

		switch (Source)
		{
		case EAdjacencySource::Mountain:
			if (Tile.Elevation == EElevationType::Mountains) { ++Count; }
			break;

		case EAdjacencySource::Woods:
			if (Tile.Feature == EFeatureType::Forest) { ++Count; }
			break;

		case EAdjacencySource::Rainforest:
			if (Tile.Feature == EFeatureType::Rainforest) { ++Count; }
			break;

		case EAdjacencySource::Reef:
			if (Tile.Feature == EFeatureType::Reef) { ++Count; }
			break;

		// 神的专属区域
		case EAdjacencySource::Water:
			if (Tile.Terrain == ETerrainType::Coast || Tile.Terrain == ETerrainType::Lake) { ++Count; }
			break;

		case EAdjacencySource::Marsh:
			if (Tile.Feature == EFeatureType::Marsh) { ++Count; }
			break;

		case EAdjacencySource::OpenPlains:
			if ((Tile.Terrain == ETerrainType::Plains || Tile.Terrain == ETerrainType::Tundra) && Tile.Elevation != EElevationType::Mountains
				&& !Tile.Improvement.IsValid() && !Districts.HasDistrictAt(Near)) { ++Count; }
			break;

		case EAdjacencySource::GeothermalFissure:
			if (Tile.Feature == EFeatureType::GeothermalFissure) { ++Count; }
			break;

		// 神迹按格算：一个多格神迹挨着几格算几个（用户 2026-10-02 定）
		case EAdjacencySource::NaturalWonder:
			if (Tile.Landmark.IsValid()) { ++Count; }
			break;

		case EAdjacencySource::SpecificLandmark:
			if (Tile.Landmark.IsValid())
			{
				if (const FLandmarkDef* Def = XWLandmarks::Find(Tile.Landmark); Def && Def->Id == Landmark) { ++Count; }
			}
			break;

		// ⭐ 矿山与采石场（2026-09-11 落地）—— 文明6：工业区每 2 座 +1 生产力。
		// ⚠️ 数的是**地块上建成的改良**，不是"这里能不能建矿" ——
		//    ⭐ 于是相邻加成会随改良一块块建起来而增长，
		//       ⚠️ 而改良被拆或被区域盖掉时也会跟着掉（脏标记订阅了 Improvement）。
		case EAdjacencySource::MineOrQuarry:
			if (Tile.GetWorkingImprovement().IsValid())   // 被破坏的不算（d4-c）
			{
				if (const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement))
				{
					if (XWImprovements::IsKind(Def, TEXT("Mine"))
						|| XWImprovements::IsKind(Def, TEXT("Quarry")))
					{
						++Count;
					}
				}
			}
			break;

		// 构筑神迹（第一版落地 L3a-3 接上：吟游者广场挨神迹 +2）：神迹那一格记在地图上
		case EAdjacencySource::Wonder:
			if (Map.HasConstructedWonder(Near)) { ++Count; }
			break;

		// 海洋资源（L2a-5a 接上：资源早就有了）：相邻的水格上有资源
		case EAdjacencySource::SeaResource:
			if (Tile.IsWater() && Tile.Resource.IsValid()) { ++Count; }
			break;

		case EAdjacencySource::AnyDistrict:
		case EAdjacencySource::CityCenterDistrict:
		case EAdjacencySource::HarborDistrict:
		case EAdjacencySource::WaterInfrastructureDistrict:
		case EAdjacencySource::GovernmentPlazaDistrict:
		case EAdjacencySource::ArenaDistrict:
		{
			const FDistrictHandle Handle = Districts.GetDistrictAt(Near);
			const FDistrict* Neighbour = Districts.Find(Handle);
			if (!Neighbour)
			{
				break;
			}

			switch (Source)
			{
			case EAdjacencySource::AnyDistrict:
				++Count;
				break;
			case EAdjacencySource::CityCenterDistrict:
				if (Neighbour->Type == EDistrictType::CityCenter) { ++Count; }
				break;
			case EAdjacencySource::GovernmentPlazaDistrict:
				if (Neighbour->Type == EDistrictType::GovernmentPlaza) { ++Count; }
				break;
			case EAdjacencySource::ArenaDistrict:
				if (Neighbour->Type == EDistrictType::Arena) { ++Count; }
				break;
			// ⚠️ 2026-09-26：港口、水渠 / 堤坝 / 运河这几种区域已删，
			//    HarborDistrict / WaterInfrastructureDistrict 暂时数不到任何东西。
			case EAdjacencySource::HarborDistrict:
			case EAdjacencySource::WaterInfrastructureDistrict:
				break;
			default:
				break;
			}
			break;
		}

		default:
			break;
		}
	}

	return Count;
}

FYields Compute(const FDistrict& District, const FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictRegistry& Districts, TArray<FAdjacencyBreakdownEntry>* OutBreakdown)
{
	FYields Result;
	if (OutBreakdown)
	{
		OutBreakdown->Reset();
	}

	// ⏳ 神迹轨暂时沿用同种区域的普通轨规则 ——
	//    神迹专属的相邻加成待设计（2026-08-31 用户定）。
	for (const FAdjacencyRule& Rule : GetRules(District.Type))
	{
		if (!Rule.Pathway.IsNone() && Rule.Pathway != District.Pathway) { continue; }   // 神的专属区域多出来的几行（神的专属区域）
		const int32 Count =
			CountSource(Rule.Source, District.TileIndex, Map, Grid, Districts, Rule.Landmark);
		if (Count <= 0)
		{
			continue;
		}

		// ⚠️ **向下取整**：3 个「每 2 个 +1」的源给 +1，不是 +1.5。
		//    文明6 就是这么算的，而浮点除法很容易在这里悄悄给出 1.5。
		const int32 Steps = Count / FMath::Max(1, Rule.PerCount);
		if (Steps <= 0)
		{
			continue;
		}

		const float Added = Rule.Amount * static_cast<float>(Steps);
		Result.Values[(int32)Rule.Yield] += Added;

		if (OutBreakdown)
		{
			FAdjacencyBreakdownEntry& Entry = OutBreakdown->AddDefaulted_GetRef();
			Entry.Source = Rule.Source;
			Entry.Yield = Rule.Yield;
			Entry.Count = Count;
			Entry.Amount = Added;
		}
	}

	return Result;
}

// ---------------------------------------------------------------------------
// 相邻加成（带缓存）
// ---------------------------------------------------------------------------

const FYields& Get(FDistrictRegistry& Districts, FDistrictHandle Handle,
	const FWorldMap& Map, const FHexGrid& Grid)
{
	static const FYields Empty;

	FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return Empty;
	}

	// ⭐ 只有脏了才重算。这是整个区域系统里唯一的热点 ——
	//    每回合每座城的每个区域都要读它，AI 还会放大几十倍。
	if (District->bAdjacencyDirty)
	{
		District->CachedAdjacency =
			Compute(*District, Map, Grid, Districts);
		District->bAdjacencyDirty = false;
	}

	return District->CachedAdjacency;
}

} // namespace XWAdjacency
