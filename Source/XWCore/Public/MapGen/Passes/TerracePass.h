// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"
#include "World/TileTypes.h"

/**
 * Pass 15 —— 高度层与坡
 *
 * 有高低差的地方不能直接走，得走坡。高度层与坡在这里算，模拟与渲染读同一份。
 *
 * 【做法】
 *   1. 高度层：连续高度场量化到 0..TerraceMaxTiers（过一道高度曲线），水面 -1
 *   2. 放坡：按格子下标散列挑约 TerraceSlopeChance 的格子当「坡底」（有河的不当），
 *      它四周**正好高一层**、没有河的邻格都做成坡，低边朝向坡底；一格被多个坡底选中先到先得
 *   3. 补坡：同一块陆地上走不通的平台，在一层落差的边上补一个坡接上；先用两边都没河的边，
 *      接不上再用有河的格子（能走到比河道画面要紧）
 *   4. 孤台：补完仍接不上、不是本块陆地最大的一片、且不超过 TerraceStrandedMaxSize 格的平台，按山处理
 *
 * 不用随机流（只用散列），编号 15 不挤别的 Pass 的随机流。
 * ⚠️ 排在地质之后（地形、山、河都定了），起始点之前（起始点要避开孤台）。
 *
 * 【产出】Context.HexTerrace
 */
class XWCORE_API FTerracePass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("15_Terrace"); }
	virtual int32 GetPassIndex() const override { return 15; }
	virtual void Execute(FMapGenContext& Context) override;
};

