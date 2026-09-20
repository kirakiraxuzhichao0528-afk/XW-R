// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/DistrictTypes.h"
#include "World/TileAppeal.h"

const TCHAR* GetDistrictTypeName(EDistrictType Type)
{
	switch (Type)
	{
	case EDistrictType::CityCenter:           return TEXT("城市中心");
	case EDistrictType::HolySite:             return TEXT("圣地");
	case EDistrictType::Campus:               return TEXT("学院");
	case EDistrictType::CommercialHub:        return TEXT("商业中心");
	case EDistrictType::Harbor:               return TEXT("港口");
	case EDistrictType::TheaterSquare:        return TEXT("剧院广场");
	case EDistrictType::IndustrialZone:       return TEXT("工业区");
	case EDistrictType::Encampment:           return TEXT("军营");
	case EDistrictType::EntertainmentComplex: return TEXT("娱乐中心");
	case EDistrictType::WaterPark:            return TEXT("水上乐园");
	case EDistrictType::Preserve:             return TEXT("自然保护区");
	case EDistrictType::DiplomaticQuarter:    return TEXT("外交区");
	case EDistrictType::DivineCloister:       return TEXT("神性回廊");
	case EDistrictType::Aqueduct:             return TEXT("水渠");
	case EDistrictType::Neighborhood:         return TEXT("邻里");
	case EDistrictType::Canal:                return TEXT("运河");
	case EDistrictType::Dam:                  return TEXT("堤坝");
	case EDistrictType::GovernmentPlaza:      return TEXT("政府广场");
	case EDistrictType::Aerodrome:            return TEXT("机场");
	case EDistrictType::Spaceport:            return TEXT("太空港");
	default:                                  return TEXT("未知区域");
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
	case EDistrictType::CityCenter:           return TEXT("CityCenter");
	case EDistrictType::HolySite:             return TEXT("HolySite");
	case EDistrictType::Campus:               return TEXT("Campus");
	case EDistrictType::CommercialHub:        return TEXT("CommercialHub");
	case EDistrictType::Harbor:               return TEXT("Harbor");
	case EDistrictType::TheaterSquare:        return TEXT("TheaterSquare");
	case EDistrictType::IndustrialZone:       return TEXT("IndustrialZone");
	case EDistrictType::Encampment:           return TEXT("Encampment");
	case EDistrictType::EntertainmentComplex: return TEXT("EntertainmentComplex");
	case EDistrictType::WaterPark:            return TEXT("WaterPark");
	case EDistrictType::Preserve:             return TEXT("Preserve");
	case EDistrictType::DiplomaticQuarter:    return TEXT("DiplomaticQuarter");
	case EDistrictType::DivineCloister:       return TEXT("DivineCloister");
	case EDistrictType::Aqueduct:             return TEXT("Aqueduct");
	case EDistrictType::Neighborhood:         return TEXT("Neighborhood");
	case EDistrictType::Canal:                return TEXT("Canal");
	case EDistrictType::Dam:                  return TEXT("Dam");
	case EDistrictType::GovernmentPlaza:      return TEXT("GovernmentPlaza");
	case EDistrictType::Aerodrome:            return TEXT("Aerodrome");
	case EDistrictType::Spaceport:            return TEXT("Spaceport");
	default:                                  return TEXT("Unknown");
	}
}

bool IsSpecialtyDistrict(EDistrictType Type)
{
	// 文明6 的「专业区域」才占人口名额。
	// 水渠 / 邻里 / 运河 / 堤坝 / 政府广场 / 机场 / 太空港都不占。
	switch (Type)
	{
	case EDistrictType::HolySite:
	case EDistrictType::Campus:
	case EDistrictType::CommercialHub:
	case EDistrictType::Harbor:
	case EDistrictType::TheaterSquare:
	case EDistrictType::IndustrialZone:
	case EDistrictType::Encampment:
	case EDistrictType::EntertainmentComplex:
	case EDistrictType::WaterPark:
	case EDistrictType::Preserve:
	case EDistrictType::DiplomaticQuarter:
	case EDistrictType::DivineCloister:
		return true;
	default:
		return false;
	}
}

const TCHAR* GetBuildTrackName(EBuildTrack Track)
{
	switch (Track)
	{
	case EBuildTrack::Normal:  return TEXT("普通轨");
	case EBuildTrack::Miracle: return TEXT("神迹轨");
	default:                   return TEXT("未知轨道");
	}
}

