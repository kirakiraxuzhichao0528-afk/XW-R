// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/ClimatePasses.h"

#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenNoise.h"
#include "Hex/HexGrid.h"

// ===========================================================================
// Pass 3 —— 温度
// ===========================================================================

void FTemperaturePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldWidth = Context.GetFieldWidth();
	const int32 FieldHeight = Context.GetFieldHeight();
	// 温度噪声：只看纬度时温度带是一条条横线，地形跟着成片；加一层大块、一层细的，带的边弯进弯出、互相穿插（Red Blob Games：多频叠加、独立种子）
	const uint32 TempSeed = static_cast<uint32>(Params.Seed) * 0x85EBCA6Bu ^ 0x7E3Au;

	for (int32 Y = 0; Y < FieldHeight; ++Y)
	{
		// 纬度基础温度：赤道 1.0 → 极地 0.0
		// 指数 >1 让中纬度保持温和、寒冷集中在两极（更像地球）
		const float Latitude = Context.LatitudeFactor(Y);
		const float LatitudeTemperature =
			1.0f - FMath::Pow(Latitude, Params.TemperatureLatitudeExponent);

		for (int32 X = 0; X < FieldWidth; ++X)
		{
			const int32 CellIndex = Y * FieldWidth + X;

			// 海拔递减：只对海平面以上的部分生效
			const float AltitudeAboveSea =
				FMath::Max(0.0f, Context.Height[CellIndex] - Context.SeaLevel);

			const float Nx = Context.NormalizedX(X), Ny = Context.NormalizedY(Y);
			const float Noise = Params.TempNoiseAmp * XWNoise::SampleCylindrical(Nx, Ny, TempSeed, Params.TempNoiseFreq, 2, 0.5f, 2.0f)
				+ Params.TempDetailAmp * XWNoise::SampleCylindrical(Nx, Ny, TempSeed ^ 0x51ED27u, Params.TempDetailFreq, 2, 0.5f, 2.0f);
			Context.Temperature[CellIndex] = FMath::Clamp(
				LatitudeTemperature - AltitudeAboveSea * Params.AltitudeLapseRate + Noise,
				0.0f, 1.0f);
		}
	}
}


// ===========================================================================
// Pass 4 —— 风带
// ===========================================================================

void FWindPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldWidth = Context.GetFieldWidth();
	const int32 FieldHeight = Context.GetFieldHeight();

	for (int32 Y = 0; Y < FieldHeight; ++Y)
	{
		const float Latitude = Context.LatitudeFactor(Y);

		// 地球的三环流圈。符号约定：正 = 吹向东，负 = 吹向西。
		float Wind;
		if (Latitude < Params.TradeWindLatitude)
		{
			// 低纬：信风，自东向西
			Wind = -Params.TradeWindStrength;
		}
		else if (Latitude < Params.WesterlyLatitude)
		{
			// 中纬：西风，自西向东
			Wind = Params.WesterlyStrength;
		}
		else
		{
			// 高纬：极地东风，自东向西
			Wind = -Params.PolarEasterlyStrength;
		}

		for (int32 X = 0; X < FieldWidth; ++X)
		{
			Context.WindZonal[Y * FieldWidth + X] = Wind;
		}
	}
}


// ===========================================================================
// Pass 5 —— 降水（湿度输送 + 雨影）
// ===========================================================================

namespace
{
	/** 一行空气沿风向绕地球 Laps 圈：一路蒸发、降雨，最后一圈的陆地降水写进 Context.Rainfall */
	void TransportMoistureAlongRow(FMapGenContext& Context, int32 Y, int32 Laps)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 FieldWidth = Context.GetFieldWidth();

		const float Wind = Context.WindZonal.At(0, Y);
		if (FMath::IsNearlyZero(Wind))
		{
			return;
		}

		// 风吹向东 → 空气沿 +X 前进；吹向西 → 沿 -X
		const int32 Step = (Wind > 0.0f) ? 1 : -1;
		const float WindStrength = FMath::Abs(Wind);

