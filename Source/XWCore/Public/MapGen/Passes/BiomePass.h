// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 7 —— 生物群系
 *
 * 温度 × 降水 查 Whittaker 表 → 基础地形；地貌**单独撒**。
 *
 * 【Whittaker 表：地形 / 这组格子里长林子的比例】
 *
 *          干旱        半干          湿润          多雨
 *   炎热   沙漠/—     沙漠/—       平原/（雨林）  草原/（雨林）
 *   温暖   沙漠/—     平原/森林 25% 草原/森林 55%  草原/森林 65%
 *   温和   平原/—     平原/森林 25% 草原/森林 55%  草原/森林 45%
 *
 * 【沼泽】先于林子撒：在全部平地草原里成片挑，总量 = 陆地格数 × 5%。
 * 【雨林】沼泽之后撒：定额 = 陆地格数 × 8%，炎热带湿润 / 多雨的草原平原优先，不够从温暖带补。
 *   寒冷   苔原/—     苔原/森林 15% 苔原/森林 45%  苔原/森林 55%
 *   极寒   雪原/—     雪原/—       雪原/—        雪原/—
 *
 * ⚠️ 2026-09-24 改（ER-1-1）：原先地貌与地形查同一列，平地草原 100% 被林子盖满。
 *    civilopedia：草原是地形、林子是盖在上面的地貌 —— 地貌只占一部分，按噪声成片撒。
 *    比例是**本作参数**，civilopedia 不收地图脚本。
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