const TCHAR* GetPlacementResultName(EDistrictPlacementResult Result)
{
	switch (Result)
	{
	case EDistrictPlacementResult::Ok:                        return TEXT("可以建造");
	case EDistrictPlacementResult::InvalidCity:               return TEXT("城市无效");
	case EDistrictPlacementResult::InvalidTile:               return TEXT("地块无效");
	case EDistrictPlacementResult::TooFarFromCenter:          return TEXT("离城市中心太远");
	case EDistrictPlacementResult::NotOwnedByCity:            return TEXT("不是这座城的领土");
	case EDistrictPlacementResult::TileAlreadyHasDistrict:    return TEXT("这一格已经有区域了");
	case EDistrictPlacementResult::CityAlreadyHasThisDistrict:
		return TEXT("这座城已经有这种区域了");
	case EDistrictPlacementResult::TileIsCityCenter:          return TEXT("不能建在城市中心上");
	case EDistrictPlacementResult::TerrainNotAllowed:         return TEXT("地形不允许");
	case EDistrictPlacementResult::NeedsWater:                return TEXT("必须建在水上");
	case EDistrictPlacementResult::NeedsAdjacentLand:         return TEXT("必须邻接陆地");
	case EDistrictPlacementResult::NeedsWaterSource:          return TEXT("必须邻接河流/湖泊/绿洲/山脉");
	case EDistrictPlacementResult::NeedsOpenWater:            return TEXT("必须邻接海岸或湖泊");
	case EDistrictPlacementResult::NeedsAdjacentCityCenter:   return TEXT("必须邻接城市中心");
	case EDistrictPlacementResult::ForbiddenNextToCityCenter: return TEXT("不能紧挨城市中心");
	case EDistrictPlacementResult::NeedsFloodplains:          return TEXT("必须建在泛滥平原上");
	case EDistrictPlacementResult::NeedsFlatTerrain:          return TEXT("必须建在平地上");
	case EDistrictPlacementResult::AlreadyHasOnePerCivilization:
		return TEXT("每个文明只能有一个");
	case EDistrictPlacementResult::PopulationTooLow:          return TEXT("人口不足，区域名额已满");
	case EDistrictPlacementResult::TrackNotAllowed:           return TEXT("这种区域不能走这条轨道");
	default:                                                  return TEXT("未知原因");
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

		// --- ⭐ 水域区域：港口 / 水上乐园 ---
		//     ⚠️ 港口要贴着城市中心所在的那片陆地
		{
			FDistrictPlacementRule Rule;
			Rule.bRequiresWater = true;
			Rule.bRequiresAdjacentLand = true;
			Out.Add(EDistrictType::Harbor, Rule);
			Out.Add(EDistrictType::WaterPark, Rule);
		}

		// --- ⚠️ 不能邻接城市中心：军营 / 自然保护区 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bForbidsAdjacentToCityCenter = true;
			Out.Add(EDistrictType::Encampment, Rule);
			Out.Add(EDistrictType::Preserve, Rule);
		}

		// --- ⭐ 水渠：必须邻接城市中心，且靠水源 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bRequiresAdjacentToCityCenter = true;
			Rule.bRequiresWaterSource = true;
			Out.Add(EDistrictType::Aqueduct, Rule);
		}

		// --- ⭐ 运河（2026-09-11 按文明6 收紧）---
		//
		// 文明6 真规则：**平地**、一边挨着海岸或湖泊、
		// 另一边挨着城市中心或另一片水域；⚠️ 且**可以建多个**。
		//
		// ⚠️ 原先只写了「邻接城市中心 + 可以建多个」，⭐ 而它**没有任何解锁节点**，
		//    也就是**开局就能建** —— 这一条与改良设施踩过的坑是同一个：
		//    ⭐⭐「没有节点解锁它」在本作里等于「不需要解锁」，不是"锁着"。
		//    解锁已挂到蒸汽动力（见 ProgressContent）。
		//
		// ⏳ 没做的那一半：「另一边是城市中心**或另一片水域**」里的后半句，
		//    以及"通道只能直行或转 60 度、不许三岔"的几何规则。
		//    ⭐ 那要按方向配对地查对岸，等真有船的时候再说 ——
		//       现在没有海军单位，运河**在本作里不通任何东西**。
		{
			FDistrictPlacementRule Rule;
			Rule.bRequiresAdjacentToCityCenter = true;
			Rule.bRequiresOpenWater = true;
			Rule.bRequiresFlat = true;
			Rule.bOnePerCity = false;
			Out.Add(EDistrictType::Canal, Rule);
		}

		// --- ⭐⭐ 邻里：⚠️ **可以建多个** —— 它正是靠数量堆住房的 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bOnePerCity = false;
			Out.Add(EDistrictType::Neighborhood, Rule);
		}

		// --- ⭐ 堤坝：泛滥平原 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bRequiresFloodplains = true;
			Out.Add(EDistrictType::Dam, Rule);
		}

		// --- ⭐ 机场 / 太空港：平地 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bRequiresFlat = true;
			Out.Add(EDistrictType::Aerodrome, Rule);
			Out.Add(EDistrictType::Spaceport, Rule);
		}

		// --- ⭐ 政府广场：每文明限 1 个 ---
		{
			FDistrictPlacementRule Rule;
			Rule.bOnePerCivilization = true;
			Out.Add(EDistrictType::GovernmentPlaza, Rule);
		}

		// --- ⭐⭐⭐ 神性回廊：**只有神迹轨** ---
		//
		//   ⚠️⚠️ 「接受神恩本身就是神迹行为，没有普通版」——
		//      ⭐ 这一条曾经把整条神性经济静默关掉（M6.8 查出来的）：
		//      ⚠️ AI 去问「这格能不能建普通轨的神性回廊」永远得到否，
		//         ⭐⭐ **一座都建不出来，而且不报错**。
		{
			FDistrictPlacementRule Rule;
			Rule.bAllowsNormalTrack = false;
			Rule.bAllowsMiracleTrack = true;
			Out.Add(EDistrictType::DivineCloister, Rule);
		}

		return Out;
	}();

	static const FDistrictPlacementRule Default;
	const FDistrictPlacementRule* Found = Rules.Find(Type);
	return Found ? *Found : Default;
}

