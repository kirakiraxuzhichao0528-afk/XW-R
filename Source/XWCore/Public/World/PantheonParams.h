// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 星空谱布局的可调参数。⏳ 全是占位数值 */
struct FPantheonParams
{
	/** 星图的半径 —— 神都撒在这个球里 */
	float Radius = 100.0f;

	/** ⭐ 相邻对之间希望的距离 */
	float NearDistance = 35.0f;

	/** ⚠️ 刻意拉远的那几对之间希望的距离 */
	float FarDistance = 160.0f;

	/** 任意两点之间的最小距离 —— ⚠️ 免得挤成一团 */
	float MinSeparation = 30.0f;

	/** 力导向迭代多少次 */
	int32 Iterations = 200;

	/** 每次迭代挪动多少（0~1） */
	float StepScale = 0.15f;
};
