// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 装备品级倍率的可调参数（数值在 `Params.csv` 的 Equipment 段） */
struct FEquipmentParams
{
	/** 按安抚物品级：普通 / 优秀 / 无暇 / 完美 / 传说 / 神话；打造时两件取平均 */
	float TierMultiplier[6];

};