/** ⭐ 区域自带的基础产出（⏳ 占位数值） */
FYields GetBaseYields(EDistrictType Type, EBuildTrack Track)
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
	case EDistrictType::CommercialHub:        Result.Set(EYieldType::Gold, 1.0f); break;
	case EDistrictType::Harbor:               Result.Set(EYieldType::Gold, 1.0f); break;
	case EDistrictType::TheaterSquare:        Result.Set(EYieldType::Culture, 1.0f); break;
	case EDistrictType::IndustrialZone:       Result.Set(EYieldType::Production, 1.0f); break;
	case EDistrictType::Encampment:           Result.Set(EYieldType::Production, 1.0f); break;
	case EDistrictType::DivineCloister:
		// ⏳⏳ **2026-09-08 调参**（用户要求：先把神性产出提上去）。
		//
		//   ⚠️ 改之前 2.0/回合 —— ⭐ 全世界 3 座回廊 ≈ 6~12 神性/回合，
		//      而长跑末尾**国库只剩 65**：⭐⭐ 产多少花多少，攒不起来。
		//   ⚠️⚠️ 而天使之王一个人就要 100 神性。
		//
		//   🔗 M8.4 让 AI 会采集安抚物之后，这个数应当再回调 ——
		//      ⭐ 安抚物本来就是「承载神性」那一半的答案。
		// ⏳⏳ **2026-09-09 再调**（用户定：「神性不够就**加供给**，
		//    理性不够就给安抚物」）—— ⭐ 4.0 → 12.0。
		//
		//   ⚠️⚠️ 量出来的：⭐ `国库神性 = 5.0` **正好等于** `TreasuryReserve 5.0`，
		//      于是喂食循环每回合**当场 break** —— 供给见底。
		//      ⭐⭐ 供给 3 座 × 4.0 = 12/回合，消耗 2 人 × 6.0 = 12/回合：
		//      ⚠️ 收支刚好抵消，**永远攒不起来**。
		//
		//   ⭐ 这一次加供给**不冲**M8.4-6 的设计（「不带安抚物就当不上天使之王」）：
		//      ⚠️ 那一条守的是**理性容量**（安抚物给的），⭐⭐ 这一条给的是**神性**。
		//      ⚠️ 两条是**正交的两把闸**，不是同一把。
		Result.Set(EYieldType::Divinity, 40.0f);   // ⏳ 20.0 → 40.0（M8.8-5）
		Result.Set(EYieldType::Faith, 1.0f);
		break;
	default:
		// 娱乐中心/水上乐园给宜居度（→ 神性稳定度），水渠/邻里给住房，
		// 都不是七元产出，由各自的系统读取，不走这里。
		break;
	}

	// ⭐ 神迹轨：产出更强，但会外泄神性（系统 A，M3.5）。
	//    这里只体现"更强"那一半 —— 代价那一半由神性稳定度承担，
	//    刻意不在产出表里扣，因为**代价不是产出的减项，是另一套系统的输入**。
	if (Track == EBuildTrack::Miracle)
	{
		for (float& Value : Result.Values)
		{
			Value *= 1.5f;
		}
		// 神迹轨额外渗出一点神性 —— 走这条路的文明会不自觉地积累神性载量
		Result.Values[(int32)EYieldType::Divinity] += 1.0f;
	}

	return Result;
}

float GetCloisterBaseStorage()
{
	// ⚠️ 占位数值。回廊自带的那一份仓储 —— 不建仓库也能存一点。
	return 15.0f;
}

float GetDistrictHousing(EDistrictType Type, const FTile& Tile)
{
	switch (Type)
	{
	case EDistrictType::Neighborhood:
	{
		// ⭐ 文明6 真值（2026-09-11 查证）：住房**按地块魅力**给。
		//    ⚠️ 于是"把邻里摆在哪"是一个真决策 —— 摆在矿山旁边只值 2。
		switch (GetAppealBand(Tile.Appeal))
		{
		case EAppealBand::Breathtaking: return 6.0f;
		case EAppealBand::Charming:     return 5.0f;
		case EAppealBand::Average:      return 4.0f;
		case EAppealBand::Uninviting:   return 3.0f;
		default:                        return 2.0f;   // 恶心
		}
	}

	// ⏳ 水渠与水上乐园在文明6 里也给住房，本作还没接 —— 到 M3 正式梳理时补。
	default:
		return 0.0f;
	}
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
