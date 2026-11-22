// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FBorderParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Border 段（ER-6-10D D-6），这里只有字段与说明

	// --- 文化扩张：文明6 的 10 + 6 × n^1.3 ---
	float CultureBase;
	float CultureCoefficient;
	float CultureExponent;

	/** ⚠️ 文明6 是 5 环。本作工作范围只有 3 环，第 4、5 环目前只是领土 */
	int32 CultureMaxRadius;
};
