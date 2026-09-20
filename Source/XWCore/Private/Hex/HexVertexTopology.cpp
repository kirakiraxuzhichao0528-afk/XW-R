// Copyright Epic Games, Inc. All Rights Reserved.

#include "Hex/HexVertexTopology.h"

namespace
{
	using EVertexKind = FHexVertexTopology::EVertexKind;

	/**
	 * 某个格的第 i 个角，是"哪个邻居"的"北还是南"顶点。
	 *
	 * 索引与 EHexDirection 无关，是按角的位置排的（从上顺时针）：
	 *   0 上、1 右上、2 右下、3 下、4 左下、5 左上
	 *
	 * 邻居方向为 Num 表示"就是本格自己"。
	 */
	struct FCornerSource
	{
		EHexDirection Neighbor;   // Num = 本格
		EVertexKind Kind;
	};

	constexpr FCornerSource CornerSources[6] =
	{
		{ EHexDirection::Num,       EVertexKind::North },  // 0 上    = 自己的北
		{ EHexDirection::NorthEast, EVertexKind::South },  // 1 右上  = NE 的南
		{ EHexDirection::SouthEast, EVertexKind::North },  // 2 右下  = SE 的北
		{ EHexDirection::Num,       EVertexKind::South },  // 3 下    = 自己的南
		{ EHexDirection::SouthWest, EVertexKind::North },  // 4 左下  = SW 的北
		{ EHexDirection::NorthWest, EVertexKind::South },  // 5 左上  = NW 的南
	};

	/**
	 * 每个方向的边由哪两个角围成。
	 * 角按上面的编号，边的顺序对应 EHexDirection 的枚举顺序。
	 */
	struct FEdgeCorners
	{
		int32 CornerA;
		int32 CornerB;
	};

	constexpr FEdgeCorners EdgeCorners[HexDirectionCount] =
	{
		{ 1, 2 },   // East      : 右上 — 右下
		{ 0, 1 },   // NorthEast : 上   — 右上
		{ 5, 0 },   // NorthWest : 左上 — 上
		{ 4, 5 },   // West      : 左下 — 左上
		{ 3, 4 },   // SouthWest : 下   — 左下
		{ 2, 3 },   // SouthEast : 右下 — 下
	};
}

void FHexVertexTopology::Build(const FHexGrid& InGrid)
{
	Grid = InGrid;

	if (!Grid.IsValid())
	{
		VertexCount = 0;
		Links.Reset();
		LinkCounts.Reset();
		return;
	}

	VertexCount = Grid.GetTileCount() * 2;

	Links.Reset();
	Links.SetNum(VertexCount * MaxLinksPerVertex);
	LinkCounts.Reset();
	LinkCounts.Init(0, VertexCount);

	// 枚举每个格的每个方向的边，把两个端点互相登记。
	// 每条边会被两侧的格各枚举一次，所以要去重。
	for (int32 HexIndex = 0; HexIndex < Grid.GetTileCount(); ++HexIndex)
	{
		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			const EHexDirection Direction = static_cast<EHexDirection>(DirIndex);

			int32 VertexA = INDEX_NONE;
			int32 VertexB = INDEX_NONE;
			if (!GetEdgeVertices(HexIndex, Direction, VertexA, VertexB))
			{
				continue;
			}

			// 登记 A→B。去重：若已存在则跳过。
			auto AddLink = [this](int32 From, int32 To, int32 OwnerHex, EHexDirection Dir)
			{
				const int32 Base = From * MaxLinksPerVertex;
				for (int32 Slot = 0; Slot < LinkCounts[From]; ++Slot)
				{
					if (Links[Base + Slot].TargetVertex == To)
					{
						return;   // 已登记过（来自边另一侧的枚举）
					}
				}
				if (LinkCounts[From] >= MaxLinksPerVertex)
				{
					// 不该发生：一个顶点最多 3 条边
					checkNoEntry();
					return;
				}
				FVertexLink& Link = Links[Base + LinkCounts[From]];
				Link.TargetVertex = To;
				Link.HexIndex = OwnerHex;
				Link.Direction = Dir;
				++LinkCounts[From];
			};

			AddLink(VertexA, VertexB, HexIndex, Direction);
			AddLink(VertexB, VertexA, HexIndex, Direction);
		}
	}
}

bool FHexVertexTopology::GetEdgeVertices(int32 HexIndex, EHexDirection Direction,
	int32& OutVertexA, int32& OutVertexB) const
{
	OutVertexA = INDEX_NONE;
	OutVertexB = INDEX_NONE;

	if (!Grid.IsValidIndex(HexIndex) || Direction == EHexDirection::Num)
	{
		return false;
	}

	const FEdgeCorners& Corners = EdgeCorners[static_cast<int32>(Direction)];

	// 把"第 i 个角"解析成实际的顶点 id
	auto ResolveCorner = [this, HexIndex](int32 CornerIndex, int32& OutVertex) -> bool
	{
		const FCornerSource& Source = CornerSources[CornerIndex];

		int32 OwnerHex = HexIndex;
		if (Source.Neighbor != EHexDirection::Num)
		{
			OwnerHex = Grid.GetNeighbor(HexIndex, Source.Neighbor);
			if (OwnerHex == INDEX_NONE)
			{
				return false;   // 越出地图上下边界，这个角不存在
			}
		}

		OutVertex = MakeVertexId(OwnerHex, Source.Kind);
		return true;
	};

	return ResolveCorner(Corners.CornerA, OutVertexA)
		&& ResolveCorner(Corners.CornerB, OutVertexB);
}

void FHexVertexTopology::GetAdjacentHexes(int32 VertexId, TArray<int32>& OutHexes) const
{
	OutHexes.Reset();

	if (VertexId < 0 || VertexId >= VertexCount)
	{
		return;
	}

	const int32 OwnerHex = GetOwnerHex(VertexId);
	if (!Grid.IsValidIndex(OwnerHex))
	{
		return;
	}

	OutHexes.Add(OwnerHex);

	// 北顶点由 [本格, NW, NE] 共享；南顶点由 [本格, SW, SE] 共享
	const EHexDirection First = (GetVertexKind(VertexId) == EVertexKind::North)
		? EHexDirection::NorthWest : EHexDirection::SouthWest;
	const EHexDirection Second = (GetVertexKind(VertexId) == EVertexKind::North)
		? EHexDirection::NorthEast : EHexDirection::SouthEast;

	for (EHexDirection Direction : { First, Second })
	{
		const int32 Neighbor = Grid.GetNeighbor(OwnerHex, Direction);
		if (Neighbor != INDEX_NONE)
		{
			OutHexes.Add(Neighbor);
		}
	}
}
