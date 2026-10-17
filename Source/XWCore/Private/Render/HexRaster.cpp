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

} // namespace XWHexRaster
