// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/BiomePass.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenNoise.h"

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

	/**
	 * 地貌的**机率表**：温度档 × 降水档 → 这一组格子里有多大比例长林子。
	 *
	 * ⚠️ 2026-09-24 改（ER-1-1）：原先地貌与地形查同一列，
	 *    「湿润 → 草原」与「湿润 → 森林」是同一个条件，于是**平地草原 100% 被林子盖满**、
	 *    平原上一棵森林都没有。civilopedia：草原是地形、森林是盖在上面的地貌，
	 *    所以地貌要**单独撒**，只占够湿格子的一部分。
	 *
	 * ⚠️ 这些比例是**本作参数**，不是文明6 原值 —— civilopedia 不收地图脚本。
	 */
	struct FFeatureChance
	{
		EFeatureType Feature = EFeatureType::None;
		float Chance = 0.0f;
	};

	FFeatureChance LookupFeatureChance(ETempBand Temp, ERainBand Rain)
	{
		using EF = EFeatureType;
		static const FFeatureChance Table[5][4] =
		{
			// 干旱              半干                   湿润                      多雨
			{ { EF::None, 0 }, { EF::None, 0 },        { EF::None, 0 },          { EF::None, 0 }          }, // 极寒
			{ { EF::None, 0 }, { EF::Forest, 0.15f },  { EF::Forest, 0.45f },    { EF::Forest, 0.55f }    }, // 寒冷
			{ { EF::None, 0 }, { EF::Forest, 0.25f },  { EF::Forest, 0.55f },    { EF::Forest, 0.45f }    }, // 温和（多雨另撒沼泽）
			{ { EF::None, 0 }, { EF::Forest, 0.25f },  { EF::Forest, 0.55f },    { EF::Forest, 0.65f }    }, // 温暖
			{ { EF::None, 0 }, { EF::None, 0 },        { EF::Rainforest, 0.60f },{ EF::Rainforest, 0.70f }}, // 炎热
		};
		return Table[static_cast<int32>(Temp)][static_cast<int32>(Rain)];
	}

	/** 温和多雨的平地里，有多大比例是沼泽（先撒沼泽，剩下的再按上表撒森林） */
	//   ⚠️ 2026-09-24 用户定调高：25% 时每图只剩 5 格（原 19），冢花跟着变稀
	constexpr float MarshChanceTemperateWet = 0.80f;

	/** 林子成片的尺度：横向一圈约 20 个斑块 */
	constexpr float FeatureNoiseFrequency = 20.0f;

	/**
	 * 从一组候选格里挑出 Chance 比例：按噪声值从小到大取前 N 个。
	 * ⭐ 比例是准的（不受噪声分布形状影响），形状又是成片的（相邻格噪声相近）。
	 */
	void PickByNoise(TArray<int32>& Candidates, const TArray<float>& Noise, float Chance,
		EFeatureType Feature, TArray<EFeatureType>& OutFeature)
	{
		if (Candidates.Num() == 0 || Chance <= 0.0f) { return; }
		Candidates.Sort([&Noise](int32 A, int32 B)
		{
			return Noise[A] != Noise[B] ? Noise[A] < Noise[B] : A < B;   // ⚠️ 同值按下标，保证确定性
		});
		const int32 Count = FMath::RoundToInt(Candidates.Num() * Chance);
		for (int32 i = 0; i < Count; ++i)
		{
			OutFeature[Candidates[i]] = Feature;
		}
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
	// 2. 逐格定地形（陆地记下温度 × 降水组，第 3 步撒地貌用；山脉与水域为 INDEX_NONE）
	// ---------------------------------------------------------------
	TArray<int32> BandGroup;
	BandGroup.Init(INDEX_NONE, HexCount);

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

		// 地貌先空着，第 3 步统一撒
		Context.HexFeature[Index] = EFeatureType::None;
		BandGroup[Index] = static_cast<int32>(Temp) * 4 + static_cast<int32>(Rain);
	}

	// ---------------------------------------------------------------
	// 3. 撒地貌：同一温度 × 降水组里，按噪声取前 N% 长林子
	// ---------------------------------------------------------------
	const uint32 FeatureSeed = static_cast<uint32>(Params.Seed) * 0x9E3779B1u ^ 0xF0E57u;
	TArray<float> ForestNoise;
	TArray<float> MarshNoise;
	ForestNoise.Init(0.0f, HexCount);
	MarshNoise.Init(0.0f, HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (BandGroup[Index] == INDEX_NONE) { continue; }
		const FHexOffset Offset = Grid.ToOffset(Index);
		const float Nx = (Offset.Col + ((Offset.Row & 1) ? 0.5f : 0.0f)) / static_cast<float>(Params.HexWidth);
		const float Ny = Params.HexHeight > 1 ? Offset.Row / static_cast<float>(Params.HexHeight - 1) : 0.0f;
		ForestNoise[Index] = XWNoise::SampleCylindrical(Nx, Ny, FeatureSeed, FeatureNoiseFrequency, 2, 0.5f, 2.0f);
		MarshNoise[Index] = XWNoise::SampleCylindrical(Nx, Ny, FeatureSeed ^ 0x3A3A3Au, FeatureNoiseFrequency, 2, 0.5f, 2.0f);
	}

	TArray<int32> Group;
	TArray<int32> MarshGroup;
	for (int32 GroupId = 0; GroupId < 5 * 4; ++GroupId)
	{
		const ETempBand Temp = static_cast<ETempBand>(GroupId / 4);
		const ERainBand Rain = static_cast<ERainBand>(GroupId % 4);

		Group.Reset();
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (BandGroup[Index] == GroupId) { Group.Add(Index); }
		}

		// 温和多雨：先在平地里撒沼泽（沼泽只长在平地，丘陵上积不住水）
		if (Temp == ETempBand::Temperate && Rain == ERainBand::Wet)
		{
			MarshGroup.Reset();
			for (int32 Index : Group)
			{
				if (Context.HexElevation[Index] == EElevationType::Flat) { MarshGroup.Add(Index); }
			}
			PickByNoise(MarshGroup, MarshNoise, MarshChanceTemperateWet, EFeatureType::Marsh, Context.HexFeature);
			Group.RemoveAll([&Context](int32 Index) { return Context.HexFeature[Index] != EFeatureType::None; });
		}

		const FFeatureChance Rule = LookupFeatureChance(Temp, Rain);
		PickByNoise(Group, ForestNoise, Rule.Chance, Rule.Feature, Context.HexFeature);
	}

	// ---------------------------------------------------------------
	// 4. 绿洲：沙漠里稀有的水源点
	// ---------------------------------------------------------------
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (BandGroup[Index] != INDEX_NONE
			&& Context.HexFeature[Index] == EFeatureType::None
			&& Context.HexTerrain[Index] == ETerrainType::Desert
			&& Context.HexElevation[Index] == EElevationType::Flat
			&& Stream.FRand() < Params.OasisChance)
		{
			Context.HexFeature[Index] = EFeatureType::Oasis;
		}
	}
}
