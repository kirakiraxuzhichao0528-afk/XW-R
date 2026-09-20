// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 7 —— 生物群系
 *
 * 温度 × 降水 查 Whittaker 表 → 基础地形 + 地貌。
 *
 * 【Whittaker 表】（设计文档 L0 已确认）
 *
 *          干旱        半干        湿润        多雨
 *   炎热   沙漠/—     沙漠/—     平原/雨林   草原/雨林
 *   温暖   沙漠/—     平原/—     草原/森林   草原/森林
 *   温和   平原/—     平原/—     草原/森林   草原/森林+沼泽
 *   寒冷   苔原/—     苔原/—     苔原/森林   苔原/森林
 *   极寒   雪原/—     雪原/—     雪原/—     雪原/—
 *
 * 【温度用固定阈值，降水用分位定标后的阈值】
 *   温度的 [0,1] 有真实语义（赤道=1，极地=0），所以固定阈值直接对应纬度带。
 *   降水的绝对值是任意的，所以先按陆地分位定标过（Pass 5），再用固定阈值切档。
 *
 * 【水域】
 *   海岸  = 紧邻陆地，或深度still在大陆架范围内
 *   大洋  = 其余水域
 *   冰    = 高纬水域
 *   礁石  = 部分海岸
 *
 * 【山脉不长地貌】山上不该有森林雨林沼泽。
 *
 * 【产出】Context.HexTerrain / HexFeature
 */
class XWCORE_API FBiomePass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("07_Biome"); }
	virtual int32 GetPassIndex() const override { return 7; }
	virtual void Execute(FMapGenContext& Context) override;
};
