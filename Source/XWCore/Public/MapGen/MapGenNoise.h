// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 地图生成用的噪声
 * ============================================================================
 *
 * 【为什么不用 FMath::PerlinNoise3D】
 *   引擎自带的噪声函数**不接受种子**。而"同一种子必出同一张图"是本项目的硬需求
 *   （调试与复现 bug 的刚需，设计文档里写死了）。
 *   用坐标偏移去模拟种子是能做，但那是把确定性寄托在引擎实现不变上 —— 不可接受。
 *   所以自己写，完全掌控。
 *
 * 【X 轴环绕】
 *   地图 X 轴环绕成筒状，所以噪声也必须在 X 方向无缝衔接，
 *   否则地图两侧接缝处会出现一条明显的地形断裂。
 *
 *   做法：把 X 映射成圆周上的角度，在 3D 噪声的一个**圆柱面**上采样。
 *   绕一圈自然回到原点，接缝天然消失。见 SampleCylindrical()。
 * ============================================================================
 */
namespace XWNoise
{
	/** 整数哈希。同样的 (X,Y,Z,Seed) 恒得同样的值。 */
	FORCEINLINE uint32 Hash3(int32 X, int32 Y, int32 Z, uint32 Seed)
	{
		uint32 H = Seed * 0x9E3779B1u;
		H ^= static_cast<uint32>(X) * 0x85EBCA77u;
		H = (H << 13) | (H >> 19);
		H ^= static_cast<uint32>(Y) * 0xC2B2AE3Du;
		H = (H << 17) | (H >> 15);
		H ^= static_cast<uint32>(Z) * 0x27D4EB2Fu;
		H ^= H >> 15;
		H *= 0x2545F491u;
		H ^= H >> 13;
		return H;
	}

	/** Perlin 的平滑插值曲线 6t⁵ - 15t⁴ + 10t³（一阶二阶导在端点均为 0） */
	FORCEINLINE float Fade(float T)
	{
		return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f);
	}

	/**
	 * 取格点处的梯度与偏移向量的点积。
	 * 用 Perlin 经典的 12 个立方体棱向量，由哈希选取。
	 */
	FORCEINLINE float GradDot(uint32 Hash, float X, float Y, float Z)
	{
		switch (Hash % 12u)
		{
		case 0:  return  X + Y;
		case 1:  return -X + Y;
		case 2:  return  X - Y;
		case 3:  return -X - Y;
		case 4:  return  X + Z;
		case 5:  return -X + Z;
		case 6:  return  X - Z;
		case 7:  return -X - Z;
		case 8:  return  Y + Z;
		case 9:  return -Y + Z;
		case 10: return  Y - Z;
		default: return -Y - Z;
		}
	}

	/** 3D 梯度噪声。返回值大致在 [-1, 1]。 */
	inline float Perlin3D(float X, float Y, float Z, uint32 Seed)
	{
		const int32 X0 = FMath::FloorToInt(X);
		const int32 Y0 = FMath::FloorToInt(Y);
		const int32 Z0 = FMath::FloorToInt(Z);

		const float Fx = X - X0;
		const float Fy = Y - Y0;
		const float Fz = Z - Z0;

		const float Ux = Fade(Fx);
		const float Uy = Fade(Fy);
		const float Uz = Fade(Fz);

		// 立方体 8 个角的梯度点积
		const float N000 = GradDot(Hash3(X0,     Y0,     Z0,     Seed), Fx,        Fy,        Fz);
		const float N100 = GradDot(Hash3(X0 + 1, Y0,     Z0,     Seed), Fx - 1.0f, Fy,        Fz);
		const float N010 = GradDot(Hash3(X0,     Y0 + 1, Z0,     Seed), Fx,        Fy - 1.0f, Fz);
		const float N110 = GradDot(Hash3(X0 + 1, Y0 + 1, Z0,     Seed), Fx - 1.0f, Fy - 1.0f, Fz);
		const float N001 = GradDot(Hash3(X0,     Y0,     Z0 + 1, Seed), Fx,        Fy,        Fz - 1.0f);
		const float N101 = GradDot(Hash3(X0 + 1, Y0,     Z0 + 1, Seed), Fx - 1.0f, Fy,        Fz - 1.0f);
		const float N011 = GradDot(Hash3(X0,     Y0 + 1, Z0 + 1, Seed), Fx,        Fy - 1.0f, Fz - 1.0f);
		const float N111 = GradDot(Hash3(X0 + 1, Y0 + 1, Z0 + 1, Seed), Fx - 1.0f, Fy - 1.0f, Fz - 1.0f);

		const float Lx00 = FMath::Lerp(N000, N100, Ux);
		const float Lx10 = FMath::Lerp(N010, N110, Ux);
		const float Lx01 = FMath::Lerp(N001, N101, Ux);
		const float Lx11 = FMath::Lerp(N011, N111, Ux);

		const float Ly0 = FMath::Lerp(Lx00, Lx10, Uy);
		const float Ly1 = FMath::Lerp(Lx01, Lx11, Uy);

		return FMath::Lerp(Ly0, Ly1, Uz);
	}

	/**
	 * 分形叠加（fBm）。多个倍频的噪声按权重叠加，得到自然的多尺度地形。
	 *
	 * @param Octaves      叠加几层。层越多细节越丰富，代价线性增长
	 * @param Persistence  每层振幅的衰减比（典型 0.5）
	 * @param Lacunarity   每层频率的增长比（典型 2.0）
	 * @return 归一化到大致 [-1, 1]
	 */
	inline float FBM3D(float X, float Y, float Z, uint32 Seed,
		int32 Octaves, float Persistence, float Lacunarity)
	{
		float Sum = 0.0f;
		float Amplitude = 1.0f;
		float Frequency = 1.0f;
		float MaxAmplitude = 0.0f;

		for (int32 Octave = 0; Octave < Octaves; ++Octave)
		{
			// 每层换一个种子，避免各层在原点处的图案对齐产生人工痕迹
			Sum += Perlin3D(X * Frequency, Y * Frequency, Z * Frequency,
				Seed + static_cast<uint32>(Octave) * 0x9E3779B9u) * Amplitude;

			MaxAmplitude += Amplitude;
			Amplitude *= Persistence;
			Frequency *= Lacunarity;
		}

		return (MaxAmplitude > 0.0f) ? (Sum / MaxAmplitude) : 0.0f;
	}

	/**
	 * ★ 在 X 方向无缝环绕的分形噪声。
	 *
	 * 把 X 映射成圆周角度，在 3D 噪声的圆柱面上采样：
	 * X 走满一圈正好回到起点，接缝天然消失。
	 *
	 * @param NormalizedX  [0,1) 的横向位置（会环绕）
	 * @param NormalizedY  [0,1] 的纵向位置（不环绕）
	 * @param Frequency    基础频率。越大地形特征越细碎
	 */
	inline float SampleCylindrical(float NormalizedX, float NormalizedY, uint32 Seed,
		float Frequency, int32 Octaves, float Persistence, float Lacunarity)
	{
		const float Angle = NormalizedX * 2.0f * PI;

		// 圆柱半径取 Frequency/(2π)，使圆周长度 = Frequency，
		// 这样横向的噪声特征尺度与纵向一致，地图不会横向被拉伸。
		const float Radius = Frequency / (2.0f * PI);

		const float Nx = FMath::Cos(Angle) * Radius;
		const float Ny = FMath::Sin(Angle) * Radius;
		const float Nz = NormalizedY * Frequency;

		return FBM3D(Nx, Ny, Nz, Seed, Octaves, Persistence, Lacunarity);
	}
}
