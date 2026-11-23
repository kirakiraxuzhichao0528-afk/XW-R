// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenParamTable.h"

#include "MapGen/MapGenContext.h"
#include "Core/XWText.h"
#include "World/LandmarkTypes.h"
#include "World/ResourceTypes.h"

// 文字键前缀 "MapGenDebug." 沿用编辑器面板的命名空间名；改前缀要连文字表一起改

namespace
{
	FMapGenParamGroup& AddGroup(TArray<FMapGenParamGroup>& ParamGroups, const FText& Title, bool bExpanded)
	{
		FMapGenParamGroup& Group = ParamGroups.AddDefaulted_GetRef();
		Group.Title = Title;
		Group.bExpandedByDefault = bExpanded;
		return Group;
	}

	void AddFloat(FMapGenParamGroup& Group, const TCHAR* Key, const FText& Label,
		TFunction<float(const FMapGenParams&)> Get,
		TFunction<void(FMapGenParams&, float)> Set, float Min, float Max)
	{
		Group.Entries.Add({ Label, MoveTemp(Get), MoveTemp(Set), Min, Max, false, FName(Key) });
	}

	void AddInt(FMapGenParamGroup& Group, const TCHAR* Key, const FText& Label,
		TFunction<float(const FMapGenParams&)> Get,
		TFunction<void(FMapGenParams&, float)> Set, float Min, float Max)
	{
		Group.Entries.Add({ Label, MoveTemp(Get), MoveTemp(Set), Min, Max, true, FName(Key) });
	}

	#define XW_FLOAT(GROUP, KEY, FIELD, MIN, MAX) \
		AddFloat(GROUP, TEXT(KEY), XWText::Get(TEXT("MapGenDebug." KEY)), \
			[](const FMapGenParams& P) { return P.FIELD; }, \
			[](FMapGenParams& P, float V) { P.FIELD = V; }, MIN, MAX)

	#define XW_INT(GROUP, KEY, FIELD, MIN, MAX) \
		AddInt(GROUP, TEXT(KEY), XWText::Get(TEXT("MapGenDebug." KEY)), \
			[](const FMapGenParams& P) { return (float)P.FIELD; }, \
			[](FMapGenParams& P, float V) { P.FIELD = (int32)V; }, MIN, MAX)

