// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 1 —— 板块构造
 *
 * 用 Voronoi 把世界划成若干板块，给每块一个运动方向和类型（大陆 / 海洋）。
 * 再算出每格离板块边界有多近、以及该处两侧板块是相向还是相背运动。
 *
 * 【为什么从板块开始，而不是直接撒噪声】
 *   纯噪声堆出来的"大陆"是随机的团块，山脉会散落在莫名其妙的地方。
 *   而现实中大陆之所以成块，是因为**大陆板块整体就比海洋板块高**；
 *   山脉之所以成链，是因为**板块碰撞边界是一条线**。
 *
 *   先有板块，地形才有骨架。这是整条管线"按真实成因模拟"的第一步。
 *
 * 【产出】Context.PlateId / BoundaryProximity / Convergence / Plates
 */
class XWCORE_API FPlateTectonicsPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("01_PlateTectonics"); }
	virtual int32 GetPassIndex() const override { return 1; }
	virtual void Execute(FMapGenContext& Context) override;
};
