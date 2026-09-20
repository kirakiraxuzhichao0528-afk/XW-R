// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/HexRaster.h"

#include "Hex/HexCoords.h"

namespace XWHexRaster
{
namespace
{
	/**
	 * 尖顶六边形的几何。
	 *
	 * 宽 = 平边到平边（横向），高 = 尖到尖（纵向）= 宽 × 2/√3。
	 * 相邻两行纵向重叠 1/4，所以行距是高度的 3/4。
	 * 奇数行右移半格（odd-r）。
	 */
	struct FHexGeometry
	{
		float HexWidth = 0.0f;
		float HexHeight = 0.0f;
		float RowSpacing = 0.0f;
		float HalfW = 0.0f;
		float HalfH = 0.0f;
		float QuarterH = 0.0f;
		float EdgeSlope = 0.0f;

		explicit FHexGeometry(int32 CellPixels)
		{
			HexWidth = static_cast<float>(FMath::Max(4, CellPixels));
			HexHeight = HexWidth * 2.0f / FMath::Sqrt(3.0f);
			RowSpacing = HexHeight * 0.75f;
			HalfW = HexWidth * 0.5f;
			HalfH = HexHeight * 0.5f;
			QuarterH = HexHeight * 0.25f;
			EdgeSlope = HexHeight / (2.0f * HexWidth);
		}

		void GetCenter(int32 Col, int32 Row, float& OutX, float& OutY) const
		{
			OutX = Col * HexWidth + ((Row & 1) ? HalfW : 0.0f) + HalfW;
			OutY = Row * RowSpacing + HalfH;
		}

