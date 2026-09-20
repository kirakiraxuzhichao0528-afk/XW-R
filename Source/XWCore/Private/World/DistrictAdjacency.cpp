// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DistrictAdjacency.h"

#include "Entity/DistrictRegistry.h"
#include "Hex/HexGrid.h"
#include "World/ImprovementTypes.h"
#include "World/WorldMap.h"

const TCHAR* GetAdjacencySourceName(EAdjacencySource Source)
{
	switch (Source)
	{
	case EAdjacencySource::Mountain:                    return TEXT("山脉");
	case EAdjacencySource::Woods:                       return TEXT("森林");
	case EAdjacencySource::Rainforest:                  return TEXT("雨林");
	case EAdjacencySource::Reef:                        return TEXT("礁石");
	case EAdjacencySource::River:                       return TEXT("河流");
	case EAdjacencySource::AnyDistrict:                 return TEXT("区域");
	case EAdjacencySource::CityCenterDistrict:          return TEXT("城市中心");
	case EAdjacencySource::HarborDistrict:              return TEXT("港口");
	case EAdjacencySource::WaterInfrastructureDistrict: return TEXT("水渠/堤坝/运河");
	case EAdjacencySource::NaturalWonder:               return TEXT("自然奇观");
	case EAdjacencySource::GeothermalFissure:           return TEXT("地热裂缝");
	case EAdjacencySource::Wonder:                      return TEXT("奇观");
	case EAdjacencySource::SeaResource:                 return TEXT("海洋资源");
	case EAdjacencySource::MineOrQuarry:                return TEXT("矿场/采石场");
	default:                                            return TEXT("未知");
	}
}

bool IsAdjacencySourceImplemented(EAdjacencySource Source)
{
	switch (Source)
	{
	// ⏳ 这几种在当前地图里还不存在
	//
	// ⚠️ 2026-09-11 把**矿山/采石场**从这张表里挪走了 ——
	//    ⭐ 它当初列在这里的理由是"当前地图里还不存在"，
	//    ⚠️⚠️ 而那句话早就过期了：矿山与采石场一直在改良表里，
	//       只是长跑里几乎没建成过（改良链断着，2026-09-11 才修好）。
	//    ⭐ "没人建得出来"和"规则没实现"长得一模一样，这一条差点就这么留下去。
	case EAdjacencySource::NaturalWonder:
	case EAdjacencySource::GeothermalFissure:
	case EAdjacencySource::Wonder:
	case EAdjacencySource::SeaResource:
		return false;
	default:
		return true;
	}
}

