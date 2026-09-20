// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Hex/HexGrid.h"

/**
 * ============================================================================
 * FHexVertexTopology  —— 六边形网格的顶点与边拓扑
 * ============================================================================
 *
 * 【为什么需要顶点】
 *   河流挂在六边形的**边**上，不是格上。而汇流算法算出的是"从哪流到哪"，
 *   如果按格心到格心去算，把流向上相邻的两格之间标成河，
 *   视觉上会变成一条**垂直于河谷**的虚线 —— 完全是错的。
 *
 *   正确的模型是顶点式：水从顶点流向顶点，而**边天然连接两个顶点**。
 *   这样河流自然落在边上，也自然连成链。文明系列就是这么做的。
 *
 * 【顶点编号】
 *   每个顶点由 3 个格共享。让**每个格拥有它的北顶点与南顶点**，
 *   正好每格 2 个，不重不漏：
 *
 *       VertexId = HexIndex * 2 + (0 = 北顶点, 1 = 南顶点)
 *
 *   一个格的 6 个角：
 *       V0 上    = 自己的北顶点
 *       V1 右上  = NE 邻居的南顶点
 *       V2 右下  = SE 邻居的北顶点
 *       V3 下    = 自己的南顶点
 *       V4 左下  = SW 邻居的北顶点
 *       V5 左上  = NW 邻居的南顶点
 *
 * 【不变量】每条边恒连接一个**北顶点**与一个**南顶点**。
 *           且同一条边从两侧的格算出来，必须得到同一对顶点。
 *           两条都有单元测试守着。
 * ============================================================================
 */
class XWCORE_API FHexVertexTopology
{
public:
	/** 顶点在其所属格中的位置 */
	enum class EVertexKind : uint8
	{
		North = 0,
		South = 1,
	};

	/** 一条从某顶点出发的连接：通向哪个顶点，以及这条边是哪个格的哪个方向 */
	struct FVertexLink
	{
		int32 TargetVertex = INDEX_NONE;

		/** 这条边属于哪个格的哪个方向。标记河流时直接拿它去调 SetRiverOnEdge。 */
		int32 HexIndex = INDEX_NONE;
		EHexDirection Direction = EHexDirection::East;
	};

	/** 每个顶点最多 3 条边 */
	static constexpr int32 MaxLinksPerVertex = 3;

	void Build(const FHexGrid& InGrid);

	bool IsValid() const { return VertexCount > 0; }
	int32 GetVertexCount() const { return VertexCount; }

	static int32 MakeVertexId(int32 HexIndex, EVertexKind Kind)
	{
		return HexIndex * 2 + static_cast<int32>(Kind);
	}
	static int32 GetOwnerHex(int32 VertexId) { return VertexId / 2; }
	static EVertexKind GetVertexKind(int32 VertexId)
	{
		return static_cast<EVertexKind>(VertexId & 1);
	}

	/** 取某顶点的全部连接（0~3 条；地图上下边界处会少于 3 条） */
	TConstArrayView<FVertexLink> GetLinks(int32 VertexId) const
	{
		if (!Links.IsValidIndex(VertexId * MaxLinksPerVertex))
		{
			return {};
		}
		return TConstArrayView<FVertexLink>(
			&Links[VertexId * MaxLinksPerVertex], LinkCounts[VertexId]);
	}

	/**
	 * 取某条边的两个端点顶点。
	 * @return 是否成功（该方向越出地图上下边界时返回 false）
	 */
	bool GetEdgeVertices(int32 HexIndex, EHexDirection Direction,
		int32& OutVertexA, int32& OutVertexB) const;

	/**
	 * 取共享某顶点的全部格（最多 3 个，地图边界处更少）。
	 * 用于计算顶点高度 —— 取相邻格高度的平均。
	 */
	void GetAdjacentHexes(int32 VertexId, TArray<int32>& OutHexes) const;

private:
	FHexGrid Grid;
	int32 VertexCount = 0;

	/** 扁平存储，每个顶点固定占 MaxLinksPerVertex 个槽 */
	TArray<FVertexLink> Links;
	TArray<uint8> LinkCounts;
};