		float Humidity = 0.0f;
		float PreviousHeight = Context.Height.At(0, Y);

		// 绕地球 Laps 圈。前面的圈是"预热"——让湿度先稳定下来，
		// 否则起点处凭空出现的干燥空气会在地图上留下一条人为的干燥带。
		const int32 TotalSteps = FieldWidth * Laps;
		const int32 RecordFromStep = FieldWidth * (Laps - 1);

		for (int32 StepIndex = 0; StepIndex < TotalSteps; ++StepIndex)
		{
			const int32 X = ((StepIndex * Step) % FieldWidth + FieldWidth) % FieldWidth;
			const int32 CellIndex = Y * FieldWidth + X;

			const float CurrentHeight = Context.Height[CellIndex];
			const float CellTemperature = Context.Temperature[CellIndex];
			const bool bIsWater = CurrentHeight <= Context.SeaLevel;

			// 空气的最大持水量随温度变化：冷空气存不住水 → 极地是荒漠
			const float Capacity = FMath::Lerp(
				Params.HumidityCapacityCold, Params.HumidityCapacityWarm, CellTemperature);

			float Rain = 0.0f;

			if (bIsWater)
			{
				// ① 蒸发：暖水蒸发得多
				Humidity += Params.EvaporationRate * CellTemperature * WindStrength;
			}
			else
			{
				// ③ 地形抬升降雨 —— 雨影的成因
				// 空气爬坡时被迫大量降雨，翻过山脊后已经干透
				const float Climb = FMath::Max(0.0f, CurrentHeight - PreviousHeight);
				const float Orographic = Humidity * Params.OrographicLiftFactor * Climb;

				// ② 陆地上的基础降雨
				const float BaseRain = Humidity * Params.BaseRainRate;

				// ⑤ 对流降雨：赤道辐合带。按温度平方加权，仍受当地湿度限制，
				//    所以炎热潮湿的沿海成雨林，炎热干燥的内陆仍是沙漠。
				const float Convective =
					Humidity * Params.ConvectiveRainFactor * CellTemperature * CellTemperature;

				Rain = FMath::Min(Humidity, Orographic + BaseRain + Convective);
				Humidity -= Rain;

				// ⑥ 陆地蒸腾：一部分降雨回到大气，继续向内陆输送
				//    少了这一项，湿度只出不进，大陆内部必然干成沙漠。
				//    现实中亚马逊约一半的降雨是自己循环出来的。
				Humidity += Rain * Params.LandMoistureRecycling;
			}

			// ④ 空气变冷 → 持水量下降 → 多余的水凝结成雨
			if (Humidity > Capacity)
			{
				const float Condensed = Humidity - Capacity;
				Humidity = Capacity;
				if (!bIsWater)
				{
					Rain += Condensed;
				}
				// 水面上的凝结不计入输出，见下方说明
			}

			Humidity = FMath::Max(0.0f, Humidity);

			// ⚠️ 只记录陆地的降水。
			//
			// 物理仍然完整跑（水面的蒸发与凝结都参与湿度收支），但**不写进输出场**。
			// 原因：海洋降水没有任何消费者（生物群系只用陆地的），
			// 让它参与归一化会把陆地的动态范围整个压扁 ——
			// 海洋的雨量常常超过陆地的 95 分位数，结果整片海饱和成一个颜色，
			// 陆地反而挤在很窄的区间里，分类精度全丢。
			if (StepIndex >= RecordFromStep && !bIsWater)
			{
				Context.Rainfall[CellIndex] = Rain;
			}

			PreviousHeight = CurrentHeight;
		}
	}

	/** 降水归一化：以陆地上的高分位数为基准，再做曲线校正与局部干湿噪声 */
	void NormalizeLandRainfall(FMapGenContext& Context)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 FieldWidth = Context.GetFieldWidth();

		TArray<float> LandRainfall;
		LandRainfall.Reserve(Context.Rainfall.Num() / 3);
		for (int32 CellIndex = 0; CellIndex < Context.Rainfall.Num(); ++CellIndex)
		{
			if (Context.IsLand(CellIndex))
			{
				LandRainfall.Add(Context.Rainfall[CellIndex]);
			}
		}

		float Reference = 0.0f;
		if (LandRainfall.Num() > 0)
		{
			LandRainfall.Sort();
			const int32 PercentileIndex = FMath::Clamp(
				FMath::FloorToInt(Params.RainfallNormalizePercentile * LandRainfall.Num()),
				0, LandRainfall.Num() - 1);
			Reference = LandRainfall[PercentileIndex];
		}

		if (Reference > KINDA_SMALL_NUMBER)
		{
			const float InvReference = 1.0f / Reference;
			const float Exponent = FMath::Max(Params.RainfallCurveExponent, KINDA_SMALL_NUMBER);
			const uint32 RainSeed = static_cast<uint32>(Params.Seed) * 0xC2B2AE35u ^ 0x2A1Bu;   // 降水噪声：风向雨影之外的局部干湿

			for (int32 CellIndex = 0; CellIndex < Context.Rainfall.Num(); ++CellIndex)
			{
				float& Value = Context.Rainfall[CellIndex];
				const float Linear = FMath::Clamp(Value * InvReference, 0.0f, 1.0f);
				// 曲线校正：压平右偏的长尾，让生物群系的四个降水档位都有足够的格子
				const int32 X = CellIndex % FieldWidth, Y = CellIndex / FieldWidth;
				const float Noise = XWNoise::SampleCylindrical(Context.NormalizedX(X), Context.NormalizedY(Y), RainSeed, Params.RainNoiseFreq, 2, 0.5f, 2.0f);
				const float Patch = XWNoise::SampleCylindrical(Context.NormalizedX(X), Context.NormalizedY(Y), RainSeed ^ 0x7F4Au, Params.RainNoiseFreq * 2.0f, 2, 0.5f, 2.0f);
				// 乘的一项管湿的地方，加的一项把干旱带打碎（只乘的话本来就干的地方乘完还是干）
				Value = FMath::Clamp(FMath::Pow(Linear, Exponent) * (1.0f + Params.RainNoiseAmp * Noise) + Params.RainNoiseAmp * 0.25f * Patch, 0.0f, 1.0f);
			}
		}
		else
		{
			// 极端情况（全是海或完全无雨）时退回普通归一化，避免整场为 0
			Context.Rainfall.NormalizeInPlace();
		}
	}
}

void FRainfallPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldHeight = Context.GetFieldHeight();

	for (float& Value : Context.Rainfall.Data)
	{
		Value = 0.0f;
	}

	const int32 Laps = FMath::Max(1, Params.MoistureLaps);

	// 风是纬向的，所以每一行可以独立处理：空气沿着这一行前进。
	for (int32 Y = 0; Y < FieldHeight; ++Y)
	{
		TransportMoistureAlongRow(Context, Y, Laps);
	}

	// ---------------------------------------------------------------
	// 归一化：以**陆地上的高分位数**为基准，不是全场最大值
	// ---------------------------------------------------------------
	// 山脊上的抬升降雨是极端值（可能是典型值的十几倍）。拿它当 1.0 的话，
	// 其余所有地方都会被压到接近 0，整张降水图变成一片均匀的干燥色。
	//
	// 只统计陆地，是因为生物群系分类只用得上陆地的降水；
	// 海洋的降水值在这里没有意义，不该参与定标。
	// ---------------------------------------------------------------
	NormalizeLandRainfall(Context);
}


// ===========================================================================
// 降采样到 Hex
// ===========================================================================

namespace
{
	/** 起伏各步共用的排名与噪声（只在陆地格上有值） */
	struct FReliefScores
	{
		TArray<float> HeightRank, ReliefRank, RidgeRank, BasinRank, BasinValue, PatchNoise, RidgeNoise, Relief;
	};

