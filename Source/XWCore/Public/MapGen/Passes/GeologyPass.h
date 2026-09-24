// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 14 —— 地质：火山 · 火山土 · 地热裂缝（2026-09-24，ER-1-6）
 *
 * civilopedia「环境效应」：火山通常位于大陆边缘，休眠火山与山脉单元格相同；
 * 地热裂缝通常位于两块大陆板块之间，无法清除，科技 +1。
 *
 * 【做法】按板块边界距离（Pass 1 的 BoundaryProximity）给候选格排序，越靠边界越先放：
 *   - 火山：山脉格，间距 VolcanoMinDistance
 *   - 火山土：火山相邻的非山陆地，机率 VolcanicSoilChance
 *   - 地热裂缝：平地 / 丘陵、无地貌的陆地，间距 GeothermalMinDistance
 *
 * ⚠️ 不喷发 —— 本作没有灾害系统。
 * ⚠️ 排在水文之后（湖泊、泛滥平原已定），资源之前（资源要避开这三种地貌）。
 *
 * 【产出】Context.HexFeature
 */
class XWCORE_API FGeologyPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("14_Geology"); }
	virtual int32 GetPassIndex() const override { return 14; }
	virtual void Execute(FMapGenContext& Context) override;
};
