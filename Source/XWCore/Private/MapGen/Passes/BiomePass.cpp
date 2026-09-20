// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/BiomePass.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"

namespace
{
	/** 温度档位，从冷到热 */
	enum class ETempBand : uint8 { Frigid = 0, Cold, Temperate, Warm, Hot };

	/** 降水档位，从干到湿 */
	enum class ERainBand : uint8 { Arid = 0, SemiArid, Humid, Wet };

	ETempBand ClassifyTemperature(float Temperature, const FMapGenParams& Params)
	{
		if (Temperature < Params.TempFrigidMax)    { return ETempBand::Frigid; }
		if (Temperature < Params.TempColdMax)      { return ETempBand::Cold; }
		if (Temperature < Params.TempTemperateMax) { return ETempBand::Temperate; }
		if (Temperature < Params.TempWarmMax)      { return ETempBand::Warm; }
		return ETempBand::Hot;
	}

	ERainBand ClassifyRainfall(float Rainfall, const FMapGenParams& Params)
	{
		if (Rainfall < Params.RainAridMax)     { return ERainBand::Arid; }
		if (Rainfall < Params.RainSemiAridMax) { return ERainBand::SemiArid; }
		if (Rainfall < Params.RainHumidMax)    { return ERainBand::Humid; }
		return ERainBand::Wet;
	}

	/**
	 * Whittaker 查表：温度档 × 降水档 → 基础地形。
	 * 表的行是温度（冷→热），列是降水（干→湿）。
	 */
	ETerrainType LookupTerrain(ETempBand Temp, ERainBand Rain)
	{
		static const ETerrainType Table[5][4] =
		{
			// 干旱                  半干                   湿润                   多雨
			{ ETerrainType::Snow,      ETerrainType::Snow,      ETerrainType::Snow,      ETerrainType::Snow      }, // 极寒
			{ ETerrainType::Tundra,    ETerrainType::Tundra,    ETerrainType::Tundra,    ETerrainType::Tundra    }, // 寒冷
			{ ETerrainType::Plains,    ETerrainType::Plains,    ETerrainType::Grassland, ETerrainType::Grassland }, // 温和
			{ ETerrainType::Desert,    ETerrainType::Plains,    ETerrainType::Grassland, ETerrainType::Grassland }, // 温暖
			{ ETerrainType::Desert,    ETerrainType::Desert,    ETerrainType::Plains,    ETerrainType::Grassland }, // 炎热
		};
		return Table[static_cast<int32>(Temp)][static_cast<int32>(Rain)];
	}

	/** 同表的地貌部分 */
	EFeatureType LookupFeature(ETempBand Temp, ERainBand Rain)
	{
		static const EFeatureType Table[5][4] =
		{
			// 干旱                  半干                   湿润                    多雨
			{ EFeatureType::None,      EFeatureType::None,      EFeatureType::None,       EFeatureType::None       }, // 极寒
			{ EFeatureType::None,      EFeatureType::None,      EFeatureType::Forest,     EFeatureType::Forest     }, // 寒冷
			{ EFeatureType::None,      EFeatureType::None,      EFeatureType::Forest,     EFeatureType::Marsh      }, // 温和
			{ EFeatureType::None,      EFeatureType::None,      EFeatureType::Forest,     EFeatureType::Forest     }, // 温暖
			{ EFeatureType::None,      EFeatureType::None,      EFeatureType::Rainforest, EFeatureType::Rainforest }, // 炎热
		};
		return Table[static_cast<int32>(Temp)][static_cast<int32>(Rain)];
	}
}

void FBiomePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexHeight.Num() != HexCount)
	{
		return;
	}

	FRandomStream Stream = Context.MakeStream(GetPassIndex());
	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

	Context.HexTerrain.SetNumUninitialized(HexCount);
	Context.HexFeature.SetNumUninitialized(HexCount);

	// ---------------------------------------------------------------
	// 1. 先标出哪些水域算海岸
	// ---------------------------------------------------------------
	// 两个来源：紧邻陆地的水，以及虽然离岸但深度还在大陆架范围内的水。
	// 后者让海岸线外侧形成一圈自然的浅水带，而不是陆地一到就是深渊。
	// ---------------------------------------------------------------
	TArray<bool> IsCoast;
	IsCoast.Init(false, HexCount);

	const float ShelfDepth = Context.HexSeaLevel * Params.ShelfDepthRatio;
	TArray<int32> Neighbors;

	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.IsHexLand(Index))
		{
			continue;
		}

		// 大陆架深度
		if (Context.HexHeight[Index] >= ShelfDepth)
		{
			IsCoast[Index] = true;
			continue;
		}

		// 紧邻陆地
		Grid.GetNeighbors(Index, Neighbors);
		for (int32 NeighborIndex : Neighbors)
		{
			if (Context.IsHexLand(NeighborIndex))
			{
				IsCoast[Index] = true;
				break;
			}
		}
	}

	// ---------------------------------------------------------------
	// 2. 逐格定地形与地貌
	// ---------------------------------------------------------------
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		const FHexOffset Offset = Grid.ToOffset(Index);
		const float Latitude = FMath::Abs(
			(Params.HexHeight > 1
				? static_cast<float>(Offset.Row) / (Params.HexHeight - 1)
				: 0.0f) * 2.0f - 1.0f);

		// --- 水域 ---
		if (!Context.IsHexLand(Index))
		{
			Context.HexTerrain[Index] = IsCoast[Index] ? ETerrainType::Coast : ETerrainType::Ocean;

			if (Latitude >= Params.IceLatitude)
			{
				// 高纬水域结冰
				Context.HexFeature[Index] = EFeatureType::Ice;
			}
			else if (IsCoast[Index] && Stream.FRand() < Params.ReefChance)
			{
				Context.HexFeature[Index] = EFeatureType::Reef;
			}
			else
			{
				Context.HexFeature[Index] = EFeatureType::None;
			}
			continue;
		}

		// --- 陆地：查 Whittaker 表 ---
		const ETempBand Temp = ClassifyTemperature(Context.HexTemperature[Index], Params);
		const ERainBand Rain = ClassifyRainfall(Context.HexRainfall[Index], Params);

		Context.HexTerrain[Index] = LookupTerrain(Temp, Rain);

		// 山上不长森林雨林沼泽
		if (Context.HexElevation[Index] == EElevationType::Mountains)
		{
			Context.HexFeature[Index] = EFeatureType::None;
			continue;
		}

		EFeatureType Feature = LookupFeature(Temp, Rain);

		// 沼泽只长在平地上（丘陵上积不住水）
		if (Feature == EFeatureType::Marsh
			&& Context.HexElevation[Index] != EElevationType::Flat)
		{
			Feature = EFeatureType::Forest;
		}

		// 绿洲：沙漠里稀有的水源点
		if (Feature == EFeatureType::None
			&& Context.HexTerrain[Index] == ETerrainType::Desert
			&& Context.HexElevation[Index] == EElevationType::Flat
			&& Stream.FRand() < Params.OasisChance)
		{
			Feature = EFeatureType::Oasis;
		}

		Context.HexFeature[Index] = Feature;
	}
}
