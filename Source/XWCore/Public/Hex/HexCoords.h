// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 六边形坐标系统  —— 尖顶六边形 (pointy-top)
 * ============================================================================
 *
 * 【朝向】尖顶：六边形的尖角朝上下，平边朝左右。
 *         因此每格的 6 个邻居方向是 E / NE / NW / W / SW / SE，
 *         不存在"正北""正南"（与文明 5/6 一致）。
 *
 *              NW  /‾\  NE
 *                 |   |
 *              W  |   |  E          ← 平边在左右，所以能直接向 E / W 走
 *                 |   |
 *              SW  \_/  SE
 *
 * 【三套坐标，各司其职】
 *
 *   FHexOffset  (Col, Row)      —— 存储用。地图是矩形 W×H，一维数组直接按行列寻址
 *   FHexAxial   (Q, R)          —— 运算用。邻接、环遍历、直线的公式最简洁
 *   FHexCube    (X, Y, Z)       —— 距离用。满足 X + Y + Z == 0，距离公式最直观
 *
 * 【偏移坐标的约定：odd-r】
 *   奇数行整体右移半格。这是尖顶六边形最常用的约定。
 *   → 因此 offset 与 axial 的转换公式依赖 Row 的奇偶性。
 *
 * 【Row 的方向】Row 递增 = 向下（向南）。所以 NE/NW 的 R 减小，SE/SW 的 R 增大。
 *
 * 【关于负数】
 *   转换公式中形如 (Row - (Row & 1)) / 2 的部分，分子恒为偶数，
 *   因此整数除法是精确的，不受 C++ 负数除法向零取整的影响。
 *   (Row & 1) 在二进制补码下对负数同样正确：-3 & 1 == 1。
 *
 * 参考：Red Blob Games, "Hexagonal Grids"
 * ============================================================================
 */


/** 六边形的 6 个邻居方向。顺序不可随意调整 —— 环遍历算法依赖它是循环相邻的。 */
enum class EHexDirection : uint8
{
	East = 0,
	NorthEast,
	NorthWest,
	West,
	SouthWest,
	SouthEast,

	Num
};

/** 方向数量，供循环使用 */
inline constexpr int32 HexDirectionCount = static_cast<int32>(EHexDirection::Num);


// ---------------------------------------------------------------------------
// FHexOffset —— 偏移坐标 (odd-r)。存储与寻址用。
// ---------------------------------------------------------------------------
struct FHexOffset
{
	int32 Col = 0;
	int32 Row = 0;

	constexpr FHexOffset() = default;
	constexpr FHexOffset(int32 InCol, int32 InRow) : Col(InCol), Row(InRow) {}

	friend constexpr bool operator==(const FHexOffset& A, const FHexOffset& B)
	{
		return A.Col == B.Col && A.Row == B.Row;
	}

	friend constexpr bool operator!=(const FHexOffset& A, const FHexOffset& B)
	{
		return !(A == B);
	}

	FString ToString() const
	{
		return FString::Printf(TEXT("(Col=%d, Row=%d)"), Col, Row);
	}
};


// ---------------------------------------------------------------------------
// FHexAxial —— 轴向坐标。邻接与环遍历运算用。
// ---------------------------------------------------------------------------
struct FHexAxial
{
	int32 Q = 0;
	int32 R = 0;

	constexpr FHexAxial() = default;
	constexpr FHexAxial(int32 InQ, int32 InR) : Q(InQ), R(InR) {}

	friend constexpr FHexAxial operator+(const FHexAxial& A, const FHexAxial& B)
	{
		return FHexAxial(A.Q + B.Q, A.R + B.R);
	}

	friend constexpr FHexAxial operator-(const FHexAxial& A, const FHexAxial& B)
	{
		return FHexAxial(A.Q - B.Q, A.R - B.R);
	}

	friend constexpr FHexAxial operator*(const FHexAxial& A, int32 Scale)
	{
		return FHexAxial(A.Q * Scale, A.R * Scale);
	}

	friend constexpr bool operator==(const FHexAxial& A, const FHexAxial& B)
	{
		return A.Q == B.Q && A.R == B.R;
	}

