// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/HeightFieldPass.h"

#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenNoise.h"

namespace
{
	/** 1. 板块基础高度，再模糊成渐变（抹平板块边界上的台阶） */
	void BuildBlurredPlateBase(const FMapGenContext& Context, FScalarField& PlateBase)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 FieldWidth = Context.GetFieldWidth();
		const int32 FieldHeight = Context.GetFieldHeight();
		const int32 CellCount = FieldWidth * FieldHeight;

		PlateBase.Init(FieldWidth, FieldHeight, Params.OceanicBaseHeight);

		for (int32 CellIndex = 0; CellIndex < CellCount; ++CellIndex)
		{
			const int16 PlateIndex = Context.PlateId[CellIndex];
			if (Context.Plates.IsValidIndex(PlateIndex))
			{
				PlateBase[CellIndex] = (Context.Plates[PlateIndex].Type == EPlateType::Continental)
					? Params.ContinentalBaseHeight
					: Params.OceanicBaseHeight;
			}
		}

		PlateBase.BoxBlur(Params.PlateBlurRadius, Params.PlateBlurPasses);
	}

	/** 2. 板块基础高度 + 构造抬升 + 分形噪声，逐格写进 Context.Height */
	void SumHeightSources(FMapGenContext& Context, const FScalarField& PlateBase, uint32 NoiseSeed)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 FieldWidth = Context.GetFieldWidth();
		const int32 FieldHeight = Context.GetFieldHeight();

		for (int32 Y = 0; Y < FieldHeight; ++Y)
		{
			for (int32 X = 0; X < FieldWidth; ++X)
			{
				const int32 CellIndex = Y * FieldWidth + X;

				// ---- ② 构造抬升 ----
				// Convergence 正为碰撞（隆起），负为张裂（下陷）；
				// 乘上"离边界有多近"，让影响随距离衰减成一条山链而非整片高原。
				const float Tectonic =
					Context.BoundaryProximity[CellIndex]
					* FMath::Clamp(Context.Convergence[CellIndex], -1.0f, 1.0f)
					* Params.TectonicUplift;

				// ---- ③ 分形噪声（X 方向无缝环绕，带域扭曲） ----
				float Nx = Context.NormalizedX(X);
				float Ny = Context.NormalizedY(Y);

				// 域扭曲：先用两层噪声把采样坐标推歪，再去采高度。
				// 这一步把圆润的噪声斑点拉成半岛、海湾、狭长地峡。
				if (Params.DomainWarpStrength > 0.0f)
				{
					const float WarpX = XWNoise::SampleCylindrical(
						Nx, Ny, NoiseSeed ^ 0xA5A5A5u,
						Params.DomainWarpFrequency, 3, 0.5f, 2.0f);
					const float WarpY = XWNoise::SampleCylindrical(
						Nx, Ny, NoiseSeed ^ 0x5A5A5Au,
						Params.DomainWarpFrequency, 3, 0.5f, 2.0f);

					// 扭曲后的坐标可以超出 [0,1]，SampleCylindrical 仍然连续且环绕，
					// 因为它内部把 X 映射成角度，超出一圈只是继续绕。
					Nx += WarpX * Params.DomainWarpStrength;
					Ny += WarpY * Params.DomainWarpStrength;
				}

				const float Noise = XWNoise::SampleCylindrical(
					Nx, Ny, NoiseSeed,
					Params.NoiseFrequency,
					Params.NoiseOctaves,
					Params.NoisePersistence,
					Params.NoiseLacunarity);

				// 三个来源各带独立幅度相加，互不耦合
				Context.Height[CellIndex] =
					PlateBase[CellIndex]
					+ Tectonic
					+ Noise * Params.NoiseAmplitude;
			}
		}
	}

	/** 4. 由目标陆地占比反推海平面：排序取分位数 */
	void ComputeSeaLevel(FMapGenContext& Context)
	{
		const FMapGenParams& Params = Context.GetParams();

		TArray<float> SortedHeights = Context.Height.Data;
		SortedHeights.Sort();

		const float LandRatio = FMath::Clamp(Params.TargetLandRatio, 0.01f, 0.99f);
		const int32 SeaLevelIndex = FMath::Clamp(
			FMath::FloorToInt((1.0f - LandRatio) * SortedHeights.Num()),
			0, SortedHeights.Num() - 1);

		Context.SeaLevel = SortedHeights[SeaLevelIndex];
	}
}

void FHeightFieldPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();

	const uint32 NoiseSeed =
		static_cast<uint32>(Params.Seed) * 0x9E3779B1u ^ 0xC0FFEEu;

	// ---------------------------------------------------------------
	// 1. 板块基础高度，然后【抹平台阶】
	// ---------------------------------------------------------------
	// 大陆板块高、海洋板块低 —— 这是大陆能成块的根本原因。
	//
	// 但直接用会得到一个硬台阶：板块边界上一像素内落差 0.28。
	// 而噪声是在上百像素尺度上缓慢变化的，台阶必然压过噪声，
	// 海岸线就被钉死在 Voronoi 边界上，呈现出一眼假的平滑曲线。
	//
	// 所以先模糊成渐变（物理上对应大陆架），噪声才有机会把海岸线打碎。
	// ---------------------------------------------------------------
	FScalarField PlateBase;
	BuildBlurredPlateBase(Context, PlateBase);

	// ---------------------------------------------------------------
	// 2. 三个来源叠加
	// ---------------------------------------------------------------
	SumHeightSources(Context, PlateBase, NoiseSeed);

	// ---------------------------------------------------------------
	// 3. 归一化到 [0,1]
	// ---------------------------------------------------------------
	Context.Height.NormalizeInPlace();

	// ---------------------------------------------------------------
	// 4. 由目标陆地占比反推海平面
	// ---------------------------------------------------------------
	// 排序取分位数。要陆地占 30%，海平面就取第 70 百分位的高度值 ——
	// 这样恰好有 30% 的格子高于它。
	//
	// 若把海平面写成固定参数，噪声一抖陆地比例就会从 20% 跳到 45%，
	// 每张图的可玩性天差地别。
	// ---------------------------------------------------------------
	ComputeSeaLevel(Context);
}