	/** 地形各组：基本、陆地、板块细项、噪声、地形混合与山、噪声细项 */
	void BuildTerrainGroups(TArray<FMapGenParamGroup>& ParamGroups)
	{
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupBasic")), true);
			XW_INT(G, "Seed", Seed, 0.0f, 100000.0f);
			// 上限 420 × 270 = 113400 格，约为默认 80 × 52 的 27 倍，生成与实例化都会明显变慢
			XW_INT(G, "HexWidth", HexWidth, 20.0f, 420.0f);
			XW_INT(G, "HexHeight", HexHeight, 14.0f, 270.0f);
			XW_INT(G, "Resolution", ResolutionMultiplier, 1.0f, 6.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupLand")), true);
			XW_FLOAT(G, "LandRatio", TargetLandRatio, 0.10f, 0.70f);
			XW_INT(G, "PlateCount", PlateCount, 3.0f, 40.0f);
			XW_FLOAT(G, "ContinentalRatio", ContinentalPlateRatio, 0.1f, 0.9f);
			XW_FLOAT(G, "Uplift", TectonicUplift, 0.0f, 0.6f);
			XW_INT(G, "PlateBlur", PlateBlurRadius, 0.0f, 25.0f);
		}
	
		{
			// 板块细项：调「大陆成不成块、边界锐不锐」用
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupPlateFine")), false);
			XW_FLOAT(G, "ContHeight", ContinentalBaseHeight, 0.3f, 0.9f);
			XW_FLOAT(G, "OceanHeight", OceanicBaseHeight, 0.05f, 0.6f);
			XW_FLOAT(G, "BoundaryFalloff", BoundaryFalloff, 0.005f, 0.2f);
			XW_FLOAT(G, "BoundaryJitter", BoundaryJitter, 0.0f, 0.3f);
			XW_INT(G, "PlateBlurPasses", PlateBlurPasses, 0.0f, 6.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupNoise")), true);
			XW_FLOAT(G, "NoiseFreq", NoiseFrequency, 0.5f, 10.0f);
			XW_FLOAT(G, "NoiseAmp", NoiseAmplitude, 0.0f, 0.8f);
			XW_FLOAT(G, "Warp", DomainWarpStrength, 0.0f, 0.4f);
			XW_FLOAT(G, "MountainRatio", MountainLandRatio, 0.0f, 0.35f);
			XW_FLOAT(G, "HillRatio", HillLandRatio, 0.0f, 0.6f);
		}

		{
			// 地形混合与山
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupRelief")), true);
			XW_FLOAT(G, "TempNoiseAmp", TempNoiseAmp, 0.0f, 0.4f);
			XW_FLOAT(G, "TempNoiseFreq", TempNoiseFreq, 0.5f, 16.0f);
			XW_FLOAT(G, "TempDetailAmp", TempDetailAmp, 0.0f, 0.2f);
			XW_FLOAT(G, "TempDetailFreq", TempDetailFreq, 2.0f, 40.0f);
			XW_FLOAT(G, "RainNoiseAmp", RainNoiseAmp, 0.0f, 0.8f);
			XW_FLOAT(G, "RainNoiseFreq", RainNoiseFreq, 0.5f, 24.0f);
			XW_FLOAT(G, "BandJitterTemp", BandJitterTemp, 0.0f, 0.2f);
			XW_FLOAT(G, "BandJitterRain", BandJitterRain, 0.0f, 0.2f);
			XW_FLOAT(G, "BandPatchTiles", BandPatchTiles, 1.0f, 20.0f);
			XW_FLOAT(G, "ContinentalityStrength", ContinentalityStrength, 0.0f, 0.9f);
			XW_FLOAT(G, "ContinentalityRange", ContinentalityRange, 1.0f, 40.0f);
			XW_FLOAT(G, "HillHeightWeight", HillHeightWeight, 0.0f, 1.0f);
			XW_FLOAT(G, "HillReliefWeight", HillReliefWeight, 0.0f, 1.0f);
			XW_FLOAT(G, "HillNoiseWeight", HillNoiseWeight, 0.0f, 1.0f);
			XW_FLOAT(G, "MountainRidgeShare", MountainRidgeShare, 0.0f, 1.0f);
			XW_FLOAT(G, "MountainLoneShare", MountainLoneShare, 0.0f, 0.5f);
			XW_INT(G, "LonePeakSpacing", LonePeakSpacing, 2.0f, 20.0f);
			XW_INT(G, "MountainBlobNeighbors", MountainBlobNeighbors, 3.0f, 7.0f);
			XW_FLOAT(G, "BasinLandShare", BasinLandShare, 0.0f, 0.6f);
			XW_FLOAT(G, "BasinFreq", BasinFreq, 0.5f, 10.0f);
			XW_FLOAT(G, "BasinHillFactor", BasinHillFactor, 0.0f, 1.0f);
			XW_FLOAT(G, "MesaPerLand", MesaPerLand, 0.0f, 0.05f);
			XW_INT(G, "MesaSpacing", MesaSpacing, 2.0f, 30.0f);
			XW_INT(G, "MesaMaxTiles", MesaMaxTiles, 1.0f, 19.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupNoiseFine")), false);
			XW_INT(G, "NoiseOctaves", NoiseOctaves, 1.0f, 12.0f);
			XW_FLOAT(G, "NoisePersist", NoisePersistence, 0.2f, 0.9f);
			XW_FLOAT(G, "NoiseLacun", NoiseLacunarity, 1.2f, 4.0f);
			XW_FLOAT(G, "WarpFreq", DomainWarpFrequency, 0.2f, 8.0f);
			// 降采样偏最大值：调低了山脉会在落到 hex 时被平均掉
			XW_FLOAT(G, "DownsampleBias", HeightDownsampleMaxBias, 0.0f, 1.0f);
		}
	}

	/** 气候各组：温度与风、风细项、降水、降水细项、生物群系、海岸 */
	void BuildClimateGroups(TArray<FMapGenParamGroup>& ParamGroups)
	{
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupTempWind")), true);
			XW_FLOAT(G, "LatExp", TemperatureLatitudeExponent, 0.5f, 3.0f);
			XW_FLOAT(G, "Lapse", AltitudeLapseRate, 0.0f, 1.0f);
			XW_FLOAT(G, "TradeLat", TradeWindLatitude, 0.1f, 0.6f);
			XW_FLOAT(G, "WesterlyLat", WesterlyLatitude, 0.4f, 0.9f);
		}
	
		{
			// 风向决定雨影长在山的哪一侧，是沙漠位置的根因
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupWindFine")), false);
			XW_FLOAT(G, "TradeStr", TradeWindStrength, 0.0f, 2.0f);
			XW_FLOAT(G, "WesterlyStr", WesterlyStrength, 0.0f, 2.0f);
			XW_FLOAT(G, "PolarStr", PolarEasterlyStrength, 0.0f, 2.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupRain")), true);
			XW_FLOAT(G, "Orographic", OrographicLiftFactor, 0.0f, 12.0f);
			XW_FLOAT(G, "Recycling", LandMoistureRecycling, 0.0f, 0.95f);
			XW_FLOAT(G, "Convective", ConvectiveRainFactor, 0.0f, 0.3f);
			XW_FLOAT(G, "RainCurve", RainfallCurveExponent, 0.2f, 1.5f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupRainFine")), false);
			XW_FLOAT(G, "Evaporation", EvaporationRate, 0.0f, 0.4f);
			XW_FLOAT(G, "BaseRain", BaseRainRate, 0.0f, 0.15f);
			XW_FLOAT(G, "HumidCold", HumidityCapacityCold, 0.0f, 0.6f);
			XW_FLOAT(G, "HumidWarm", HumidityCapacityWarm, 0.2f, 2.0f);
			// 少于 2 圈会在地图起点留一条人为的干燥带
			XW_INT(G, "Laps", MoistureLaps, 1.0f, 5.0f);
			XW_FLOAT(G, "RainNorm", RainfallNormalizePercentile, 0.5f, 1.0f);
		}
	
		{
			// 温度用固定阈值（[0,1] 有真实语义：赤道 1、极地 0）；
			//    降水已按陆地分位定标过，这里同样是固定阈值。两者都不是分位数本身。
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupBiome")), false);
			XW_FLOAT(G, "TempFrigid", TempFrigidMax, 0.0f, 0.4f);
			XW_FLOAT(G, "TempCold", TempColdMax, 0.05f, 0.5f);
			XW_FLOAT(G, "TempTemperate", TempTemperateMax, 0.2f, 0.7f);
			XW_FLOAT(G, "TempWarm", TempWarmMax, 0.4f, 0.95f);
			XW_FLOAT(G, "RainArid", RainAridMax, 0.0f, 0.5f);
			XW_FLOAT(G, "RainSemi", RainSemiAridMax, 0.1f, 0.7f);
			XW_FLOAT(G, "RainHumid", RainHumidMax, 0.3f, 0.95f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupCoast")), false);
			XW_FLOAT(G, "Shelf", ShelfDepthRatio, 0.5f, 1.0f);
			XW_FLOAT(G, "Oasis", OasisChance, 0.0f, 0.15f);
			XW_FLOAT(G, "Reef", ReefChance, 0.0f, 0.5f);
			XW_FLOAT(G, "IceLat", IceLatitude, 0.6f, 1.0f);
		}
	}

	/** 内容各组：水文、高度层、资源、神迹、起始点、起始点细项 */
	void BuildContentGroups(TArray<FMapGenParamGroup>& ParamGroups)
	{
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupHydro")), true);
			XW_FLOAT(G, "RiverPercentile", RiverFlowPercentile, 0.60f, 0.99f);
			XW_FLOAT(G, "LakeDepth", LakeFillDepthThreshold, 0.0005f, 0.02f);
			XW_FLOAT(G, "Floodplain", FloodplainChance, 0.0f, 1.0f);
		}

		{
			// 起伏参数决定人能走到哪，是地图规则
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupTerrace")), true);
			XW_INT(G, "TerraceMaxTiers", TerraceMaxTiers, 1.0f, 20.0f);
			XW_FLOAT(G, "TerraceHeightExp", TerraceHeightExponent, 0.2f, 3.0f);
			XW_INT(G, "TerraceBlur", TerraceBlurRadius, 0.0f, 4.0f);
			XW_INT(G, "TerraceSmooth", TerraceSmoothPasses, 0.0f, 8.0f);
			XW_INT(G, "TerraceMaxStep", TerraceMaxStep, 0.0f, 7.0f);
			XW_FLOAT(G, "TerraceSlopeChance", TerraceSlopeChance, 0.0f, 1.0f);
			XW_INT(G, "TerraceSlopeSpacing", TerraceSlopeSpacing, 0.0f, 6.0f);
			XW_INT(G, "TerraceStranded", TerraceStrandedMaxSize, 0.0f, 100.0f);
			XW_INT(G, "TerraceRiverValley", TerraceRiverValley, 0.0f, 1.0f);
			XW_INT(G, "TreeRootRadius", TreeRootRadius, 0.0f, 2.0f);
			XW_INT(G, "TreeRootLift", TreeRootLift, 2.0f, 4.0f);
			XW_INT(G, "TreeRootSearch", TreeRootSearchRadius, 0.0f, 12.0f);
			XW_INT(G, "ArenaBandRows", ArenaBandRows, 0.0f, 24.0f);
			XW_INT(G, "ArenaRadius", ArenaRadius, 2.0f, 4.0f);
			XW_INT(G, "ArenaGap", ArenaGap, 4.0f, 12.0f);
		}
	
		{
			// 命名说明：代码里的 Strategic 是文明6 沿用的英文名，
			//    在本作里语义**已经不同**。安抚物叫 `Appeasement`，
			//    Strategic 是**神性载体材料**（装备与高阶献祭）。没有「奇珍」这个概念。
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupResource")), true);
			XW_FLOAT(G, "BonusDensity", BonusResourceDensity, 0.0f, 0.4f);
			XW_FLOAT(G, "LuxuryDensity", LuxuryResourceDensity, 0.0f, 0.4f);
			XW_FLOAT(G, "VesselDensity", StrategicResourceDensity, 0.0f, 0.3f);
			XW_INT(G, "ResSpacing", ResourceMinSpacing, 1.0f, 8.0f);
		}
	
		{
			// 神迹内容设计未做，这几项目前只影响投放位置，不影响任何已实现的玩法
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupLandmark")), false);
			XW_INT(G, "LandmarkDist", LandmarkMinDistance, 1.0f, 25.0f);
			XW_INT(G, "LandmarkLandPerWonder", LandmarkLandPerWonder, 1.0f, 200.0f);
			XW_INT(G, "GuaranteeLuxuryMin", GuaranteeLuxuryMin, 0.0f, 10.0f);
			XW_INT(G, "GuaranteeStrategicMin", GuaranteeStrategicMin, 0.0f, 10.0f);
			XW_INT(G, "GuaranteeBonusMin", GuaranteeBonusMin, 0.0f, 10.0f);
			XW_INT(G, "LandmarkContSize", LandmarkContinentMinSize, 1.0f, 400.0f);
			XW_INT(G, "LandmarkAttempts", LandmarkPlacementAttempts, 10.0f, 2000.0f);
		}
	
		{
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupStart")), true);
			// 「文明数量」CivilizationCount 不在表里：它是测试用的
			XW_INT(G, "StartDist", StartMinDistance, 2.0f, 30.0f);
		}
	
		{
			// 候选分位是**上下都封口**的窄带，这是「纯公平分配」的实现方式。
			//    只设下限会让第一个文明拿全图最好的格、最后一个拿区间底部，实测差近两倍。
			// 装不下时生成器会自动放宽（先放间距、再放开窄带），保证每个文明都有起始点。
			FMapGenParamGroup& G = AddGroup(ParamGroups, XWText::Get(TEXT("MapGenDebug.GroupStartFine")), false);
			XW_FLOAT(G, "StartLow", StartCandidateMinPercentile, 0.0f, 0.98f);
			XW_FLOAT(G, "StartHigh", StartCandidateMaxPercentile, 0.02f, 1.0f);
			XW_FLOAT(G, "WFood", StartScoreFoodWeight, 0.0f, 5.0f);
			XW_FLOAT(G, "WProd", StartScoreProductionWeight, 0.0f, 5.0f);
			XW_FLOAT(G, "WRes", StartScoreResourceWeight, 0.0f, 5.0f);
			XW_FLOAT(G, "WWater", StartScoreFreshWaterWeight, 0.0f, 8.0f);
			XW_FLOAT(G, "WSeparate", StartScoreSeparatePieceFactor, 0.0f, 1.0f);
		}
	}

	#undef XW_FLOAT
	#undef XW_INT

	void BuildGroups(TArray<FMapGenParamGroup>& ParamGroups)
	{
		ParamGroups.Reset();

		// 手写而非反射：要分组、要给每项合理范围、要用中文标签。
		// 靠折叠分组防止选项堆积 —— 常用的默认展开，细调的默认折叠。
		BuildTerrainGroups(ParamGroups);
		BuildClimateGroups(ParamGroups);
		BuildContentGroups(ParamGroups);
	}
}

const TArray<FMapGenParamGroup>& XWMapGenParams::GetGroups()
{
	static TArray<FMapGenParamGroup> Groups;
	static uint32 BuiltRevision = 0;
	// 标签是文字表里的字：重读表或切语言后重建
	if (Groups.Num() == 0 || BuiltRevision != XWText::GetRevision())
	{
		Groups.Reset();
		BuildGroups(Groups);
		BuiltRevision = XWText::GetRevision();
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

	// 内容兜底：神迹放了几座 / 该放几座（小图按陆地少放），资源有几种不够下限
	const FMapGenParams& Params = Context.GetParams();
	const int32 WonderTarget = FMath::Min(XWLandmarks::CountPlaceable(), FMath::Max(1, Land / FMath::Max(1, Params.LandmarkLandPerWonder)));
	const TArray<FResourceDefinition>& Defs = XWPlaceholderResources::Get();
	TArray<int32> Have;
	Have.Init(0, Defs.Num());
	for (int32 Index = 0; Index < HexCount; ++Index) { if (Context.HexResource.IsValidIndex(Index) && Defs.IsValidIndex(Context.HexResource[Index])) { ++Have[Context.HexResource[Index]]; } }
	int32 Short = 0;
	for (int32 D = 0; D < Defs.Num(); ++D)
	{
		const int32 Min = Defs[D].Class == EResourceClass::Luxury ? Params.GuaranteeLuxuryMin : Defs[D].Class == EResourceClass::Strategic ? Params.GuaranteeStrategicMin : Defs[D].Class == EResourceClass::Bonus ? Params.GuaranteeBonusMin : 0;
		Short += Have[D] < Min ? 1 : 0;
	}
	const FString Guarantee = XWText::Fmt(TEXT("WorldGen.StatsGuarantee"), TEXT("Wonders"), XWText::Int(Context.LandmarkTiles.Num()), TEXT("WonderTarget"), XWText::Int(WonderTarget),
		TEXT("Carved"), XWText::Int(Context.LandmarkCarved), TEXT("Short"), XWText::Int(Short), TEXT("TopUps"), XWText::Int(Context.ResourceTopUps));

	return XWText::Fmt(TEXT("WorldGen.Stats"),
		TEXT("Ms"), XWText::Num(GenerationMs, 1), TEXT("Tiles"), XWText::Int(HexCount), TEXT("Land"), XWText::Int(Land), TEXT("LandPct"), XWText::Num(LandPercent, 1),
		TEXT("Hills"), XWText::Num(OfLand(Hills), 1), TEXT("Mountains"), XWText::Num(OfLand(Mountains), 1), TEXT("River"), XWText::Num(OfLand(RiverAdjacent), 1),
		TEXT("Lakes"), XWText::Int(Lakes), TEXT("Resources"), XWText::Int(Resources),
		TEXT("Continents"), XWText::Int(Context.ContinentSizes.Num()), TEXT("Landmarks"), XWText::Int(Context.LandmarkTiles.Num()),
		TEXT("Retries"), XWText::Int(Context.LandmarkPlacementRetries), TEXT("Starts"), XWText::Int(Context.StartPositions.Num()),
		TEXT("Tags"), XWText::Int(Context.SemanticTags.Num())) + TEXT("\n") + Guarantee;
}

FText XWMapGenDebug::GetViewDisplayName(EMapGenDebugView View)
{
	switch (View)
	{
	case EMapGenDebugView::Plates:            return XWText::Get(TEXT("MapGenDebug.ViewPlates"));
	case EMapGenDebugView::BoundaryProximity: return XWText::Get(TEXT("MapGenDebug.ViewBoundary"));
	case EMapGenDebugView::Convergence:       return XWText::Get(TEXT("MapGenDebug.ViewConvergence"));
	case EMapGenDebugView::HeightRaw:         return XWText::Get(TEXT("MapGenDebug.ViewHeightRaw"));
	case EMapGenDebugView::Terrain:           return XWText::Get(TEXT("MapGenDebug.ViewTerrain"));
	case EMapGenDebugView::Temperature:       return XWText::Get(TEXT("MapGenDebug.ViewTemperature"));
	case EMapGenDebugView::Wind:              return XWText::Get(TEXT("MapGenDebug.ViewWind"));
	case EMapGenDebugView::Rainfall:          return XWText::Get(TEXT("MapGenDebug.ViewRainfall"));
	case EMapGenDebugView::HexTerrain:        return XWText::Get(TEXT("MapGenDebug.ViewHexTerrain"));
	case EMapGenDebugView::HexTemperature:    return XWText::Get(TEXT("MapGenDebug.ViewHexTemperature"));
	case EMapGenDebugView::HexRainfall:       return XWText::Get(TEXT("MapGenDebug.ViewHexRainfall"));
	case EMapGenDebugView::HexContinents:     return XWText::Get(TEXT("MapGenDebug.ViewHexContinents"));
	case EMapGenDebugView::HexBiome:          return XWText::Get(TEXT("MapGenDebug.ViewHexBiome"));
	case EMapGenDebugView::HexFinal:          return XWText::Get(TEXT("MapGenDebug.ViewHexFinal"));
	default:                                  return FText::FromString(GetViewName(View));
	}
}

