// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 2 —— 高度场
 *
 * 三样东西叠加成最终高度：
 *   ① 板块基础高度  —— 大陆板块高、海洋板块低。**这是大陆能成块的根本原因**
 *   ② 构造抬升      —— 碰撞边界隆起成山链，张裂边界下陷成海沟裂谷
 *   ③ 分形噪声      —— 提供自然的细节，在 X 方向无缝环绕
 *
 * 【海平面不是参数，是反推出来的】
 *   若把海平面写成固定值，噪声一抖陆地比例就会从 20% 跳到 45%，
 *   每张图的可玩性天差地别。
 *
 *   所以改成：对全部高度排序，取使陆地占比恰为 TargetLandRatio 的那个分位数。
 *   **无论噪声怎么抖，每张图的陆地比例都稳定。**
 *
 * 【产出】Context.Height（归一化到 [0,1]）、Context.SeaLevel
 */
class XWCORE_API FHeightFieldPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("02_HeightField"); }
	virtual int32 GetPassIndex() const override { return 2; }
	virtual void Execute(FMapGenContext& Context) override;
};