namespace XWAdjacency
{

TArrayView<const FAdjacencyRule> GetRules(EDistrictType Type)
{
	// ⭐⭐ 全部照文明6 的真实相邻规则。
	//
	// ⚠️ 早先那张表（山脉给圣地 +1/每2座、神迹区域互相 +1……）是我自拟的，
	//    与文明6 出入很大，已作废。凡是文明6 已有的东西，先查真值再落地。
	static const TArray<TArray<FAdjacencyRule>> Rules = []()
	{
		TArray<TArray<FAdjacencyRule>> Out;
		Out.SetNum((int32)EDistrictType::Num);

		using ES = EAdjacencySource;
		using EY = EYieldType;

		// --- 学院 ---
		Out[(int32)EDistrictType::Campus] = {
			{ ES::Mountain,          EY::Science, 1.0f, 1 },
			{ ES::Rainforest,        EY::Science, 1.0f, 2 },
			{ ES::AnyDistrict,       EY::Science, 1.0f, 2 },
			{ ES::Reef,              EY::Science, 2.0f, 1 },
			{ ES::GeothermalFissure, EY::Science, 2.0f, 1 },   // ⏳
		};

		// --- 圣地 ---
		Out[(int32)EDistrictType::HolySite] = {
			{ ES::NaturalWonder, EY::Faith, 2.0f, 1 },          // ⏳
			{ ES::Mountain,      EY::Faith, 1.0f, 1 },
			{ ES::Woods,         EY::Faith, 1.0f, 2 },
			{ ES::AnyDistrict,   EY::Faith, 1.0f, 2 },
		};

		// --- 商业中心 ---
		// ⚠️ 河流在文明6 里是**相邻加成**，不是放置要求。
		//    早先我把它做成了「必须临河」的硬性条件，那是编的。
		Out[(int32)EDistrictType::CommercialHub] = {
			{ ES::River,         EY::Gold, 2.0f, 1 },
			{ ES::HarborDistrict,EY::Gold, 2.0f, 1 },
			{ ES::AnyDistrict,   EY::Gold, 1.0f, 2 },
		};

		// --- 港口 ---
		Out[(int32)EDistrictType::Harbor] = {
			{ ES::SeaResource,        EY::Gold, 1.0f, 1 },      // ⏳
			{ ES::CityCenterDistrict, EY::Gold, 2.0f, 1 },
			{ ES::AnyDistrict,        EY::Gold, 1.0f, 2 },
		};

		// --- 工业区 ---
		Out[(int32)EDistrictType::IndustrialZone] = {
			{ ES::MineOrQuarry,                EY::Production, 1.0f, 2 },
			{ ES::AnyDistrict,                 EY::Production, 1.0f, 2 },
			{ ES::WaterInfrastructureDistrict, EY::Production, 1.0f, 1 },
		};

		// --- 剧院广场 ---
		Out[(int32)EDistrictType::TheaterSquare] = {
			{ ES::Wonder,      EY::Culture, 1.0f, 1 },          // ⏳
			{ ES::AnyDistrict, EY::Culture, 1.0f, 2 },
		};

		// --- 军营 ---
		Out[(int32)EDistrictType::Encampment] = {
			{ ES::AnyDistrict, EY::Production, 1.0f, 2 },
		};

		// --- ⭐ 神性回廊：⏳ 相邻加成待设计（2026-08-31 用户定：先标占位） ---
		//
		//     待定的问题：
		//       · 神迹轨区域之间要不要互相加成？若要，会与「神迹越多越不稳」
		//         形成「堆得越强越危险」的张力
		//       · 相邻源该是什么？山脉？神性地标？其他神迹设施？
		//       · 加成要不要产出**神性**而不是常规产出？
		//
		//     在定下来之前这里留空 —— 空表比一张编出来的表诚实。

		// --- 娱乐中心 / 水上乐园 / 自然保护区 / 水渠 / 邻里 /
		//     运河 / 堤坝 / 政府广场 / 机场 / 太空港：文明6 里都没有相邻加成 ---

		return Out;
	}();

	const int32 Index = FMath::Clamp((int32)Type, 0, (int32)EDistrictType::Num - 1);
	return Rules[Index];
}

int32 CountSource(EAdjacencySource Source, int32 DistrictTile,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictRegistry& Districts)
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

		// ⭐ 矿山与采石场（2026-09-11 落地）—— 文明6：工业区每 2 座 +1 生产力。
		// ⚠️ 数的是**地块上建成的改良**，不是"这里能不能建矿" ——
		//    ⭐ 于是相邻加成会随改良一块块建起来而增长，
		//       ⚠️ 而改良被拆或被区域盖掉时也会跟着掉（脏标记订阅了 Improvement）。
		case EAdjacencySource::MineOrQuarry:
			if (Tile.Improvement.IsValid())
			{
				if (const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement))
				{
					if (Def->Id == FName(TEXT("Mine"))
						|| Def->Id == FName(TEXT("Quarry")))
					{
						++Count;
					}
				}
			}
			break;

		case EAdjacencySource::AnyDistrict:
		case EAdjacencySource::CityCenterDistrict:
		case EAdjacencySource::HarborDistrict:
		case EAdjacencySource::WaterInfrastructureDistrict:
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
			case EAdjacencySource::HarborDistrict:
				if (Neighbour->Type == EDistrictType::Harbor) { ++Count; }
				break;
			case EAdjacencySource::WaterInfrastructureDistrict:
				if (Neighbour->Type == EDistrictType::Aqueduct
					|| Neighbour->Type == EDistrictType::Dam
					|| Neighbour->Type == EDistrictType::Canal)
				{
					++Count;
				}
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
		const int32 Count =
			CountSource(Rule.Source, District.TileIndex, Map, Grid, Districts);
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

} // namespace XWAdjacency
