// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Hex/HexVertexTopology.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 六边形顶点拓扑的单元测试
 * ============================================================================
 *
 * 顶点方案错了，河流会全错，而且错得看不出来（只会觉得"河流走向怪怪的"）。
 * 所以这一层必须靠不变量锁死。
 * ============================================================================
 */

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexVertexTopologyTest,
	"XW.Hex.VertexTopology",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexVertexTopologyTest::RunTest(const FString& Parameters)
{
	using EVertexKind = FHexVertexTopology::EVertexKind;

	const FHexGrid Grid(20, 14);
	FHexVertexTopology Topology;
	Topology.Build(Grid);

	TestTrue(TEXT("拓扑应构建成功"), Topology.IsValid());
	TestEqual(TEXT("顶点数应为格数的两倍"),
		Topology.GetVertexCount(), Grid.GetTileCount() * 2);

	// -----------------------------------------------------------------
	// 不变量 1：同一条边从两侧的格算出来，必须是同一对顶点
	// -----------------------------------------------------------------
	// 这条是整个方案是否正确的核心检验。若不成立，说明角与邻居的对应关系写错了，
	// 河流会在格与格之间"断开"。
	// -----------------------------------------------------------------
	for (int32 HexIndex = 0; HexIndex < Grid.GetTileCount(); ++HexIndex)
	{
		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			const EHexDirection Direction = static_cast<EHexDirection>(DirIndex);
			const EHexDirection Opposite =
				static_cast<EHexDirection>((DirIndex + 3) % HexDirectionCount);

			const int32 Neighbor = Grid.GetNeighbor(HexIndex, Direction);
			if (Neighbor == INDEX_NONE)
			{
				continue;
			}

			int32 A1, B1, A2, B2;
			const bool bOk1 = Topology.GetEdgeVertices(HexIndex, Direction, A1, B1);
			const bool bOk2 = Topology.GetEdgeVertices(Neighbor, Opposite, A2, B2);

			if (!bOk1 || !bOk2)
			{
				continue;   // 靠近上下边界时某些角不存在，跳过
			}

			// 顺序可能相反，所以比较集合
			const bool bSamePair = (A1 == A2 && B1 == B2) || (A1 == B2 && B1 == A2);
			if (!bSamePair)
			{
				AddError(FString::Printf(
					TEXT("格 %d 方向 %d 的边，从两侧算出的顶点对不一致：(%d,%d) vs (%d,%d)"),
					HexIndex, DirIndex, A1, B1, A2, B2));
				return false;
			}
		}
	}

	// -----------------------------------------------------------------
	// 不变量 2：每条边恒连接一个北顶点与一个南顶点
	// -----------------------------------------------------------------
	for (int32 HexIndex = 0; HexIndex < Grid.GetTileCount(); ++HexIndex)
	{
		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			int32 A, B;
			if (!Topology.GetEdgeVertices(HexIndex,
				static_cast<EHexDirection>(DirIndex), A, B))
			{
				continue;
			}

			const bool bDifferentKind =
				FHexVertexTopology::GetVertexKind(A) != FHexVertexTopology::GetVertexKind(B);
			if (!bDifferentKind)
			{
				AddError(FString::Printf(
					TEXT("格 %d 方向 %d 的边连接了两个同类顶点（%d, %d）—— 应一北一南"),
					HexIndex, DirIndex, A, B));
				return false;
			}
		}
	}

	// -----------------------------------------------------------------
	// 不变量 3：地图内部的顶点恰有 3 条边，且连接是对称的
	// -----------------------------------------------------------------
	for (int32 VertexId = 0; VertexId < Topology.GetVertexCount(); ++VertexId)
	{
		const int32 OwnerHex = FHexVertexTopology::GetOwnerHex(VertexId);
		const FHexOffset Offset = Grid.ToOffset(OwnerHex);

		// 只检查离上下边界足够远的顶点
		const bool bInterior = (Offset.Row >= 2) && (Offset.Row < Grid.GetHeight() - 2);

		TConstArrayView<FHexVertexTopology::FVertexLink> LinkView = Topology.GetLinks(VertexId);

		if (bInterior && LinkView.Num() != 3)
		{
			AddError(FString::Printf(
				TEXT("内部顶点 %d 有 %d 条边，应为 3 条"), VertexId, LinkView.Num()));
			return false;
		}

		// 不能连到自己，不能有重复
		TSet<int32> Targets;
		for (const auto& Link : LinkView)
		{
			if (Link.TargetVertex == VertexId)
			{
				AddError(FString::Printf(TEXT("顶点 %d 连到了自己"), VertexId));
				return false;
			}
			bool bAlready = false;
			Targets.Add(Link.TargetVertex, &bAlready);
			if (bAlready)
			{
				AddError(FString::Printf(TEXT("顶点 %d 有重复的连接"), VertexId));
				return false;
			}
		}

		// 对称性：我连到你，你也必须连到我
		for (const auto& Link : LinkView)
		{
			bool bFoundBack = false;
			for (const auto& BackLink : Topology.GetLinks(Link.TargetVertex))
			{
				if (BackLink.TargetVertex == VertexId)
				{
					bFoundBack = true;
					break;
				}
			}
			if (!bFoundBack)
			{
				AddError(FString::Printf(
					TEXT("连接不对称：顶点 %d 连到 %d，但反向没有"),
					VertexId, Link.TargetVertex));
				return false;
			}
		}
	}

	// -----------------------------------------------------------------
	// 不变量 4：连接携带的 (格, 方向) 必须真的对应这条边
	// -----------------------------------------------------------------
	// 标记河流时会直接拿这个 (格, 方向) 去调 SetRiverOnEdge，
	// 所以它必须准确指向这两个顶点之间的那条边。
	// -----------------------------------------------------------------
	for (int32 VertexId = 0; VertexId < Topology.GetVertexCount(); ++VertexId)
	{
		for (const auto& Link : Topology.GetLinks(VertexId))
		{
			int32 A, B;
			if (!Topology.GetEdgeVertices(Link.HexIndex, Link.Direction, A, B))
			{
				AddError(TEXT("连接携带的 (格, 方向) 解析不出顶点对"));
				return false;
			}
			const bool bMatches =
				(A == VertexId && B == Link.TargetVertex) ||
				(B == VertexId && A == Link.TargetVertex);
			if (!bMatches)
			{
				AddError(FString::Printf(
					TEXT("顶点 %d→%d 携带的 (格 %d, 方向 %d) 实际对应的是 (%d,%d)"),
					VertexId, Link.TargetVertex, Link.HexIndex,
					(int32)Link.Direction, A, B));
				return false;
			}
		}
	}

	// -----------------------------------------------------------------
	// 不变量 5：内部顶点由恰好 3 个格共享，且每个格都确实拥有这个角
	// -----------------------------------------------------------------
	TArray<int32> AdjacentHexes;
	for (int32 VertexId = 0; VertexId < Topology.GetVertexCount(); ++VertexId)
	{
		const int32 OwnerHex = FHexVertexTopology::GetOwnerHex(VertexId);
		const FHexOffset Offset = Grid.ToOffset(OwnerHex);
		const bool bInterior = (Offset.Row >= 2) && (Offset.Row < Grid.GetHeight() - 2);

		Topology.GetAdjacentHexes(VertexId, AdjacentHexes);

		if (bInterior && AdjacentHexes.Num() != 3)
		{
			AddError(FString::Printf(
				TEXT("内部顶点 %d 由 %d 个格共享，应为 3 个"),
				VertexId, AdjacentHexes.Num()));
			return false;
		}

		TSet<int32> Unique(AdjacentHexes);
		if (Unique.Num() != AdjacentHexes.Num())
		{
			AddError(FString::Printf(TEXT("顶点 %d 的相邻格有重复"), VertexId));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
