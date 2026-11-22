// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPathwayDef;
struct FMovementCostParams;

/**
 * 各神的地形特色（2.0 落地 B2-10 ~ B2-13，世界构造第十四节「神的差异第二轮」；系统卡 YOG.Gods）。
 *
 * 数据在 `Pathways.csv` 的 Home* / WalkOn / WalkScope / YieldBonus / DisasterHalf 几列（`FPathwayDef`）；
 * 一个国按它主信的神（`FCivilization::PrimaryGod`）吃这位神的地形特色：
 *
 * | 项 | 规则 | 读方 |
 * | --- | --- | --- |
 * | 走路不减速 | 偏爱的地形进格按平地 | `XWMovement::GetEnterCost`（`FMovementCostParams` 的掩码，由 `FillMovement` 填） |
 * | 放开走不了的地形 | 克苏鲁的海岸与深海、哈斯塔的山；领土限制见 `EHomeWalkScope` | `XWMovement::GetMapStepCost`、`IsStandable` |
 * | 产出 +1 | 本国的城有人在偏爱的地形上工作，`YieldBonus` 那种产出 + `HomeYieldBonus` | 效果骨架 `TileYield.*`（这里是提供方） |
 * | 灾害减半 | 主信这位神的国的城，`DisasterHalf` 那种灾害的伤害 + `HomeDisasterDamagePct`（-50） | 效果骨架 `DisasterDamagePct.*`（这里是提供方；灾害结算读） |
 */
struct FPathwayHomeParams
{
	/** 在偏爱的地形工作时那种产出加多少 */
	float HomeYieldBonus = 1.0f;
	/** 偏爱地形的那种灾害伤害改多少（百分点；-50 = 减半） */
	float HomeDisasterDamagePct = -50.0f;
};

namespace XWHomeTerrain
{
	/** 这个文明主信的神的途径；没有主信、或这位神没有地形特色也照样返回（调用方看各项是不是空） */
	XWCORE_API const FPathwayDef* GetPathwayOf(const FXWWorld& World, FCivilizationHandle Civ);

	/** 移动参数里地形特色那几项：偏爱地形的掩码、放开的地形、本国领土的判断（`XWMovement::GetMovementParamsFor` 调） */
	XWCORE_API void FillMovement(const FXWWorld& World, FCivilizationHandle Civ, FMovementCostParams& Out);
}
