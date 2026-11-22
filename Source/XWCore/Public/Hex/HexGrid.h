// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Hex/HexCoords.h"

/**
 * ============================================================================
 * FHexGrid  —— 六边形网格的拓扑
 * ============================================================================
 *
 * 只描述"格子之间的关系"，不持有任何地块内容（地形、资源等在 FWorldMap 里）。
 * 因此它是一个轻量的值对象，可随意拷贝、可并行使用。
 *
 * 【地图形状】矩形 Width × Height
 *
 * 【环绕】X 轴（列）环绕成筒状，Y 轴（行）不环绕。
 *         —— 地球是个球，但有南北极。
 *
 *         环绕对上层完全透明：ToIndex() 会自动把越界的列折回来，
 *         GetNeighbor() 在最左/最右列之间正常连通，
 *         GetDistance() 会自动取"绕过去"和"直接走"里较近的那条。
 *
 * 【索引】一维索引 Index = Row * Width + Col，取值 [0, Width*Height)。
 *         无效索引统一用 INDEX_NONE 表示（行越界时产生；列永远有效，因为会环绕）。
 *
 * 【无状态】除 Width / Height 外不持有任何状态，所有方法都是纯函数。
 *           → 天然可测试、可并行、可复现。
 * ============================================================================
 */
class XWCORE_API FHexGrid
{
public:
	FHexGrid() = default;
	FHexGrid(int32 InWidth, int32 InHeight);

	// --- 基本属性 ---------------------------------------------------------

	int32 GetWidth() const { return Width; }
	int32 GetHeight() const { return Height; }
	int32 GetTileCount() const { return Width * Height; }

	/** 网格是否已初始化为有效尺寸 */
	bool IsValid() const { return Width > 0 && Height > 0; }

	// --- 索引与坐标 -------------------------------------------------------

	/** 索引是否在 [0, TileCount) 范围内 */
	bool IsValidIndex(int32 Index) const
	{
		return Index >= 0 && Index < GetTileCount();
	}

	/** 行是否在地图内。列不检查 —— 列永远有效，因为会环绕。 */
	bool IsValidRow(int32 Row) const
	{
		return Row >= 0 && Row < Height;
	}

	/**
	 * 偏移坐标 → 一维索引。
	 * 列会自动环绕；行越界返回 INDEX_NONE。
	 */
	int32 ToIndex(const FHexOffset& Offset) const;

	/** 轴向坐标 → 一维索引。列自动环绕；行越界返回 INDEX_NONE。 */
	int32 ToIndex(const FHexAxial& Axial) const
	{
		return ToIndex(XWHexCoords::AxialToOffset(Axial));
	}

	/**
	 * 一维索引 → 偏移坐标。
	 *
	 * ⚠️ 索引必须有效。⭐ 开发期 `check` 会直接炸 —— 非法索引是调用方的 bug。
	 *    （发布版退回原行为：返回 (0,0)。）
	 */
	FHexOffset ToOffset(int32 Index) const;

	/** 一维索引 → 轴向坐标 */
	FHexAxial ToAxial(int32 Index) const
	{
		return XWHexCoords::OffsetToAxial(ToOffset(Index));
	}

	/** 把任意列号折回 [0, Width) —— 这就是"环绕"的全部实现 */
	int32 WrapColumn(int32 Col) const;

	// --- 拓扑 -------------------------------------------------------------

	/**
	 * 取某个方向的邻居。
	 * @return 邻居索引；若该方向越出上下边界则返回 INDEX_NONE。
	 */
	int32 GetNeighbor(int32 Index, EHexDirection Direction) const;

	/**
	 * 取全部有效邻居（清空并填充 OutNeighbors）。
	 * 地图内部的格子恒为 6 个；上下边界的格子会少于 6 个。
	 */
	void GetNeighbors(int32 Index, TArray<int32>& OutNeighbors) const;

	/**
	 * 两格之间的六边形距离，**考虑 X 轴环绕**。
	 * 会在「直接走」与「从左右两侧绕过去」之间取最小值。
	 *
	 * ⚠️ 两个索引都必须有效。⭐ 开发期 `check` 会直接炸。
	 *    ⚠️⚠️ 本函数的返回值**就是距离本身**，与 GetNeighbor 的 INDEX_NONE 不是一回事：
	 *       那个是「边界上本来就没有邻居」的正常结果，这个是「你传错了」。
	 *       -1 会直接参与比较，写成 `距离 > 半径` 的地方会放行本该拒绝的格子。
	 */
	int32 GetDistance(int32 IndexA, int32 IndexB) const;

	/**
	 * 取以 Center 为中心、半径恰为 Radius 的那一"环"。
	 *
	 * Radius == 0 时返回中心自身。
	 * 完整的一环有 6 * Radius 格，但越出上下边界的部分会被剔除，
	 * 因此靠近极地的格子返回数量会少于 6 * Radius。
	 */
	void GetRing(int32 Center, int32 Radius, TArray<int32>& OutRing) const;

	/**
	 * 从中心向外螺旋展开，包含第 0 环（中心）到第 Radius 环的全部格子。
	 *
	 * 完整的螺旋有 1 + 3 * Radius * (Radius + 1) 格：
	 *   Radius=1 →  7      Radius=2 → 19      Radius=3 → 37
	 *
	 * ★ Radius=3 的 37 格 = 城市中心 1 格 + 可工作的 36 格，即城市的工作范围。
	 */
	void GetSpiral(int32 Center, int32 Radius, TArray<int32>& OutSpiral) const;

private:
	int32 Width = 0;
	int32 Height = 0;
};