	friend constexpr bool operator!=(const FHexAxial& A, const FHexAxial& B)
	{
		return !(A == B);
	}

	FString ToString() const
	{
		return FString::Printf(TEXT("(Q=%d, R=%d)"), Q, R);
	}
};


// ---------------------------------------------------------------------------
// FHexCube —— 立方坐标。恒满足 X + Y + Z == 0。距离计算用。
// ---------------------------------------------------------------------------
struct FHexCube
{
	int32 X = 0;
	int32 Y = 0;
	int32 Z = 0;

	constexpr FHexCube() = default;
	constexpr FHexCube(int32 InX, int32 InY, int32 InZ) : X(InX), Y(InY), Z(InZ) {}

	/** 不变量检查：立方坐标三轴之和必须为 0 */
	constexpr bool IsValid() const { return X + Y + Z == 0; }

	friend constexpr bool operator==(const FHexCube& A, const FHexCube& B)
	{
		return A.X == B.X && A.Y == B.Y && A.Z == B.Z;
	}

	friend constexpr bool operator!=(const FHexCube& A, const FHexCube& B)
	{
		return !(A == B);
	}

	FString ToString() const
	{
		return FString::Printf(TEXT("(X=%d, Y=%d, Z=%d)"), X, Y, Z);
	}
};


// ---------------------------------------------------------------------------
// 坐标转换 —— 全部为纯函数，不依赖任何地图状态
// ---------------------------------------------------------------------------
namespace XWHexCoords
{
	/**
	 * 轴向方向向量表。索引与 EHexDirection 一一对应。
	 *
	 * ⚠️ 顺序必须保持"循环相邻"（相邻索引在几何上也是相邻方向），
	 *    因为 GetRing 的行进算法依赖这一点。
	 */
	inline constexpr FHexAxial AxialDirections[HexDirectionCount] =
	{
		FHexAxial(+1,  0),   // East
		FHexAxial(+1, -1),   // NorthEast
		FHexAxial( 0, -1),   // NorthWest
		FHexAxial(-1,  0),   // West
		FHexAxial(-1, +1),   // SouthWest
		FHexAxial( 0, +1),   // SouthEast
	};

	/** 取某个方向的轴向偏移量 */
	constexpr FHexAxial GetDirectionVector(EHexDirection Direction)
	{
		return AxialDirections[static_cast<int32>(Direction)];
	}

	/** offset (odd-r) → axial */
	constexpr FHexAxial OffsetToAxial(const FHexOffset& Offset)
	{
		// 分子 (Row - (Row & 1)) 恒为偶数，整数除法精确
		const int32 Q = Offset.Col - (Offset.Row - (Offset.Row & 1)) / 2;
		return FHexAxial(Q, Offset.Row);
	}

	/** axial → offset (odd-r) */
	constexpr FHexOffset AxialToOffset(const FHexAxial& Axial)
	{
		const int32 Col = Axial.Q + (Axial.R - (Axial.R & 1)) / 2;
		return FHexOffset(Col, Axial.R);
	}

	/** axial → cube */
	constexpr FHexCube AxialToCube(const FHexAxial& Axial)
	{
		return FHexCube(Axial.Q, -Axial.Q - Axial.R, Axial.R);
	}

	/** cube → axial */
	constexpr FHexAxial CubeToAxial(const FHexCube& Cube)
	{
		return FHexAxial(Cube.X, Cube.Z);
	}

	/**
	 * 两个轴向坐标之间的六边形距离（不考虑地图环绕）。
	 *
	 * 等价于立方坐标下的 (|dx| + |dy| + |dz|) / 2，
	 * 这里直接用轴向差展开，省掉一次转换。
	 */
	inline int32 AxialDistance(const FHexAxial& A, const FHexAxial& B)
	{
		const int32 dQ = A.Q - B.Q;
		const int32 dR = A.R - B.R;
		return (FMath::Abs(dQ) + FMath::Abs(dQ + dR) + FMath::Abs(dR)) / 2;
	}
}