	/** 高分辨率栅格逐 hex 采样：高度（偏向最大值）、温度、降水、板块碰撞强度 */
	void SampleFieldsToHex(FMapGenContext& Context, TArray<float>& HexRidge)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 FieldHeight = Context.GetFieldHeight();
		const int32 Multiplier = Params.ResolutionMultiplier;
		const int32 HexWidth = Params.HexWidth;
		const int32 HexHeight = Params.HexHeight;

		const bool bHasPlates = Context.Convergence.IsValid() && Context.BoundaryProximity.IsValid();

		const float HalfMultiplier = Multiplier * 0.5f;

		for (int32 HexRow = 0; HexRow < HexHeight; ++HexRow)
		{
			// odd-r 偏移坐标：奇数行整体右移半格，采样区域也要跟着移，
			// 否则 hex 与栅格的对应关系会在奇偶行之间错开半格。
			const float RowOffset = (HexRow & 1) ? HalfMultiplier : 0.0f;

			for (int32 HexCol = 0; HexCol < HexWidth; ++HexCol)
			{
				const int32 HexIndex = HexRow * HexWidth + HexCol;

				const int32 StartX = FMath::RoundToInt(HexCol * Multiplier + RowOffset);
				const int32 StartY = HexRow * Multiplier;

				float HeightSum = 0.0f;
				float HeightMax = TNumericLimits<float>::Lowest();
				float TemperatureSum = 0.0f;
				float RainfallSum = 0.0f;
				float RidgeSum = 0.0f;
				int32 SampleCount = 0;

				for (int32 Dy = 0; Dy < Multiplier; ++Dy)
				{
					const int32 SampleY = StartY + Dy;
					if (SampleY >= FieldHeight)
					{
						break;
					}

					for (int32 Dx = 0; Dx < Multiplier; ++Dx)
					{
						// X 由 FScalarField::At 自动环绕
						const float H = Context.Height.At(StartX + Dx, SampleY);
						HeightSum += H;
						HeightMax = FMath::Max(HeightMax, H);
						TemperatureSum += Context.Temperature.At(StartX + Dx, SampleY);
						RainfallSum += Context.Rainfall.At(StartX + Dx, SampleY);
						if (bHasPlates) { RidgeSum += FMath::Max(0.0f, Context.Convergence.At(StartX + Dx, SampleY)) * Context.BoundaryProximity.At(StartX + Dx, SampleY); }
						++SampleCount;
					}
				}

				if (SampleCount == 0)
				{
					Context.HexHeight[HexIndex] = 0.0f;
					Context.HexTemperature[HexIndex] = 0.0f;
					Context.HexRainfall[HexIndex] = 0.0f;
					Context.HexElevation[HexIndex] = EElevationType::Flat;
					continue;
				}

				const float InvCount = 1.0f / SampleCount;

				// ⚠️ 高度偏向最大值：纯平均会把山脉抹平。
				// 一条 12 栅格宽的山脊在 hex 上只占 3 格，会被周围低地平均掉。
				const float HeightAverage = HeightSum * InvCount;
				const float FinalHeight = FMath::Lerp(
					HeightAverage, HeightMax, Params.HeightDownsampleMaxBias);

				Context.HexHeight[HexIndex] = FinalHeight;
				Context.HexTemperature[HexIndex] = TemperatureSum * InvCount;
				Context.HexRainfall[HexIndex] = RainfallSum * InvCount;
				HexRidge[HexIndex] = RidgeSum * InvCount;
			}
		}
	}

	/** hex 上的海平面：按目标陆地占比取 hex 高度的分位数 */
	void ComputeHexSeaLevel(FMapGenContext& Context)
	{
		const FMapGenParams& Params = Context.GetParams();

		TArray<float> SortedHexHeights = Context.HexHeight;
		SortedHexHeights.Sort();

		const float LandRatio = FMath::Clamp(Params.TargetLandRatio, 0.01f, 0.99f);
		const int32 SeaLevelIndex = FMath::Clamp(
			FMath::FloorToInt((1.0f - LandRatio) * SortedHexHeights.Num()),
			0, SortedHexHeights.Num() - 1);

		Context.HexSeaLevel = SortedHexHeights[SeaLevelIndex];
	}

	/** 排名：值从小到大排，名次 ÷ (n − 1)；同值按下标（确定性） */
	void RankLand(const TArray<int32>& Land, TFunctionRef<float(int32)> Value, TArray<float>& OutRank)
	{
		const int32 LandCount = Land.Num();
		TArray<int32> Order = Land;
		Order.Sort([&Value](int32 A, int32 B) { const float VA = Value(A), VB = Value(B); return VA != VB ? VA < VB : A < B; });
		for (int32 R = 0; R < Order.Num(); ++R) { OutRank[Order[R]] = LandCount > 1 ? static_cast<float>(R) / (LandCount - 1) : 0.0f; }
	}

	/** hex 上采一次圆柱噪声，约 [-1, 1] */
	float SampleHexNoise(const FHexGrid& Grid, int32 HexWidth, int32 HexHeight, int32 Index, uint32 NoiseSeed, float Freq)
	{
		const FHexOffset O = Grid.ToOffset(Index);
		const float Nx = (static_cast<float>(O.Col) + ((O.Row & 1) ? 0.5f : 0.0f)) / FMath::Max(1, HexWidth);
		const float Ny = static_cast<float>(O.Row) / FMath::Max(1, HexHeight);
		return XWNoise::SampleCylindrical(Nx, Ny, NoiseSeed, Freq, 2, 0.5f, 2.0f);   // 约 [-1, 1]
	}

	bool IsLandHex(const FMapGenContext& Context, int32 Index)
	{
		return Index != INDEX_NONE && Context.HexHeight[Index] > Context.HexSeaLevel;
	}

	bool IsMountainHex(const FMapGenContext& Context, int32 Index)
	{
		return Context.HexElevation[Index] == EElevationType::Mountains;
	}

	/** 在还是平地、Allowed 通过的陆地里按 Score 从高到低取 Count 格改成 As；同分按下标。返回实际取了几格 */
	int32 TakeTopFlat(FMapGenContext& Context, const TArray<int32>& Land,
		TFunctionRef<float(int32)> Score, TFunctionRef<bool(int32)> Allowed, int32 Count, EElevationType As)
	{
		if (Count <= 0) { return 0; }
		TArray<int32> Order;
		for (int32 Index : Land) { if (Context.HexElevation[Index] == EElevationType::Flat && Allowed(Index)) { Order.Add(Index); } }
		Order.Sort([&Score](int32 A, int32 B) { const float SA = Score(A), SB = Score(B); return SA != SB ? SA > SB : A < B; });
		int32 Taken = 0;
		for (int32 Index : Order) { if (Taken >= Count) { break; } Context.HexElevation[Index] = As; ++Taken; }
		return Taken;
	}

	/** 起伏用的排名与噪声，并圈出大平原（HexBasin） */
	void ComputeReliefScores(FMapGenContext& Context, const FHexGrid& Grid, const TArray<int32>& Land,
		const TArray<float>& HexRidge, FReliefScores& S)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexWidth = Params.HexWidth;
		const int32 HexHeight = Params.HexHeight;
		const int32 HexCount = HexWidth * HexHeight;

		const uint32 ReliefSeed = static_cast<uint32>(Params.Seed) * 0x165667B1u ^ 0xE1E7u;
		for (TArray<float>* A : { &S.HeightRank, &S.ReliefRank, &S.RidgeRank, &S.BasinRank, &S.BasinValue, &S.PatchNoise, &S.RidgeNoise, &S.Relief }) { A->Init(0.0f, HexCount); }
		const float PatchFreq = FMath::Max(1.0f, static_cast<float>(HexWidth) / FMath::Max(1.0f, Params.BandPatchTiles));
		const float RidgeFreq = FMath::Max(1.0f, static_cast<float>(HexWidth) / 10.0f);
		for (int32 Index : Land)
		{
			float MaxDiff = 0.0f;
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb != INDEX_NONE) { MaxDiff = FMath::Max(MaxDiff, FMath::Abs(Context.HexHeight[Index] - FMath::Max(Context.HexHeight[Nb], Context.HexSeaLevel))); }
			}
			S.Relief[Index] = MaxDiff;
			S.PatchNoise[Index] = SampleHexNoise(Grid, HexWidth, HexHeight, Index, ReliefSeed, PatchFreq) * 0.5f + 0.5f;
			S.RidgeNoise[Index] = 1.0f - FMath::Abs(SampleHexNoise(Grid, HexWidth, HexHeight, Index, ReliefSeed ^ 0x4D1Du, RidgeFreq));   // 脊状噪声：|n| 小的地方连成细线
			S.BasinValue[Index] = SampleHexNoise(Grid, HexWidth, HexHeight, Index, ReliefSeed ^ 0xBA51u, Params.BasinFreq);
		}
		RankLand(Land, [&](int32 I) { return Context.HexHeight[I]; }, S.HeightRank);
		RankLand(Land, [&](int32 I) { return S.Relief[I]; }, S.ReliefRank);
		RankLand(Land, [&](int32 I) { return HexRidge[I]; }, S.RidgeRank);
		RankLand(Land, [&](int32 I) { return S.BasinValue[I]; }, S.BasinRank);
		for (int32 Index : Land) { Context.HexBasin[Index] = S.BasinRank[Index] < Params.BasinLandShare ? 1 : 0; }   // 大平原：低频噪声最低的那一份陆地
	}

	/** 防一大团：六个邻格里山太多的，中间改丘陵；返回改了几格（省下的份额给孤山） */
	int32 ThinMountainBlobs(FMapGenContext& Context, const FHexGrid& Grid, const TArray<int32>& Land)
	{
		const FMapGenParams& Params = Context.GetParams();
		TArray<int32> Thin;
		for (int32 Index : Land)
		{
			if (!IsMountainHex(Context, Index)) { continue; }
			int32 Around = 0;
			for (int32 D = 0; D < HexDirectionCount; ++D) { const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D)); Around += (Nb != INDEX_NONE && IsMountainHex(Context, Nb)) ? 1 : 0; }
			if (Around >= Params.MountainBlobNeighbors) { Thin.Add(Index); }
		}
		for (int32 Index : Thin) { Context.HexElevation[Index] = EElevationType::Hills; }
		return Thin.Num();
	}

	/** 平原孤山：低地里互相隔开地撒 1 ~ 3 格小山，四周一圈丘陵当山脚；放不下的份额照高度补回高地 */
	void PlaceLonePeaks(FMapGenContext& Context, const FHexGrid& Grid, const TArray<int32>& Land,
		const FReliefScores& S, int32& LoneCount)
	{
		const FMapGenParams& Params = Context.GetParams();
		auto NotBasin = [&Context](int32 Index) { return Context.HexBasin[Index] == 0; };

		TArray<int32> Order;
		for (int32 Index : Land)
		{
			if (Context.HexElevation[Index] != EElevationType::Flat || Context.HexBasin[Index] || S.HeightRank[Index] > 0.6f) { continue; }
			bool bInland = true;
			for (int32 D = 0; D < HexDirectionCount && bInland; ++D) { bInland = IsLandHex(Context, Grid.GetNeighbor(Index, static_cast<EHexDirection>(D))); }
			if (bInland) { Order.Add(Index); }
		}
		Order.Sort([&](int32 A, int32 B) { return S.PatchNoise[A] != S.PatchNoise[B] ? S.PatchNoise[A] > S.PatchNoise[B] : A < B; });
		TArray<int32> Peaks, Disk;
		for (int32 Index : Order)
		{
			if (LoneCount <= 0) { break; }
			if (Context.HexElevation[Index] != EElevationType::Flat) { continue; }
			bool bFar = true;
			for (int32 P : Peaks) { if (Grid.GetDistance(P, Index) < Params.LonePeakSpacing) { bFar = false; break; } }
			Disk.Reset();
			Grid.GetSpiral(Index, 2, Disk);
			for (int32 T : Disk) { if (bFar && IsMountainHex(Context, T)) { bFar = false; } }
			if (!bFar) { continue; }
			Peaks.Add(Index);
			TArray<int32> Body = { Index };
			const int32 Extra = static_cast<int32>(((static_cast<uint32>(Index) * 2654435761u) >> 16) % 3u);   // 再长 0 ~ 2 格（确定性）
			for (int32 D = 0; D < HexDirectionCount && Body.Num() <= Extra; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>((D + Index) % HexDirectionCount));
				if (IsLandHex(Context, Nb) && Context.HexElevation[Nb] == EElevationType::Flat) { Body.Add(Nb); }
			}
			for (int32 T : Body) { if (LoneCount > 0) { Context.HexElevation[T] = EElevationType::Mountains; --LoneCount; } }
			for (int32 T : Body)   // 山脚：一圈丘陵
			{
				for (int32 D = 0; D < HexDirectionCount; ++D)
				{
					const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
					if (IsLandHex(Context, Nb) && Context.HexElevation[Nb] == EElevationType::Flat) { Context.HexElevation[Nb] = EElevationType::Hills; }
				}
			}
		}
		// 低地放不下的份额：照高度补回高地，总量不变
		TakeTopFlat(Context, Land, [&](int32 I) { return S.HeightRank[I]; }, NotBasin, LoneCount, EElevationType::Mountains);
	}

	/** 丘陵：按丘陵度补到总量（孤山的山脚、山团中间改的都已经算在里面） */
	void FillHills(FMapGenContext& Context, const TArray<int32>& Land, const FReliefScores& S)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 LandCount = Land.Num();
		int32 HillsNow = 0;
		for (int32 Index : Land) { HillsNow += Context.HexElevation[Index] == EElevationType::Hills ? 1 : 0; }
		const int32 HillTotal = FMath::RoundToInt(FMath::Clamp(Params.HillLandRatio, 0.0f, 1.0f) * LandCount);
		TakeTopFlat(Context, Land, [&](int32 I)
		{
			const float Score = Params.HillHeightWeight * S.HeightRank[I] + Params.HillReliefWeight * S.ReliefRank[I] + Params.HillNoiseWeight * S.PatchNoise[I];
			return Context.HexBasin[I] ? Score * Params.BasinHillFactor : Score;
		}, [](int32) { return true; }, HillTotal - HillsNow, EElevationType::Hills);
	}

	/** 起伏：脊线山、高地山群、防一大团、平原孤山、丘陵 */
	void AssignRelief(FMapGenContext& Context, const TArray<float>& HexRidge)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexWidth = Params.HexWidth;
		const int32 HexHeight = Params.HexHeight;
		const int32 HexCount = HexWidth * HexHeight;

		const FHexGrid Grid(HexWidth, HexHeight);
		Context.HexBasin.Init(0, HexCount);
		for (int32 Index = 0; Index < HexCount; ++Index) { Context.HexElevation[Index] = EElevationType::Flat; }

		TArray<int32> Land;
		Land.Reserve(HexCount / 3);
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (Context.HexHeight[Index] > Context.HexSeaLevel) { Land.Add(Index); }
		}
		const int32 LandCount = Land.Num();
		if (LandCount == 0) { return; }

		FReliefScores S;
		ComputeReliefScores(Context, Grid, Land, HexRidge, S);

		auto NotBasin = [&Context](int32 Index) { return Context.HexBasin[Index] == 0; };

		const int32 MountainTotal = FMath::RoundToInt(FMath::Clamp(Params.MountainLandRatio, 0.0f, 1.0f) * LandCount);
		const int32 RidgeCount = FMath::RoundToInt(MountainTotal * FMath::Clamp(Params.MountainRidgeShare, 0.0f, 1.0f));
		int32 LoneCount = FMath::Min(MountainTotal - RidgeCount, FMath::RoundToInt(MountainTotal * FMath::Clamp(Params.MountainLoneShare, 0.0f, 1.0f)));
		const int32 ClusterCount = FMath::Max(0, MountainTotal - RidgeCount - LoneCount);

		// 1. 脊线：板块碰撞 + 高度 + 脊状噪声
		TakeTopFlat(Context, Land, [&](int32 I) { return 0.4f * S.RidgeRank[I] + 0.35f * S.HeightRank[I] + 0.25f * S.RidgeNoise[I]; }, NotBasin, RidgeCount, EElevationType::Mountains);
		// 2. 高地山群：剩下最高的
		TakeTopFlat(Context, Land, [&](int32 I) { return S.HeightRank[I]; }, NotBasin, ClusterCount, EElevationType::Mountains);
		// 3. 防一大团：六个邻格里山太多的，中间改丘陵，省下的份额给孤山
		LoneCount += ThinMountainBlobs(Context, Grid, Land);
		// 4. 平原孤山：低地里互相隔开地撒 1 ~ 3 格小山，四周一圈丘陵当山脚（不在海边、不在大平原里、两格内没有别的山）
		PlaceLonePeaks(Context, Grid, Land, S, LoneCount);
		// 5. 丘陵：按丘陵度补到总量（孤山的山脚、山团中间改的都已经算在里面）
		FillHills(Context, Land, S);
	}
}

void FDownsampleToHexPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Params.HexWidth * Params.HexHeight;

	Context.HexHeight.SetNumUninitialized(HexCount);
	Context.HexTemperature.SetNumUninitialized(HexCount);
	Context.HexRainfall.SetNumUninitialized(HexCount);
	Context.HexElevation.SetNumUninitialized(HexCount);
	TArray<float> HexRidge;   // 板块碰撞的强度（碰撞 × 离边界多近），挑脊线用
	HexRidge.Init(0.0f, HexCount);

	SampleFieldsToHex(Context, HexRidge);

	// ---------------------------------------------------------------
	// 算 Hex 分辨率的海平面 —— 游戏地图水陆判定的唯一依据
	// ---------------------------------------------------------------
	// ⚠️ 这是**独立于** Context.SeaLevel 的第二个海平面，不是覆写它。
	//
	//   SeaLevel      → 高分辨率栅格上的，只服务气候模拟（哪里蒸发、哪里降雨）
	//   HexSeaLevel   → hex 上的，服务游戏地图
	//
	// 两者必须分开，因为降采样时高度**偏向了最大值**（为了保住山脉不被平均掉），
	// 整体被抬高了。沿用同一个值会让 hex 上的实际陆地占比高于目标。
	// 玩家玩的是 hex 地图，所以目标陆地占比必须落在 hex 上才算数。
	// ---------------------------------------------------------------
	ComputeHexSeaLevel(Context);

	// ---------------------------------------------------------------
	// 起伏：照文明5（山画成脊线、丘陵单独挑）与现实（孤山、火山锥）；按绝对高度一刀切的话高地连成一大片、平原里没有山。
	//   山（总量 MountainLandRatio）= 脊线（板块碰撞 + 高度 + 脊状噪声，MountainRidgeShare）+ 高地山群 + 平原孤山（MountainLoneShare，四周一圈丘陵）；
	//   丘陵（总量 HillLandRatio）按丘陵度挑 = 高度排名 × 权 + 和邻格落差的排名 × 权 + 斑块噪声 × 权；
	//   低频噪声圈出大平原（BasinLandShare）：不放山，丘陵度打折。占比按陆地格数定
	// ---------------------------------------------------------------
	AssignRelief(Context, HexRidge);
}
