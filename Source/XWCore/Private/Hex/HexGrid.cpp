// Copyright Epic Games, Inc. All Rights Reserved.

#include "Hex/HexGrid.h"

FHexGrid::FHexGrid(int32 InWidth, int32 InHeight)
	: Width(InWidth)
	, Height(InHeight)
{
	check(InWidth > 0);
	check(InHeight > 0);
}

int32 FHexGrid::WrapColumn(int32 Col) const
{
	checkSlow(Width > 0);

	// C++ 的 % 对负数返回负值，所以要再加一次 Width 折正。
	// 例：Width=10, Col=-1  →  (-1 % 10 + 10) % 10 = 9
	return ((Col % Width) + Width) % Width;
}

int32 FHexGrid::ToIndex(const FHexOffset& Offset) const
{
	// 行越界 = 越过南北极，无效
	if (!IsValidRow(Offset.Row))
	{
		return INDEX_NONE;
	}

	// 列越界 = 绕了地球一圈，折回来即可
	return Offset.Row * Width + WrapColumn(Offset.Col);
}

FHexOffset FHexGrid::ToOffset(int32 Index) const
{
	// ⚠️ 非法索引是**调用方的 bug**，不是正常情况。
	//   开发期直接炸出调用栈，别静默返回左上角那格 ——
	//   那会让错误伪装成一个看起来合法的答案，症状只表现为「数字不太对」。
	check(IsValidIndex(Index));

	if (!IsValidIndex(Index))
	{
		return FHexOffset(0, 0);
	}

	return FHexOffset(Index % Width, Index / Width);
}

int32 FHexGrid::GetNeighbor(int32 Index, EHexDirection Direction) const
{
	if (!IsValidIndex(Index))
	{
		return INDEX_NONE;
	}

	// 在轴向空间里加方向向量，再转回索引。
	// 环绕与边界判定都由 ToIndex 统一处理。
	const FHexAxial Neighbor = ToAxial(Index) + XWHexCoords::GetDirectionVector(Direction);
	return ToIndex(Neighbor);
}

void FHexGrid::GetNeighbors(int32 Index, TArray<int32>& OutNeighbors) const
{
	OutNeighbors.Reset();

	if (!IsValidIndex(Index))
	{
		return;
	}

	OutNeighbors.Reserve(HexDirectionCount);

	const FHexAxial Center = ToAxial(Index);
	for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
	{
		const int32 NeighborIndex = ToIndex(Center + XWHexCoords::AxialDirections[DirIndex]);
		if (NeighborIndex != INDEX_NONE)
		{
			OutNeighbors.Add(NeighborIndex);
		}
	}
}

int32 FHexGrid::GetDistance(int32 IndexA, int32 IndexB) const
{
	// ⚠️ 同 ToOffset：非法索引是调用方的 bug，开发期直接炸。
	//
	//   ⚠️⚠️ 这里的 INDEX_NONE 与 GetNeighbor 的**不是一回事**：
	//      那个表示「地图上下边界，本来就没有邻居」，是正常结果；
	//      这个表示「你传了非法索引」。而本函数的返回值就是距离本身，
	//      -1 会直接参与比较 —— 写成 `距离 > 半径` 的地方会**放行**本该拒绝的格子。
	check(IsValidIndex(IndexA));
	check(IsValidIndex(IndexB));

	if (!IsValidIndex(IndexA) || !IsValidIndex(IndexB))
	{
		return INDEX_NONE;
	}

	const FHexAxial A = ToAxial(IndexA);
	const FHexAxial B = ToAxial(IndexB);

	// 环绕的处理：把 B 分别向左、不动、向右平移一整张地图的宽度，取最近的那个。
	//
	// 为什么平移 Width 就等价于"绕地球一圈"？
	//   axial 的 Q = Col - f(Row)，Row 不变时 Q 与 Col 只差一个常量，
	//   所以列平移 Width 就等于 Q 平移 Width。
	int32 Best = MAX_int32;
	for (int32 Shift = -1; Shift <= 1; ++Shift)
	{
		const FHexAxial Shifted(B.Q + Shift * Width, B.R);
		Best = FMath::Min(Best, XWHexCoords::AxialDistance(A, Shifted));
	}

	return Best;
}

void FHexGrid::GetRing(int32 Center, int32 Radius, TArray<int32>& OutRing) const
{
	OutRing.Reset();

	if (!IsValidIndex(Center) || Radius < 0)
	{
		return;
	}

	if (Radius == 0)
	{
		OutRing.Add(Center);
		return;
	}

	OutRing.Reserve(6 * Radius);

	// 标准环遍历：先走到某个角上，然后沿 6 条边各走 Radius 步，正好绕一圈。
	//
	// 起点选 SouthWest 方向的角（索引 4），这样接下来按 0,1,2,...,5 的顺序
	// 前进时，每条边的方向恰好与该边平行。这个"错开一位"的关系是六边形
	// 环遍历的关键，换个起点就走不出闭合的环。
	const FHexAxial CenterAxial = ToAxial(Center);
	FHexAxial Current = CenterAxial
		+ XWHexCoords::AxialDirections[static_cast<int32>(EHexDirection::SouthWest)] * Radius;

	for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
	{
		for (int32 Step = 0; Step < Radius; ++Step)
		{
			// 越出上下边界的格子直接丢弃，不中断遍历 ——
			// 环可能有一段在地图外，但剩下的部分仍然有效。
			const int32 TileIndex = ToIndex(Current);
			if (TileIndex != INDEX_NONE)
			{
				OutRing.Add(TileIndex);
			}

			Current = Current + XWHexCoords::AxialDirections[DirIndex];
		}
	}
}

void FHexGrid::GetSpiral(int32 Center, int32 Radius, TArray<int32>& OutSpiral) const
{
	OutSpiral.Reset();

	if (!IsValidIndex(Center) || Radius < 0)
	{
		return;
	}

	// 完整螺旋的格数：1 + 3 * R * (R + 1)
	OutSpiral.Reserve(1 + 3 * Radius * (Radius + 1));
	OutSpiral.Add(Center);

	TArray<int32> Ring;
	for (int32 CurrentRadius = 1; CurrentRadius <= Radius; ++CurrentRadius)
	{
		GetRing(Center, CurrentRadius, Ring);
		OutSpiral.Append(Ring);
	}
}
