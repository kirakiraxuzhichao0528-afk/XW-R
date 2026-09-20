// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 8 —— 水文（河流、湖泊、泛滥平原）
 *
 * 【顶点式，不是格式】
 *   河流挂在六边形的**边**上。若按格心到格心算汇流，再把流向上相邻的两格之间标成河，
 *   视觉上会得到一条**垂直于河谷**的虚线 —— 完全是错的。
 *
 *   所以水在**顶点**之间流动，而边天然连接两个顶点，河流自然落在边上、自然连成链。
 *   顶点方案见 FHexVertexTopology。
 *
 * 【流程】
 *   ① 顶点高度   = 相邻 3 格高度的平均
 *   ② 填洼       priority-flood，从入海口向内陆淹
 *   ③ 汇流累积   按填平后的高度降序，每个顶点把水交给最低的邻顶点
 *   ④ 河流       流量进入前 10% 的边标为河流（两侧同写）
 *   ⑤ 湖泊       被填平深度超阈值的格
 *   ⑥ 泛滥平原   临河的平地
 *
 * 【为什么必须填洼】
 *   噪声地形里到处是小坑。不填的话，河流会流进坑里就断掉，
 *   地图上全是长度三五格的断头河，一条入海的大河都没有。
 *   priority-flood 从入海口出发向内陆淹，一遍就能把所有洼地填到"恰好能溢出"的高度。
 *
 * 【产出】Context.HexRiverEdges，以及对 HexTerrain / HexFeature 的湖泊与泛滥平原修改
 */
class XWCORE_API FHydrologyPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("08_Hydrology"); }
	virtual int32 GetPassIndex() const override { return 8; }
	virtual void Execute(FMapGenContext& Context) override;
};
