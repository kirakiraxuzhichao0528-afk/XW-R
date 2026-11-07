// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenPass.h"

/**
 * Pass 17 —— 树根（2.0 落地 B2-3、B2-4，2026-11-08；世界构造第六节）
 *
 * 理性之树的根在地图正中：一块浮空地块，比全图最高的那一层再高 `TreeRootLift` 层，
 * 四周都是两层以上的断崖——走不上去，只有会飞的（天使起）上得去。亚当囚在这里（B1）。
 *
 * 【做法】
 *   1. 中心：地图正中那一格；是水就往外 `TreeRootSearchRadius` 格内找最近的陆地，找不到就用正中那格
 *   2. 中心加 `TreeRootRadius` 圈都做成陆地（水的改成草原，高度抬到海面以上）、平地、没有地貌、没有河、不是坡
 *   3. 高度层 = 全图最高层 + `TreeRootLift`，和四周的落差都在两层以上（`FTileTerrace::CanStep` 只认一层的坡）
 *   4. 记进 `HexTreeRoot` 与 `TreeCenterTile`：资源、神迹、起始点都跳过这几格；不算「走得通的主体」
 *
 * 不用随机流。⚠️ 排在高度层与坡（15）之后：高度层的修坡、补坡、孤台都不会再碰它；在资源、神迹、起始点之前。
 *
 * 【产出】Context.HexTreeRoot、Context.TreeCenterTile
 */
class XWCORE_API FTreeRootPass : public IMapGenPass
{
public:
	virtual const TCHAR* GetName() const override { return TEXT("17_TreeRoot"); }
	virtual int32 GetPassIndex() const override { return 17; }
	virtual void Execute(FMapGenContext& Context) override;
};
