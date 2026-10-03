// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenParamTable.h"

#include "MapGen/MapGenContext.h"

// ⚠️ 命名空间沿用编辑器面板原来的 "XWMapGenDebug"，本地化键不变
#define LOCTEXT_NAMESPACE "XWMapGenDebug"

namespace
{
	void BuildGroups(TArray<FMapGenParamGroup>& ParamGroups)
	{
		ParamGroups.Reset();
	
		// 手写而非反射：要分组、要给每项合理范围、要用中文标签。
		//
		// ⭐ 2026-09-10 补全：此前只暴露 27 / 75 个参数，气候细项、生物群系阈值、
		//    起始点评分权重、神迹约束全都调不了。现在**全部可调**，
		//    靠折叠分组防止选项堆积 —— 常用的默认展开，细调的默认折叠。
		auto AddGroup = [&ParamGroups](const FText& Title, bool bExpanded) -> FMapGenParamGroup&
		{
			FMapGenParamGroup& Group = ParamGroups.AddDefaulted_GetRef();
			Group.Title = Title;
			Group.bExpandedByDefault = bExpanded;
			return Group;
		};
	
		auto AddFloat = [](FMapGenParamGroup& Group, const TCHAR* Key, const FText& Label,
			TFunction<float(const FMapGenParams&)> Get,
			TFunction<void(FMapGenParams&, float)> Set, float Min, float Max)
		{
			Group.Entries.Add({ Label, MoveTemp(Get), MoveTemp(Set), Min, Max, false, FName(Key) });
		};
	
		auto AddInt = [](FMapGenParamGroup& Group, const TCHAR* Key, const FText& Label,
			TFunction<float(const FMapGenParams&)> Get,
			TFunction<void(FMapGenParams&, float)> Set, float Min, float Max)
		{
			Group.Entries.Add({ Label, MoveTemp(Get), MoveTemp(Set), Min, Max, true, FName(Key) });
		};
	
	#define XW_FLOAT(GROUP, KEY, LABEL, FIELD, MIN, MAX) \
		AddFloat(GROUP, TEXT(KEY), LOCTEXT(KEY, LABEL), \
			[](const FMapGenParams& P) { return P.FIELD; }, \
			[](FMapGenParams& P, float V) { P.FIELD = V; }, MIN, MAX)
	
	#define XW_INT(GROUP, KEY, LABEL, FIELD, MIN, MAX) \
		AddInt(GROUP, TEXT(KEY), LOCTEXT(KEY, LABEL), \
			[](const FMapGenParams& P) { return (float)P.FIELD; }, \
			[](FMapGenParams& P, float V) { P.FIELD = (int32)V; }, MIN, MAX)
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupBasic", "基本"), true);
			XW_INT(G, "Seed", "随机种子", Seed, 0.0f, 100000.0f);
			// ⭐ 2026-09-15 上限 ×3（140→420 / 90→270）：用户反馈格子数太少。
			//    ⚠️ 420×270 = 113400 格，约为 168×108 的 6.3 倍，生成与实例化都会明显变慢。
			XW_INT(G, "HexWidth", "地图宽（格）", HexWidth, 20.0f, 420.0f);
			XW_INT(G, "HexHeight", "地图高（格）", HexHeight, 14.0f, 270.0f);
			XW_INT(G, "Resolution", "栅格倍率", ResolutionMultiplier, 1.0f, 6.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupLand", "海陆与板块"), true);
			XW_FLOAT(G, "LandRatio", "陆地占比", TargetLandRatio, 0.10f, 0.70f);
			XW_INT(G, "PlateCount", "板块数量", PlateCount, 3.0f, 40.0f);
			XW_FLOAT(G, "ContinentalRatio", "大陆板块占比", ContinentalPlateRatio, 0.1f, 0.9f);
			XW_FLOAT(G, "Uplift", "构造抬升", TectonicUplift, 0.0f, 0.6f);
			XW_INT(G, "PlateBlur", "板块边缘模糊半径", PlateBlurRadius, 0.0f, 25.0f);
		}
	
		{
			// ⏳ 板块细项：调「大陆成不成块、边界锐不锐」用
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupPlateFine", "板块 · 细调"), false);
			XW_FLOAT(G, "ContHeight", "大陆板块基础高度", ContinentalBaseHeight, 0.3f, 0.9f);
			XW_FLOAT(G, "OceanHeight", "海洋板块基础高度", OceanicBaseHeight, 0.05f, 0.6f);
			XW_FLOAT(G, "BoundaryFalloff", "边界影响衰减", BoundaryFalloff, 0.005f, 0.2f);
			XW_FLOAT(G, "BoundaryJitter", "边界抖动", BoundaryJitter, 0.0f, 0.3f);
			XW_INT(G, "PlateBlurPasses", "板块模糊遍数", PlateBlurPasses, 0.0f, 6.0f);
			XW_FLOAT(G, "PolarCap", "极冠比例", PolarCapRatio, 0.0f, 0.25f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupNoise", "地形细节"), true);
			XW_FLOAT(G, "NoiseFreq", "噪声频率", NoiseFrequency, 0.5f, 10.0f);
			XW_FLOAT(G, "NoiseAmp", "噪声幅度", NoiseAmplitude, 0.0f, 0.8f);
			XW_FLOAT(G, "Warp", "域扭曲强度", DomainWarpStrength, 0.0f, 0.4f);
			XW_FLOAT(G, "MountainRatio", "山脉占陆地", MountainLandRatio, 0.0f, 0.35f);
			XW_FLOAT(G, "HillRatio", "丘陵占陆地", HillLandRatio, 0.0f, 0.6f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupNoiseFine", "地形细节 · 细调"), false);
			XW_INT(G, "NoiseOctaves", "噪声倍频层数", NoiseOctaves, 1.0f, 12.0f);
			XW_FLOAT(G, "NoisePersist", "噪声衰减", NoisePersistence, 0.2f, 0.9f);
			XW_FLOAT(G, "NoiseLacun", "噪声频率倍增", NoiseLacunarity, 1.2f, 4.0f);
			XW_FLOAT(G, "WarpFreq", "域扭曲频率", DomainWarpFrequency, 0.2f, 8.0f);
			// ⚠️ 降采样偏最大值：调低了山脉会在落到 hex 时被平均掉
			XW_FLOAT(G, "DownsampleBias", "降采样偏最大值", HeightDownsampleMaxBias, 0.0f, 1.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupTempWind", "温度与风带"), true);
			XW_FLOAT(G, "LatExp", "纬度温度曲线", TemperatureLatitudeExponent, 0.5f, 3.0f);
			XW_FLOAT(G, "Lapse", "海拔递减率", AltitudeLapseRate, 0.0f, 1.0f);
			XW_FLOAT(G, "TradeLat", "信风带结束纬度", TradeWindLatitude, 0.1f, 0.6f);
			XW_FLOAT(G, "WesterlyLat", "西风带结束纬度", WesterlyLatitude, 0.4f, 0.9f);
		}
	
		{
			// ⭐ 风向决定雨影长在山的哪一侧，是沙漠位置的根因
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupWindFine", "风带 · 风力"), false);
			XW_FLOAT(G, "TradeStr", "低纬信风强度（吹向西）", TradeWindStrength, 0.0f, 2.0f);
			XW_FLOAT(G, "WesterlyStr", "中纬西风强度（吹向东）", WesterlyStrength, 0.0f, 2.0f);
			XW_FLOAT(G, "PolarStr", "高纬东风强度（吹向西）", PolarEasterlyStrength, 0.0f, 2.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupRain", "降水"), true);
			XW_FLOAT(G, "Orographic", "抬升降雨（雨影）", OrographicLiftFactor, 0.0f, 12.0f);
			XW_FLOAT(G, "Recycling", "陆地蒸腾回收", LandMoistureRecycling, 0.0f, 0.95f);
			XW_FLOAT(G, "Convective", "对流降雨", ConvectiveRainFactor, 0.0f, 0.3f);
			XW_FLOAT(G, "RainCurve", "降水曲线校正", RainfallCurveExponent, 0.2f, 1.5f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupRainFine", "降水 · 细调"), false);
			XW_FLOAT(G, "Evaporation", "水面蒸发率", EvaporationRate, 0.0f, 0.4f);
			XW_FLOAT(G, "BaseRain", "陆地基础降雨", BaseRainRate, 0.0f, 0.15f);
			XW_FLOAT(G, "HumidCold", "冷空气持水上限", HumidityCapacityCold, 0.0f, 0.6f);
			XW_FLOAT(G, "HumidWarm", "暖空气持水上限", HumidityCapacityWarm, 0.2f, 2.0f);
			// ⚠️ 少于 2 圈会在地图起点留一条人为的干燥带
			XW_INT(G, "Laps", "湿度输送圈数", MoistureLaps, 1.0f, 5.0f);
			XW_FLOAT(G, "RainNorm", "降水归一化分位", RainfallNormalizePercentile, 0.5f, 1.0f);
		}
	
		{
			// ⚠️ 温度用固定阈值（[0,1] 有真实语义：赤道 1、极地 0）；
			//    降水已按陆地分位定标过，这里同样是固定阈值。两者都不是分位数本身。
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupBiome", "生物群系 · 分档阈值"), false);
			XW_FLOAT(G, "TempFrigid", "极寒上限", TempFrigidMax, 0.0f, 0.4f);
			XW_FLOAT(G, "TempCold", "寒冷上限", TempColdMax, 0.05f, 0.5f);
			XW_FLOAT(G, "TempTemperate", "温和上限", TempTemperateMax, 0.2f, 0.7f);
			XW_FLOAT(G, "TempWarm", "温暖上限（以上炎热）", TempWarmMax, 0.4f, 0.95f);
			XW_FLOAT(G, "RainArid", "干旱上限", RainAridMax, 0.0f, 0.5f);
			XW_FLOAT(G, "RainSemi", "半干上限", RainSemiAridMax, 0.1f, 0.7f);
			XW_FLOAT(G, "RainHumid", "湿润上限（以上多雨）", RainHumidMax, 0.3f, 0.95f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupCoast", "海岸与地貌"), false);
			XW_INT(G, "CoastDist", "海岸判定距离（格）", CoastDistance, 1.0f, 5.0f);
			XW_FLOAT(G, "Shelf", "大陆架深度比例", ShelfDepthRatio, 0.5f, 1.0f);
			XW_FLOAT(G, "Oasis", "绿洲概率", OasisChance, 0.0f, 0.15f);
			XW_FLOAT(G, "Reef", "礁石概率", ReefChance, 0.0f, 0.5f);
			XW_FLOAT(G, "IceLat", "结冰纬度", IceLatitude, 0.6f, 1.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupHydro", "水文"), true);
			XW_FLOAT(G, "RiverPercentile", "河流密度（分位）", RiverFlowPercentile, 0.60f, 0.99f);
			XW_FLOAT(G, "LakeDepth", "成湖阈值", LakeFillDepthThreshold, 0.0005f, 0.02f);
			XW_FLOAT(G, "Floodplain", "泛滥平原概率", FloodplainChance, 0.0f, 1.0f);
		}

		{
			// 2026-09-26：原「美术」页的起伏参数，决定人能走到哪，改成地图规则
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupTerrace", "高度层与坡"), true);
			XW_INT(G, "TerraceMaxTiers", "最高层数", TerraceMaxTiers, 1.0f, 20.0f);
			XW_FLOAT(G, "TerraceHeightExp", "高度曲线（<1 更饱满）", TerraceHeightExponent, 0.2f, 3.0f);
			XW_INT(G, "TerraceBlur", "分层前模糊半径（格）", TerraceBlurRadius, 0.0f, 4.0f);
			XW_INT(G, "TerraceSmooth", "分层后平滑轮数", TerraceSmoothPasses, 0.0f, 8.0f);
			XW_INT(G, "TerraceMaxStep", "相邻最多差几层（0 不限）", TerraceMaxStep, 0.0f, 7.0f);
			XW_FLOAT(G, "TerraceSlopeChance", "放坡比例（0~1）", TerraceSlopeChance, 0.0f, 1.0f);
			XW_INT(G, "TerraceSlopeSpacing", "不同层的坡至少隔几格", TerraceSlopeSpacing, 0.0f, 6.0f);
			XW_INT(G, "TerraceStranded", "孤台上限（格）", TerraceStrandedMaxSize, 0.0f, 100.0f);
		}
	
		{
			// ⚠️ 命名说明：代码里的 Strategic 是文明6 沿用的英文名，
			//    在本作里语义**已经不同**。⭐ 安抚物已于 2026-09-21 改名 `Appeasement`，
			//    Strategic 是**神性载体材料**（装备与高阶献祭）。没有「奇珍」这个概念。
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupResource", "资源"), true);
			XW_FLOAT(G, "BonusDensity", "奖励资源密度", BonusResourceDensity, 0.0f, 0.4f);
			XW_FLOAT(G, "LuxuryDensity", "奇珍点位密度", LuxuryResourceDensity, 0.0f, 0.4f);
			XW_FLOAT(G, "VesselDensity", "神性载体材料密度", StrategicResourceDensity, 0.0f, 0.3f);
			XW_INT(G, "ResSpacing", "同类资源最小间距", ResourceMinSpacing, 1.0f, 8.0f);
		}
	
		{
			// ⏳ 神迹内容设计未做，这几项目前只影响投放位置，不影响任何已实现的玩法
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupLandmark", "神迹（内容待设计）"), false);
			XW_INT(G, "LandmarkCount", "神迹数量", LandmarkCount, 0.0f, 40.0f);
			XW_INT(G, "LandmarkDist", "神迹最小间距", LandmarkMinDistance, 1.0f, 25.0f);
			XW_INT(G, "LandmarkPerCont", "每大陆最少神迹", LandmarkMinPerContinent, 0.0f, 5.0f);
			XW_INT(G, "LandmarkContSize", "纳入约束的大陆最小格数", LandmarkContinentMinSize, 1.0f, 400.0f);
			XW_INT(G, "LandmarkAttempts", "投放重试上限", LandmarkPlacementAttempts, 10.0f, 2000.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupStart", "起始点"), true);
			// ⚠️ 「文明数量」CivilizationCount 不在表里：用户 2026-09-16 定「是测试用的」
			XW_INT(G, "StartDist", "起始点最小间距", StartMinDistance, 2.0f, 30.0f);
		}
	
		{
			// ⚠️ 候选分位是**上下都封口**的窄带，这是「纯公平分配」的实现方式。
			//    只设下限会让第一个文明拿全图最好的格、最后一个拿区间底部，实测差近两倍。
			// ⭐ 装不下时生成器会自动放宽（先放间距、再放开窄带），保证每个文明都有起始点。
			FMapGenParamGroup& G = AddGroup(LOCTEXT("GroupStartFine", "起始点 · 评分与选带"), false);
			XW_FLOAT(G, "StartLow", "候选分位下限", StartCandidateMinPercentile, 0.0f, 0.98f);
			XW_FLOAT(G, "StartHigh", "候选分位上限", StartCandidateMaxPercentile, 0.02f, 1.0f);
			XW_FLOAT(G, "WFood", "评分权重 · 食物", StartScoreFoodWeight, 0.0f, 5.0f);
			XW_FLOAT(G, "WProd", "评分权重 · 生产力", StartScoreProductionWeight, 0.0f, 5.0f);
			XW_FLOAT(G, "WRes", "评分权重 · 资源", StartScoreResourceWeight, 0.0f, 5.0f);
			XW_FLOAT(G, "WWater", "评分权重 · 淡水", StartScoreFreshWaterWeight, 0.0f, 8.0f);
			XW_FLOAT(G, "WSeparate", "走不出去的高地评分乘", StartScoreSeparatePieceFactor, 0.0f, 1.0f);
		}
	
	#undef XW_FLOAT
	#undef XW_INT
	}
}

const TArray<FMapGenParamGroup>& XWMapGenParams::GetGroups()
{
	static TArray<FMapGenParamGroup> Groups;
	if (Groups.Num() == 0)
	{
		BuildGroups(Groups);
	}
	return Groups;
}

int32 XWMapGenParams::CountEntries()
{
	int32 Count = 0;
	for (const FMapGenParamGroup& Group : GetGroups())
	{
		Count += Group.Entries.Num();
	}
	return Count;
}

FString XWMapGenParams::BuildStatsSummary(const FMapGenContext& Context, double GenerationMs)
{
	const int32 HexCount = Context.GetHexTileCount();

	int32 Land = 0, Hills = 0, Mountains = 0, RiverAdjacent = 0, Lakes = 0, Resources = 0;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.HexTerrain.IsValidIndex(Index)
			&& Context.HexTerrain[Index] == ETerrainType::Lake)
		{
			++Lakes;
		}
		if (Context.HexResource.IsValidIndex(Index)
			&& Context.HexResource[Index] != INDEX_NONE)
		{
			++Resources;
		}
		if (!Context.IsHexLand(Index))
		{
			continue;
		}
		++Land;
		if (Context.HexElevation[Index] == EElevationType::Hills)     { ++Hills; }
		if (Context.HexElevation[Index] == EElevationType::Mountains) { ++Mountains; }
		if (Context.HexRiverEdges.IsValidIndex(Index)
			&& Context.HexRiverEdges[Index] != 0)
		{
			++RiverAdjacent;
		}
	}

	const float LandPercent = HexCount > 0 ? 100.0f * Land / HexCount : 0.0f;
	auto OfLand = [Land](int32 Count)
	{
		return Land > 0 ? 100.0f * Count / Land : 0.0f;
	};

	return FString::Printf(
		TEXT("生成耗时 %.1f ms   |   共 %d 格，陆地 %d (%.1f%%)   丘陵 %.1f%%  山脉 %.1f%%\n")
		TEXT("临河陆地 %.1f%%   湖泊 %d 格   资源 %d 格\n")
		TEXT("大陆 %d 块   神迹 %d 处（重试 %d 次）   起始点 %d 个   语义标签 %d 条"),
		GenerationMs, HexCount, Land, LandPercent,
		OfLand(Hills), OfLand(Mountains), OfLand(RiverAdjacent), Lakes, Resources,
		Context.ContinentSizes.Num(), Context.LandmarkTiles.Num(),
		Context.LandmarkPlacementRetries, Context.StartPositions.Num(),
		Context.SemanticTags.Num());
}

FText XWMapGenDebug::GetViewDisplayName(EMapGenDebugView View)
{
	switch (View)
	{
	case EMapGenDebugView::Plates:            return LOCTEXT("ViewPlates", "板块");
	case EMapGenDebugView::BoundaryProximity: return LOCTEXT("ViewBoundary", "板块边界距离");
	case EMapGenDebugView::Convergence:       return LOCTEXT("ViewConvergence", "碰撞与张裂");
	case EMapGenDebugView::HeightRaw:         return LOCTEXT("ViewHeightRaw", "原始高度");
	case EMapGenDebugView::Terrain:           return LOCTEXT("ViewTerrain", "海陆高度");
	case EMapGenDebugView::Temperature:       return LOCTEXT("ViewTemperature", "气温");
	case EMapGenDebugView::Wind:              return LOCTEXT("ViewWind", "风向");
	case EMapGenDebugView::Rainfall:          return LOCTEXT("ViewRainfall", "降水");
	case EMapGenDebugView::HexTerrain:        return LOCTEXT("ViewHexTerrain", "六边形 · 起伏");
	case EMapGenDebugView::HexTemperature:    return LOCTEXT("ViewHexTemperature", "六边形 · 气温");
	case EMapGenDebugView::HexRainfall:       return LOCTEXT("ViewHexRainfall", "六边形 · 降水");
	case EMapGenDebugView::HexContinents:     return LOCTEXT("ViewHexContinents", "六边形 · 大陆");
	case EMapGenDebugView::HexBiome:          return LOCTEXT("ViewHexBiome", "六边形 · 生物群系");
	case EMapGenDebugView::HexFinal:          return LOCTEXT("ViewHexFinal", "最终地图");
	default:                                  return FText::FromString(GetViewName(View));
	}
}

#undef LOCTEXT_NAMESPACE
