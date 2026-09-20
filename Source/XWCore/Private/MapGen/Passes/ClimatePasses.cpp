// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/ClimatePasses.h"

#include "MapGen/MapGenContext.h"

// ===========================================================================
// Pass 3 —— 温度
// ===========================================================================

void FTemperaturePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldWidth = Context.GetFieldWidth();
	const int32 FieldHeight = Context.GetFieldHeight();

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

			Context.Temperature[CellIndex] = FMath::Clamp(
				LatitudeTemperature - AltitudeAboveSea * Params.AltitudeLapseRate,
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

void FRainfallPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldWidth = Context.GetFieldWidth();
	const int32 FieldHeight = Context.GetFieldHeight();

	for (float& Value : Context.Rainfall.Data)
	{
		Value = 0.0f;
	}

	const int32 Laps = FMath::Max(1, Params.MoistureLaps);

	// 风是纬向的，所以每一行可以独立处理：空气沿着这一行前进。
	for (int32 Y = 0; Y < FieldHeight; ++Y)
	{
		const float Wind = Context.WindZonal.At(0, Y);
		if (FMath::IsNearlyZero(Wind))
		{
			continue;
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
				// ③ ★ 地形抬升降雨 —— 雨影的成因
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

				// ⑥ ★ 陆地蒸腾：一部分降雨回到大气，继续向内陆输送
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

	// ---------------------------------------------------------------
	// 归一化：以**陆地上的高分位数**为基准，不是全场最大值
	// ---------------------------------------------------------------
	// 山脊上的抬升降雨是极端值（可能是典型值的十几倍）。拿它当 1.0 的话，
	// 其余所有地方都会被压到接近 0，整张降水图变成一片均匀的干燥色。
	//
	// 只统计陆地，是因为生物群系分类只用得上陆地的降水；
	// 海洋的降水值在这里没有意义，不该参与定标。
	// ---------------------------------------------------------------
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

		for (float& Value : Context.Rainfall.Data)
		{
			const float Linear = FMath::Clamp(Value * InvReference, 0.0f, 1.0f);
			// 曲线校正：压平右偏的长尾，让生物群系的四个降水档位都有足够的格子
			Value = FMath::Pow(Linear, Exponent);
		}
	}
	else
	{
		// 极端情况（全是海或完全无雨）时退回普通归一化，避免整场为 0
		Context.Rainfall.NormalizeInPlace();
	}
}


// ===========================================================================
// 降采样到 Hex
// ===========================================================================

void FDownsampleToHexPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldWidth = Context.GetFieldWidth();
	const int32 FieldHeight = Context.GetFieldHeight();
	const int32 Multiplier = Params.ResolutionMultiplier;

	const int32 HexWidth = Params.HexWidth;
	const int32 HexHeight = Params.HexHeight;
	const int32 HexCount = HexWidth * HexHeight;

	Context.HexHeight.SetNumUninitialized(HexCount);
	Context.HexTemperature.SetNumUninitialized(HexCount);
	Context.HexRainfall.SetNumUninitialized(HexCount);
	Context.HexElevation.SetNumUninitialized(HexCount);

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
		}
	}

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
	{
		TArray<float> SortedHexHeights = Context.HexHeight;
		SortedHexHeights.Sort();

		const float LandRatio = FMath::Clamp(Params.TargetLandRatio, 0.01f, 0.99f);
		const int32 SeaLevelIndex = FMath::Clamp(
			FMath::FloorToInt((1.0f - LandRatio) * SortedHexHeights.Num()),
			0, SortedHexHeights.Num() - 1);

		Context.HexSeaLevel = SortedHexHeights[SeaLevelIndex];
	}

	// ---------------------------------------------------------------
	// 起伏：按占陆地的比例定阈值，不用绝对高度
	// ---------------------------------------------------------------
	// 陆地高度分布是右偏的，绝大多数陆地只比海平面高一点点。
	// 用绝对阈值的话几乎没有格子够得着，山脉会在降采样后整个消失。
	// ---------------------------------------------------------------
	TArray<float> LandHeights;
	LandHeights.Reserve(HexCount / 3);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.HexHeight[Index] > Context.HexSeaLevel)
		{
			LandHeights.Add(Context.HexHeight[Index]);
		}
	}

	float MountainThreshold = TNumericLimits<float>::Max();
	float HillThreshold = TNumericLimits<float>::Max();

	if (LandHeights.Num() > 0)
	{
		LandHeights.Sort();

		const float MountainRatio = FMath::Clamp(Params.MountainLandRatio, 0.0f, 1.0f);
		const float HillRatio = FMath::Clamp(Params.HillLandRatio, 0.0f, 1.0f - MountainRatio);

		const int32 MountainIndex = FMath::Clamp(
			FMath::FloorToInt((1.0f - MountainRatio) * LandHeights.Num()),
			0, LandHeights.Num() - 1);
		const int32 HillIndex = FMath::Clamp(
			FMath::FloorToInt((1.0f - MountainRatio - HillRatio) * LandHeights.Num()),
			0, LandHeights.Num() - 1);

		MountainThreshold = LandHeights[MountainIndex];
		HillThreshold = LandHeights[HillIndex];
	}

	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		const float H = Context.HexHeight[Index];
		if (H <= Context.HexSeaLevel)
		{
			Context.HexElevation[Index] = EElevationType::Flat;
		}
		else if (H >= MountainThreshold)
		{
			Context.HexElevation[Index] = EElevationType::Mountains;
		}
		else if (H >= HillThreshold)
		{
			Context.HexElevation[Index] = EElevationType::Hills;
		}
		else
		{
			Context.HexElevation[Index] = EElevationType::Flat;
		}
	}
}