		/** 点是否落在以 (CenterX,CenterY) 为心的六边形内 */
		bool Contains(float PixelX, float PixelY, float CenterX, float CenterY) const
		{
			const float Dx = FMath::Abs(PixelX - CenterX);
			const float Dy = FMath::Abs(PixelY - CenterY);
			// 尖顶六边形：|x| <= W/2 且 |y| <= H/2 - (H/2W)·|x|
			return Dx <= HalfW && Dy <= HalfH - EdgeSlope * Dx;
		}
	};
}

void GetImageSize(int32 HexWidth, int32 HexHeight, int32 CellPixels,
	int32& OutImageWidth, int32& OutImageHeight)
{
	const FHexGeometry Geometry(CellPixels);
	OutImageWidth = FMath::CeilToInt(HexWidth * Geometry.HexWidth + Geometry.HalfW);
	OutImageHeight = FMath::CeilToInt((HexHeight - 1) * Geometry.RowSpacing + Geometry.HexHeight);
}

void Rasterize(int32 HexWidth, int32 HexHeight,
	const TArray<FColor>& HexColors,
	const TArray<uint8>* RiverEdges,
	int32 CellPixels,
	TArray<FColor>& OutPixels, int32& OutImageWidth, int32& OutImageHeight)
{
	OutPixels.Reset();
	OutImageWidth = 0;
	OutImageHeight = 0;

	if (HexWidth <= 0 || HexHeight <= 0 || HexColors.Num() != HexWidth * HexHeight)
	{
		return;
	}

	const FHexGeometry Geometry(CellPixels);
	GetImageSize(HexWidth, HexHeight, CellPixels, OutImageWidth, OutImageHeight);

	OutPixels.Init(FColor(15, 15, 20, 255), OutImageWidth * OutImageHeight);

	// --- 填六边形 ---
	for (int32 Row = 0; Row < HexHeight; ++Row)
	{
		for (int32 Col = 0; Col < HexWidth; ++Col)
		{
			const FColor& Color = HexColors[Row * HexWidth + Col];

			float CenterX, CenterY;
			Geometry.GetCenter(Col, Row, CenterX, CenterY);

			const int32 MinX = FMath::Max(0, FMath::FloorToInt(CenterX - Geometry.HalfW));
			const int32 MaxX = FMath::Min(OutImageWidth - 1,
				FMath::CeilToInt(CenterX + Geometry.HalfW));
			const int32 MinY = FMath::Max(0, FMath::FloorToInt(CenterY - Geometry.HalfH));
			const int32 MaxY = FMath::Min(OutImageHeight - 1,
				FMath::CeilToInt(CenterY + Geometry.HalfH));

			for (int32 Py = MinY; Py <= MaxY; ++Py)
			{
				for (int32 Px = MinX; Px <= MaxX; ++Px)
				{
					if (Geometry.Contains(Px + 0.5f, Py + 0.5f, CenterX, CenterY))
					{
						OutPixels[Py * OutImageWidth + Px] = Color;
					}
				}
			}
		}
	}

	if (RiverEdges == nullptr || RiverEdges->Num() != HexWidth * HexHeight)
	{
		return;
	}

	// --- 沿边描河 ---
	// 六个角（相对格心），自上顺时针：0上 1右上 2右下 3下 4左下 5左上
	// ⚠️ 与顶点拓扑用的是同一套角序
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f, -Geometry.HalfH),
		FVector2f(Geometry.HalfW, -Geometry.QuarterH),
		FVector2f(Geometry.HalfW, Geometry.QuarterH),
		FVector2f(0.0f, Geometry.HalfH),
		FVector2f(-Geometry.HalfW, Geometry.QuarterH),
		FVector2f(-Geometry.HalfW, -Geometry.QuarterH),
	};

	const int32 EdgeCornerPairs[HexDirectionCount][2] =
	{
		{ 1, 2 }, { 0, 1 }, { 5, 0 }, { 4, 5 }, { 3, 4 }, { 2, 3 },
	};

	const FColor RiverColor(70, 170, 235, 255);

	auto DrawLine = [&](float X0, float Y0, float X1, float Y1)
	{
		const float Length = FMath::Sqrt((X1 - X0) * (X1 - X0) + (Y1 - Y0) * (Y1 - Y0));
		const int32 Steps = FMath::Max(2, FMath::CeilToInt(Length * 2.0f));
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float T = static_cast<float>(Step) / Steps;
			const int32 Px = FMath::RoundToInt(FMath::Lerp(X0, X1, T));
			const int32 Py = FMath::RoundToInt(FMath::Lerp(Y0, Y1, T));
			for (int32 Oy = 0; Oy <= 1; ++Oy)
			{
				for (int32 Ox = 0; Ox <= 1; ++Ox)
				{
					const int32 Nx = Px + Ox;
					const int32 Ny = Py + Oy;
					if (Nx >= 0 && Nx < OutImageWidth && Ny >= 0 && Ny < OutImageHeight)
					{
						OutPixels[Ny * OutImageWidth + Nx] = RiverColor;
					}
				}
			}
		}
	};

	for (int32 Row = 0; Row < HexHeight; ++Row)
	{
		for (int32 Col = 0; Col < HexWidth; ++Col)
		{
			const uint8 Edges = (*RiverEdges)[Row * HexWidth + Col];
			if (Edges == 0) { continue; }

			float CenterX, CenterY;
			Geometry.GetCenter(Col, Row, CenterX, CenterY);

			for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
			{
				if ((Edges & (1u << DirIndex)) == 0) { continue; }
				const FVector2f& A = CornerOffsets[EdgeCornerPairs[DirIndex][0]];
				const FVector2f& B = CornerOffsets[EdgeCornerPairs[DirIndex][1]];
				DrawLine(CenterX + A.X, CenterY + A.Y, CenterX + B.X, CenterY + B.Y);
			}
		}
	}
}

int32 HexFromPixel(float PixelX, float PixelY,
	int32 HexWidth, int32 HexHeight, int32 CellPixels)
{
	if (HexWidth <= 0 || HexHeight <= 0)
	{
		return INDEX_NONE;
	}

	const FHexGeometry Geometry(CellPixels);

	// 先按行距估个大概的行号，再在它和上下相邻行里找真正包含这个点的格子。
	// 六边形错行排列，光靠除法定位会在行的交界处出错。
	const int32 ApproxRow = FMath::FloorToInt(PixelY / Geometry.RowSpacing);

	for (int32 RowOffset = -1; RowOffset <= 1; ++RowOffset)
	{
		const int32 Row = ApproxRow + RowOffset;
		if (Row < 0 || Row >= HexHeight)
		{
			continue;
		}

		const float RowOffsetX = (Row & 1) ? Geometry.HalfW : 0.0f;
		const int32 ApproxCol =
			FMath::FloorToInt((PixelX - RowOffsetX) / Geometry.HexWidth);

		for (int32 ColOffset = -1; ColOffset <= 1; ++ColOffset)
		{
			const int32 Col = ApproxCol + ColOffset;
			if (Col < 0 || Col >= HexWidth)
			{
				continue;
			}

			float CenterX, CenterY;
			Geometry.GetCenter(Col, Row, CenterX, CenterY);

			if (Geometry.Contains(PixelX, PixelY, CenterX, CenterY))
			{
				return Row * HexWidth + Col;
			}
		}
	}

	return INDEX_NONE;
}

} // namespace XWHexRaster
