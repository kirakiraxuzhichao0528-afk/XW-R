// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Hex/HexGrid.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 六边形网格数学的单元测试
 * ============================================================================
 *
 * 网格是整个项目的地基 —— 它错一点，地图生成、寻路、相邻加成、AI 评估
 * 全都会跟着错，而且错得极难排查（表现为"地图看起来怪怪的"）。
 * 所以这一层必须靠测试锁死，不能靠肉眼。
 *
 * 运行方式：编辑器 → Tools → Session Frontend → Automation → 筛选 "XW.Hex"
 * ============================================================================
 */

namespace XWHexTest
{
	/** 测试用的标准网格：够宽，环绕测试不会和普通距离混淆 */
	static FHexGrid MakeStandardGrid() { return FHexGrid(24, 16); }

	/** 取某方向的反方向。六个方向循环排列，隔 3 位即相反。 */
	static EHexDirection Opposite(EHexDirection Direction)
	{
		return static_cast<EHexDirection>((static_cast<int32>(Direction) + 3) % HexDirectionCount);
	}
}


// ---------------------------------------------------------------------------
// 1. 坐标转换的往返恒等性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexCoordsRoundTripTest,
	"XW.Hex.CoordsRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexCoordsRoundTripTest::RunTest(const FString& Parameters)
{
	const FHexGrid Grid = XWHexTest::MakeStandardGrid();

	for (int32 Index = 0; Index < Grid.GetTileCount(); ++Index)
	{
		const FHexOffset Offset = Grid.ToOffset(Index);

		// offset → axial → offset
		const FHexAxial Axial = HexCoords::OffsetToAxial(Offset);
		const FHexOffset BackFromAxial = HexCoords::AxialToOffset(Axial);
		if (BackFromAxial != Offset)
		{
			AddError(FString::Printf(
				TEXT("offset→axial→offset 不恒等：%s → %s → %s"),
				*Offset.ToString(), *Axial.ToString(), *BackFromAxial.ToString()));
			return false;
		}

		// axial → cube → axial，并检查立方坐标的不变量 X+Y+Z==0
		const FHexCube Cube = HexCoords::AxialToCube(Axial);
		if (!Cube.IsValid())
		{
			AddError(FString::Printf(
				TEXT("立方坐标不满足 X+Y+Z==0：%s"), *Cube.ToString()));
			return false;
		}

		const FHexAxial BackFromCube = HexCoords::CubeToAxial(Cube);
		if (BackFromCube != Axial)
		{
			AddError(FString::Printf(
				TEXT("axial→cube→axial 不恒等：%s → %s → %s"),
				*Axial.ToString(), *Cube.ToString(), *BackFromCube.ToString()));
			return false;
		}

		// offset → index 也要能转回来
		if (Grid.ToIndex(Offset) != Index)
		{
			AddError(FString::Printf(
				TEXT("index→offset→index 不恒等：%d → %s → %d"),
				Index, *Offset.ToString(), Grid.ToIndex(Offset)));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 邻居：数量、对称性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexNeighborTest,
	"XW.Hex.Neighbor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexNeighborTest::RunTest(const FString& Parameters)
{
	const FHexGrid Grid = XWHexTest::MakeStandardGrid();
	TArray<int32> Neighbors;

	for (int32 Index = 0; Index < Grid.GetTileCount(); ++Index)
	{
		const FHexOffset Offset = Grid.ToOffset(Index);
		const bool bIsInterior = (Offset.Row > 0) && (Offset.Row < Grid.GetHeight() - 1);

		Grid.GetNeighbors(Index, Neighbors);

		// 地图内部（非上下边界）的格子必须恰有 6 个邻居。
		// 列方向不会缺邻居，因为 X 轴环绕。
		if (bIsInterior && Neighbors.Num() != 6)
		{
			AddError(FString::Printf(
				TEXT("内部格子 %s 的邻居数为 %d，应为 6"),
				*Offset.ToString(), Neighbors.Num()));
			return false;
		}

		// 邻居不能重复，也不能是自己
		TSet<int32> Unique(Neighbors);
		if (Unique.Num() != Neighbors.Num())
		{
			AddError(FString::Printf(TEXT("格子 %s 的邻居有重复"), *Offset.ToString()));
			return false;
		}
		if (Neighbors.Contains(Index))
		{
			AddError(FString::Printf(TEXT("格子 %s 把自己当成了邻居"), *Offset.ToString()));
			return false;
		}

		// 对称性：往某方向走一步，再往反方向走一步，必须回到原地
		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			const EHexDirection Dir = static_cast<EHexDirection>(DirIndex);
			const int32 Neighbor = Grid.GetNeighbor(Index, Dir);
			if (Neighbor == INDEX_NONE)
			{
				continue; // 越出上下边界，跳过
			}

			const int32 BackAgain = Grid.GetNeighbor(Neighbor, XWHexTest::Opposite(Dir));
			if (BackAgain != Index)
			{
				AddError(FString::Printf(
					TEXT("邻接不对称：%s 沿方向 %d 到 %d，反向走回却到了 %d"),
					*Offset.ToString(), DirIndex, Neighbor, BackAgain));
				return false;
			}
		}

		// 每个邻居的距离必须恰为 1
		for (int32 Neighbor : Neighbors)
		{
			const int32 Dist = Grid.GetDistance(Index, Neighbor);
			if (Dist != 1)
			{
				AddError(FString::Printf(
					TEXT("%s 到其邻居 %d 的距离为 %d，应为 1"),
					*Offset.ToString(), Neighbor, Dist));
				return false;
			}
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 距离：自反、对称、三角不等式
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexDistanceTest,
	"XW.Hex.Distance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexDistanceTest::RunTest(const FString& Parameters)
{
	const FHexGrid Grid = XWHexTest::MakeStandardGrid();
	const int32 TileCount = Grid.GetTileCount();

	// 自反性
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		if (Grid.GetDistance(Index, Index) != 0)
		{
			AddError(FString::Printf(TEXT("格子 %d 到自身的距离不为 0"), Index));
			return false;
		}
	}

	// 对称性与三角不等式（用固定种子抽样，保证可复现）
	FRandomStream Rand(20260829);
	for (int32 Trial = 0; Trial < 4000; ++Trial)
	{
		const int32 A = Rand.RandRange(0, TileCount - 1);
		const int32 B = Rand.RandRange(0, TileCount - 1);
		const int32 C = Rand.RandRange(0, TileCount - 1);

		const int32 AB = Grid.GetDistance(A, B);
		const int32 BA = Grid.GetDistance(B, A);
		if (AB != BA)
		{
			AddError(FString::Printf(
				TEXT("距离不对称：d(%d,%d)=%d 但 d(%d,%d)=%d"), A, B, AB, B, A, BA));
			return false;
		}

		const int32 AC = Grid.GetDistance(A, C);
		const int32 CB = Grid.GetDistance(C, B);
		if (AB > AC + CB)
		{
			AddError(FString::Printf(
				TEXT("三角不等式被破坏：d(%d,%d)=%d > d(%d,%d)+d(%d,%d)=%d"),
				A, B, AB, A, C, C, B, AC + CB));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. X 轴环绕
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexWrapTest,
	"XW.Hex.Wrap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexWrapTest::RunTest(const FString& Parameters)
{
	constexpr int32 W = 12;
	constexpr int32 H = 8;
	const FHexGrid Grid(W, H);

	// 列号折返
	TestEqual(TEXT("WrapColumn(0)"), Grid.WrapColumn(0), 0);
	TestEqual(TEXT("WrapColumn(-1) 应折到最右列"), Grid.WrapColumn(-1), W - 1);
	TestEqual(TEXT("WrapColumn(W) 应折到第 0 列"), Grid.WrapColumn(W), 0);
	TestEqual(TEXT("WrapColumn(W+3)"), Grid.WrapColumn(W + 3), 3);
	TestEqual(TEXT("WrapColumn(-W-1)"), Grid.WrapColumn(-W - 1), W - 1);

	// 每一行的最左列与最右列必须互为东西邻居
	for (int32 Row = 0; Row < H; ++Row)
	{
		const int32 Leftmost = Grid.ToIndex(FHexOffset(0, Row));
		const int32 Rightmost = Grid.ToIndex(FHexOffset(W - 1, Row));

		if (Grid.GetNeighbor(Leftmost, EHexDirection::West) != Rightmost)
		{
			AddError(FString::Printf(TEXT("第 %d 行：最左列的西邻不是最右列"), Row));
			return false;
		}
		if (Grid.GetNeighbor(Rightmost, EHexDirection::East) != Leftmost)
		{
			AddError(FString::Printf(TEXT("第 %d 行：最右列的东邻不是最左列"), Row));
			return false;
		}
		if (Grid.GetDistance(Leftmost, Rightmost) != 1)
		{
			AddError(FString::Printf(
				TEXT("第 %d 行：最左列到最右列的距离应为 1（绕过去），实为 %d"),
				Row, Grid.GetDistance(Leftmost, Rightmost)));
			return false;
		}
	}

	// 任意两格的距离都不该超过半个地图宽 + 半个地图高，否则说明没走环绕的近路
	const int32 MaxReasonable = W / 2 + H;
	for (int32 A = 0; A < Grid.GetTileCount(); ++A)
	{
		for (int32 B = 0; B < Grid.GetTileCount(); ++B)
		{
			const int32 Dist = Grid.GetDistance(A, B);
			if (Dist > MaxReasonable)
			{
				AddError(FString::Printf(
					TEXT("d(%d,%d)=%d 超过了合理上限 %d —— 环绕的近路没有生效"),
					A, B, Dist, MaxReasonable));
				return false;
			}
		}
	}

	// 上下不环绕：最上一行不能有北邻，最下一行不能有南邻
	const int32 TopTile = Grid.ToIndex(FHexOffset(5, 0));
	TestEqual(TEXT("最上行不应有 NE 邻居"),
		Grid.GetNeighbor(TopTile, EHexDirection::NorthEast), (int32)INDEX_NONE);
	TestEqual(TEXT("最上行不应有 NW 邻居"),
		Grid.GetNeighbor(TopTile, EHexDirection::NorthWest), (int32)INDEX_NONE);

	const int32 BottomTile = Grid.ToIndex(FHexOffset(5, H - 1));
	TestEqual(TEXT("最下行不应有 SE 邻居"),
		Grid.GetNeighbor(BottomTile, EHexDirection::SouthEast), (int32)INDEX_NONE);
	TestEqual(TEXT("最下行不应有 SW 邻居"),
		Grid.GetNeighbor(BottomTile, EHexDirection::SouthWest), (int32)INDEX_NONE);

	return true;
}


// ---------------------------------------------------------------------------
// 5. 环与螺旋
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexRingSpiralTest,
	"XW.Hex.RingSpiral",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexRingSpiralTest::RunTest(const FString& Parameters)
{
	const FHexGrid Grid = XWHexTest::MakeStandardGrid();

	// 挑一个离上下边界足够远的中心，这样每一环都完整不被裁剪
	const int32 Center = Grid.ToIndex(FHexOffset(12, 8));
	TArray<int32> Ring;

	// 第 0 环 = 中心自身
	Grid.GetRing(Center, 0, Ring);
	TestEqual(TEXT("第 0 环应只含中心"), Ring.Num(), 1);
	TestEqual(TEXT("第 0 环的唯一元素应是中心"), Ring[0], Center);

	for (int32 Radius = 1; Radius <= 5; ++Radius)
	{
		Grid.GetRing(Center, Radius, Ring);

		// 完整的第 N 环恰有 6N 格
		if (Ring.Num() != 6 * Radius)
		{
			AddError(FString::Printf(
				TEXT("第 %d 环有 %d 格，应为 %d 格"), Radius, Ring.Num(), 6 * Radius));
			return false;
		}

		// 环上不能有重复
		TSet<int32> Unique(Ring);
		if (Unique.Num() != Ring.Num())
		{
			AddError(FString::Printf(TEXT("第 %d 环存在重复格子"), Radius));
			return false;
		}

		// 环上每一格到中心的距离必须恰为 Radius
		for (int32 TileIndex : Ring)
		{
			const int32 Dist = Grid.GetDistance(Center, TileIndex);
			if (Dist != Radius)
			{
				AddError(FString::Printf(
					TEXT("第 %d 环上的格子 %d 到中心的距离是 %d"), Radius, TileIndex, Dist));
				return false;
			}
		}
	}

	// 螺旋的格数：1 + 3R(R+1)
	TArray<int32> Spiral;
	for (int32 Radius = 0; Radius <= 5; ++Radius)
	{
		Grid.GetSpiral(Center, Radius, Spiral);

		const int32 Expected = 1 + 3 * Radius * (Radius + 1);
		if (Spiral.Num() != Expected)
		{
			AddError(FString::Printf(
				TEXT("半径 %d 的螺旋有 %d 格，应为 %d 格"), Radius, Spiral.Num(), Expected));
			return false;
		}

		TSet<int32> Unique(Spiral);
		if (Unique.Num() != Spiral.Num())
		{
			AddError(FString::Printf(TEXT("半径 %d 的螺旋存在重复格子"), Radius));
			return false;
		}
	}

	// ★ 城市工作范围：3 环 = 37 格（中心 1 + 可工作 36）
	Grid.GetSpiral(Center, 3, Spiral);
	TestEqual(TEXT("城市工作范围（3环螺旋）应为 37 格"), Spiral.Num(), 37);

	// 靠近上边界时，环会被裁剪，但不应崩溃，且剩下的格子必须仍然有效
	const int32 PolarCenter = Grid.ToIndex(FHexOffset(12, 0));
	Grid.GetRing(PolarCenter, 3, Ring);
	if (Ring.Num() >= 18)
	{
		AddError(TEXT("极地格子的第 3 环没有被上边界裁剪"));
		return false;
	}
	for (int32 TileIndex : Ring)
	{
		if (!Grid.IsValidIndex(TileIndex))
		{
			AddError(TEXT("裁剪后的环里混入了无效索引"));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
