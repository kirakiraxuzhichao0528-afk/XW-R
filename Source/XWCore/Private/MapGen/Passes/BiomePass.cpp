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
			{ ETerrainType::Desert,    ETerrainType::Plains,    ETerrainType::Grassland, ETerrainType::Grassland }, // 温和（干旱 = 温带荒漠：戈壁、塔克拉玛干，离海远、山挡住水汽）
			{ ETerrainType::Desert,    ETerrainType::Plains,    ETerrainType::Grassland, ETerrainType::Grassland }, // 温暖
			{ ETerrainType::Desert,    ETerrainType::Desert,    ETerrainType::Plains,    ETerrainType::Grassland }, // 炎热
		};
		return Table[static_cast<int32>(Temp)][static_cast<int32>(Rain)];
	}

	/**
	 * 地貌的**机率表**：温度档 × 降水档 → 这一组格子里有多大比例长林子。
	 *
	 * 地貌与地形分开查：civilopedia 里草原是地形、森林是盖在上面的地貌，
	 *    所以地貌要**单独撒**，只占够湿格子的一部分。查同一列的话「湿润 → 草原」与「湿润 → 森林」是同一个条件，
	 *    平地草原会被林子盖满、平原上一棵森林都没有。
	 *
	 * 这些比例是**本作参数**，不是文明6 原值 —— civilopedia 不收地图脚本。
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
			{ { EF::None, 0 }, { EF::None, 0 },        { EF::None, 0 },          { EF::None, 0 }          }, // 炎热（雨林按定额另撒，见 RainforestLandShare）
		};
		return Table[static_cast<int32>(Temp)][static_cast<int32>(Rain)];
	}

	/**
	 * 沼泽占陆地的比例：在**全部平地草原**里按噪声成片挑，先于林子撒。
	 *
	 * 按陆地总量定额，保证冢花（只长在沼泽上）必然有、而且数量均衡；
	 *    只在「温和 · 多雨 · 平地」里按机率撒的话这一组本身就小，调到 80% 也只有十几格，冢花时有时无。
	 * 本作参数；文明6 的地图脚本 civilopedia 不收。
	 */
	constexpr float MarshLandShare = 0.05f;

	/**
	 * 雨林占陆地的比例：定额，让梦脂（只长雨林）每图数量均衡。
	 *
	 * 先在炎热带湿润 / 多雨里成片挑，不够再从温暖带湿润 / 多雨里补；按炎热带机率撒的话总量跟着每张图的炎热带大小走。
	 * 本作参数。取 8%：5% 时梦脂只到配额六成（雨林上抢位置的资源多）。
	 */
	constexpr float RainforestLandShare = 0.08f;

	/** 林子成片的尺度：横向一圈约 20 个斑块 */
	constexpr float FeatureNoiseFrequency = 20.0f;

	/**
	 * 从一组候选格里挑出 Chance 比例：按噪声值从小到大取前 N 个。
	 * 比例是准的（不受噪声分布形状影响），形状又是成片的（相邻格噪声相近）。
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

	/** 1. 标出哪些水域算海岸：紧邻陆地的水，以及深度还在大陆架范围内的水 */
	void MarkCoastWater(const FMapGenContext& Context, const FHexGrid& Grid, TArray<bool>& IsCoast)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexCount = Context.GetHexTileCount();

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
	}

	/** 每格离海（海岸、大洋，不算湖）几格：从全部水格一起向外广度优先 */
	void ComputeSeaDistance(const FMapGenContext& Context, const FHexGrid& Grid, TArray<int32>& SeaDistance)
	{
		const int32 HexCount = Context.GetHexTileCount();

		SeaDistance.Init(MAX_int32, HexCount);
		TArray<int32> Queue;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!Context.IsHexLand(Index)) { SeaDistance[Index] = 0; Queue.Add(Index); }
		}
		TArray<int32> Near;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Cur = Queue[Head];
			Grid.GetNeighbors(Cur, Near);
			for (int32 N : Near) { if (SeaDistance[N] == MAX_int32) { SeaDistance[N] = SeaDistance[Cur] + 1; Queue.Add(N); } }
		}
	}

	/**
	 * 2. 逐格定地形：水域定海岸 / 大洋 / 冰 / 礁石（按格序抽随机数），陆地查 Whittaker 表；
	 *    陆地记下温度 × 降水组（第 3 步撒地貌用；山脉与水域为 INDEX_NONE）
	 */
	void AssignBaseTerrain(FMapGenContext& Context, const FHexGrid& Grid, FRandomStream& Stream,
		const TArray<bool>& IsCoast, TArray<int32>& BandGroup)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexCount = Context.GetHexTileCount();

		BandGroup.Init(INDEX_NONE, HexCount);
		// 分档前的斑块抖动：离档的边界远的格子不受影响，靠近边界的按小块噪声落到两边，形成 3 ~ 6 格的过渡斑块（文明5 TerrainGenerator 的颗粒度）
		const uint32 JitterSeed = static_cast<uint32>(Params.Seed) * 0x27D4EB2Fu ^ 0xB10Bu;
		const float JitterFreq = FMath::Max(1.0f, static_cast<float>(Params.HexWidth) / FMath::Max(1.0f, Params.BandPatchTiles));
		// 大陆性：离海越远越干。风向与雨影只沿纬线走，内陆深处还会偏湿；按离海（海岸、大洋，不算湖）的格距给降水打折，
		// 到 ContinentalityRange 格打满 ContinentalityStrength（温带荒漠：戈壁、塔克拉玛干）
		TArray<int32> SeaDistance;
		ComputeSeaDistance(Context, Grid, SeaDistance);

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
			const float Jx = (static_cast<float>(Offset.Col) + ((Offset.Row & 1) ? 0.5f : 0.0f)) / FMath::Max(1, Params.HexWidth);
			const float Jy = static_cast<float>(Offset.Row) / FMath::Max(1, Params.HexHeight);
			const float TempJitter = Params.BandJitterTemp * XWNoise::SampleCylindrical(Jx, Jy, JitterSeed, JitterFreq, 2, 0.5f, 2.0f);
			const float RainJitter = Params.BandJitterRain * XWNoise::SampleCylindrical(Jx, Jy, JitterSeed ^ 0x9A55u, JitterFreq, 2, 0.5f, 2.0f);
			const ETempBand Temp = ClassifyTemperature(Context.HexTemperature[Index] + TempJitter, Params);
			const float Inland = FMath::Clamp(static_cast<float>(SeaDistance[Index] - 1) / FMath::Max(1.0f, Params.ContinentalityRange), 0.0f, 1.0f);
			Context.HexRainfall[Index] *= 1.0f - Params.ContinentalityStrength * Inland;
			const ERainBand Rain = ClassifyRainfall(Context.HexRainfall[Index] + RainJitter, Params);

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
	}

	/** 撒地貌用的两层噪声：林子、沼泽（只在有温度 × 降水组的陆地上算） */
	void ComputeFeatureNoise(const FMapGenContext& Context, const FHexGrid& Grid, const TArray<int32>& BandGroup,
		TArray<float>& ForestNoise, TArray<float>& MarshNoise)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexCount = Context.GetHexTileCount();

		const uint32 FeatureSeed = static_cast<uint32>(Params.Seed) * 0x9E3779B1u ^ 0xF0E57u;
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
	}

	/** 先撒沼泽：全部平地草原里取噪声最低的 MarshLandShare × 陆地格数 */
	void ScatterMarsh(FMapGenContext& Context, const TArray<int32>& BandGroup, const TArray<float>& MarshNoise)
	{
		const int32 HexCount = Context.GetHexTileCount();

		int32 LandCount = 0;
		TArray<int32> MarshCandidates;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (BandGroup[Index] == INDEX_NONE) { continue; }
			++LandCount;
			if (Context.HexTerrain[Index] == ETerrainType::Grassland
				&& Context.HexElevation[Index] == EElevationType::Flat)
			{
				MarshCandidates.Add(Index);
			}
		}
		const float Share = MarshCandidates.Num() > 0
			? FMath::Min(1.0f, LandCount * MarshLandShare / MarshCandidates.Num()) : 0.0f;
		PickByNoise(MarshCandidates, MarshNoise, Share, EFeatureType::Marsh, Context.HexFeature);
	}

	/** 再撒雨林：定额 RainforestLandShare × 陆地格数；炎热带优先，不够再从温暖带补 */
	void ScatterRainforest(FMapGenContext& Context, const TArray<int32>& BandGroup, const TArray<float>& ForestNoise)
	{
		const int32 HexCount = Context.GetHexTileCount();

		int32 LandCount = 0;
		TArray<int32> HotCandidates;
		TArray<int32> WarmCandidates;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (BandGroup[Index] == INDEX_NONE) { continue; }
			++LandCount;
			if (Context.HexFeature[Index] != EFeatureType::None) { continue; }   // 已是沼泽
			const ETerrainType Terrain = Context.HexTerrain[Index];
			if (Terrain != ETerrainType::Grassland && Terrain != ETerrainType::Plains) { continue; }
			const ETempBand Temp = static_cast<ETempBand>(BandGroup[Index] / 4);
			const ERainBand Rain = static_cast<ERainBand>(BandGroup[Index] % 4);
			if (Rain != ERainBand::Humid && Rain != ERainBand::Wet) { continue; }
			if (Temp == ETempBand::Hot) { HotCandidates.Add(Index); }
			else if (Temp == ETempBand::Warm) { WarmCandidates.Add(Index); }
		}
		const int32 Target = FMath::RoundToInt(LandCount * RainforestLandShare);
		const int32 FromHot = FMath::Min(Target, HotCandidates.Num());
		if (HotCandidates.Num() > 0)
		{
			PickByNoise(HotCandidates, ForestNoise, FromHot / static_cast<float>(HotCandidates.Num()),
				EFeatureType::Rainforest, Context.HexFeature);
		}
		const int32 FromWarm = FMath::Min(Target - FromHot, WarmCandidates.Num());
		if (FromWarm > 0)
		{
			PickByNoise(WarmCandidates, ForestNoise, FromWarm / static_cast<float>(WarmCandidates.Num()),
				EFeatureType::Rainforest, Context.HexFeature);
		}
	}

	/** 林子：同一温度 × 降水组里，按噪声取前 N% 长林子（已是沼泽、雨林的格不再长） */
	void ScatterForests(FMapGenContext& Context, const TArray<int32>& BandGroup, const TArray<float>& ForestNoise)
	{
		const int32 HexCount = Context.GetHexTileCount();

		TArray<int32> Group;
		for (int32 GroupId = 0; GroupId < 5 * 4; ++GroupId)
		{
			const ETempBand Temp = static_cast<ETempBand>(GroupId / 4);
			const ERainBand Rain = static_cast<ERainBand>(GroupId % 4);

			// 已经是沼泽的格不再长林子
			Group.Reset();
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (BandGroup[Index] == GroupId && Context.HexFeature[Index] == EFeatureType::None)
				{
					Group.Add(Index);
				}
			}

			const FFeatureChance Rule = LookupFeatureChance(Temp, Rain);
			PickByNoise(Group, ForestNoise, Rule.Chance, Rule.Feature, Context.HexFeature);
		}
	}

	/** 4. 绿洲：沙漠里稀有的水源点（按格序抽随机数） */
	void ScatterOases(FMapGenContext& Context, FRandomStream& Stream, const TArray<int32>& BandGroup)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexCount = Context.GetHexTileCount();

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
	MarkCoastWater(Context, Grid, IsCoast);

	// ---------------------------------------------------------------
	// 2. 逐格定地形（陆地记下温度 × 降水组，第 3 步撒地貌用；山脉与水域为 INDEX_NONE）
	// ---------------------------------------------------------------
	TArray<int32> BandGroup;
	AssignBaseTerrain(Context, Grid, Stream, IsCoast, BandGroup);

	// ---------------------------------------------------------------
	// 3. 撒地貌：同一温度 × 降水组里，按噪声取前 N% 长林子
	// ---------------------------------------------------------------
	TArray<float> ForestNoise;
	TArray<float> MarshNoise;
	ComputeFeatureNoise(Context, Grid, BandGroup, ForestNoise, MarshNoise);

	ScatterMarsh(Context, BandGroup, MarshNoise);
	ScatterRainforest(Context, BandGroup, ForestNoise);
	ScatterForests(Context, BandGroup, ForestNoise);

	// ---------------------------------------------------------------
	// 4. 绿洲：沙漠里稀有的水源点
	// ---------------------------------------------------------------
	ScatterOases(Context, Stream, BandGroup);
}
