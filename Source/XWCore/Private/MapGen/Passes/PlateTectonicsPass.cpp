// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/PlateTectonicsPass.h"

#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenNoise.h"

namespace
{
	/**
	 * X 方向的环绕差值：返回 (-Width/2, Width/2] 内的 To - From。
	 * 也就是"走哪边更近"。
	 */
	FORCEINLINE float WrappedDeltaX(float From, float To, float Width)
	{
		float Delta = To - From;
		const float HalfWidth = Width * 0.5f;

		if (Delta > HalfWidth)
		{
			Delta -= Width;
		}
		else if (Delta < -HalfWidth)
		{
			Delta += Width;
		}
		return Delta;
	}

	/** 1. 撒板块种子点，定类型与运动方向（每块按顺序抽：位置 X、位置 Y、方向角） */
	void SeedPlates(FMapGenContext& Context, FRandomStream& Stream)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 FieldWidth = Context.GetFieldWidth();
		const int32 FieldHeight = Context.GetFieldHeight();

		Context.Plates.Reset();
		Context.Plates.Reserve(Params.PlateCount);

		const int32 ContinentalCount =
			FMath::RoundToInt(Params.PlateCount * Params.ContinentalPlateRatio);

		for (int32 PlateIndex = 0; PlateIndex < Params.PlateCount; ++PlateIndex)
		{
			FPlateInfo Plate;

			Plate.SeedPosition = FVector2f(
				Stream.FRandRange(0.0f, static_cast<float>(FieldWidth)),
				Stream.FRandRange(0.0f, static_cast<float>(FieldHeight)));

			// 随机方向的单位向量
			const float Angle = Stream.FRandRange(0.0f, 2.0f * PI);
			Plate.Motion = FVector2f(FMath::Cos(Angle), FMath::Sin(Angle));

			// 前 ContinentalCount 个是大陆板块。因为种子点位置本身是随机的，
			// 所以"前几个"不会造成空间上的偏向。
			Plate.Type = (PlateIndex < ContinentalCount)
				? EPlateType::Continental
				: EPlateType::Oceanic;

			Context.Plates.Add(Plate);
		}
	}

	/** 找离采样点最近与次近的板块（X 走环绕的近路，Y 不环绕） */
	void FindNearestTwoPlates(const FMapGenContext& Context, float SampleX, float SampleY,
		int32& NearestPlate, int32& SecondPlate, float& NearestDistSq, float& SecondDistSq)
	{
		const int32 FieldWidth = Context.GetFieldWidth();

		for (int32 PlateIndex = 0; PlateIndex < Context.Plates.Num(); ++PlateIndex)
		{
			const FPlateInfo& Plate = Context.Plates[PlateIndex];

			// X 方向走环绕的近路，Y 方向不环绕
			const float Dx = WrappedDeltaX(SampleX, Plate.SeedPosition.X,
				static_cast<float>(FieldWidth));
			const float Dy = Plate.SeedPosition.Y - SampleY;
			const float DistSq = Dx * Dx + Dy * Dy;

			if (DistSq < NearestDistSq)
			{
				SecondDistSq = NearestDistSq;
				SecondPlate = NearestPlate;
				NearestDistSq = DistSq;
				NearestPlate = PlateIndex;
			}
			else if (DistSq < SecondDistSq)
			{
				SecondDistSq = DistSq;
				SecondPlate = PlateIndex;
			}
		}
	}

	/** 一格的边界信息：离边界多近、这条边界是碰撞还是张裂 */
	void WriteBoundaryCell(FMapGenContext& Context, int32 CellIndex, float FalloffDistance,
		int32 NearestPlate, int32 SecondPlate, float NearestDistSq, float SecondDistSq)
	{
		const int32 FieldWidth = Context.GetFieldWidth();

		// ---- 离边界有多近 ----
		// 最近与次近的距离差越小 → 越靠近两者的分界线
		const float DistanceGap = FMath::Sqrt(SecondDistSq) - FMath::Sqrt(NearestDistSq);
		const float Proximity = FMath::Clamp(1.0f - DistanceGap / FalloffDistance, 0.0f, 1.0f);
		Context.BoundaryProximity[CellIndex] = Proximity;

		// ---- 这条边界是碰撞还是张裂 ----
		// 取两板块种子点的连线方向，把相对运动投影上去：
		//   正 = 相向而行（碰撞，隆起山脉）
		//   负 = 相背而行（张裂，产生海沟裂谷）
		const FPlateInfo& PlateA = Context.Plates[NearestPlate];
		const FPlateInfo& PlateB = Context.Plates[SecondPlate];

		FVector2f Direction(
			WrappedDeltaX(PlateA.SeedPosition.X, PlateB.SeedPosition.X,
				static_cast<float>(FieldWidth)),
			PlateB.SeedPosition.Y - PlateA.SeedPosition.Y);

		const float DirLength = Direction.Size();
		if (DirLength > KINDA_SMALL_NUMBER)
		{
			Direction /= DirLength;
			const FVector2f RelativeMotion = PlateA.Motion - PlateB.Motion;
			Context.Convergence[CellIndex] =
				FVector2f::DotProduct(RelativeMotion, Direction);
		}
		else
		{
			Context.Convergence[CellIndex] = 0.0f;
		}
	}
}

void FPlateTectonicsPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 FieldWidth = Context.GetFieldWidth();
	const int32 FieldHeight = Context.GetFieldHeight();

	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	// ---------------------------------------------------------------
	// 1. 撒板块种子点，定类型与运动方向
	// ---------------------------------------------------------------
	SeedPlates(Context, Stream);

	// ---------------------------------------------------------------
	// 2. 逐格找最近与次近的板块
	// ---------------------------------------------------------------
	// 次近的那个是关键：当最近与次近的距离相当时，说明这格正处在两块之间
	// —— 也就是板块边界上。两者距离差越小，越靠近边界。
	// ---------------------------------------------------------------
	const float JitterAmplitude = Params.BoundaryJitter * static_cast<float>(FieldWidth);

	// 边界影响范围（以栅格为单位）
	const float FalloffDistance =
		FMath::Max(1.0f, Params.BoundaryFalloff * static_cast<float>(FieldWidth));

	for (int32 Y = 0; Y < FieldHeight; ++Y)
	{
		for (int32 X = 0; X < FieldWidth; ++X)
		{
			const int32 CellIndex = Y * FieldWidth + X;

			// 抖动采样位置，让 Voronoi 边界不是笔直的直线 —— 真实板块边界是弯的
			float SampleX = static_cast<float>(X);
			float SampleY = static_cast<float>(Y);
			if (JitterAmplitude > 0.0f)
			{
				const float Nx = Context.NormalizedX(X);
				const float Ny = Context.NormalizedY(Y);
				SampleX += XWNoise::SampleCylindrical(
					Nx, Ny, static_cast<uint32>(Params.Seed) + 0x1111u, 5.0f, 3, 0.5f, 2.0f)
					* JitterAmplitude;
				SampleY += XWNoise::SampleCylindrical(
					Nx, Ny, static_cast<uint32>(Params.Seed) + 0x2222u, 5.0f, 3, 0.5f, 2.0f)
					* JitterAmplitude;
			}

			int32 NearestPlate = INDEX_NONE;
			int32 SecondPlate = INDEX_NONE;
			float NearestDistSq = TNumericLimits<float>::Max();
			float SecondDistSq = TNumericLimits<float>::Max();
			FindNearestTwoPlates(Context, SampleX, SampleY, NearestPlate, SecondPlate, NearestDistSq, SecondDistSq);

			Context.PlateId[CellIndex] = static_cast<int16>(NearestPlate);

			if (SecondPlate == INDEX_NONE)
			{
				Context.BoundaryProximity[CellIndex] = 0.0f;
				Context.Convergence[CellIndex] = 0.0f;
				continue;
			}

			WriteBoundaryCell(Context, CellIndex, FalloffDistance, NearestPlate, SecondPlate, NearestDistSq, SecondDistSq);
		}
	}
}
