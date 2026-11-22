// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 打造的可调参数（数值在 `Params.csv` 的 Crafting 段） */
struct FCraftingParams
{
	/** 工匠区岗位上有熟手铁匠时，主属性加几点（装备重核 6g-1，几位熟手不叠加） */
	float AdeptSmithBonus;
	/** 凡品（普通、优秀档的安抚物打的）的料单（L9c 货物流通收拢 G8，用户定）：几件安抚物、几份战略资源、几份奇珍；完美、神话照装备表 */
	int32 CommonAppeasements = 1;
	int32 CommonStrategicUnits = 3;
	int32 CommonLuxuryUnits = 1;
};
