// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Render/HexRaster.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 六边形光栅化的测试。
 *
 * ⭐ 最要紧的一条：**绘制与点击换算必须用同一套几何**。
 *   否则面板上"点哪不是哪"，而这种错位很难靠肉眼定位。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHexRasterTest,
	"XW.Render.HexRaster",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHexRasterTest::RunTest(const FString& Parameters)
{
	constexpr int32 HexWidth = 20;
	constexpr int32 HexHeight = 14;
	constexpr int32 CellPixels = 16;

	// --- 每格一个独特颜色，方便反查 ---
	TArray<FColor> Colors;
	Colors.SetNum(HexWidth * HexHeight);
	for (int32 Index = 0; Index < Colors.Num(); ++Index)
	{
		Colors[Index] = FColor(
			static_cast<uint8>(Index % 251 + 1),
			static_cast<uint8>((Index / 251) % 251 + 1),
			200, 255);
	}

	TArray<FColor> Pixels;
	int32 ImageWidth = 0;
	int32 ImageHeight = 0;
	XWHexRaster::Rasterize(HexWidth, HexHeight, Colors, nullptr,
		CellPixels, Pixels, ImageWidth, ImageHeight);

	TestTrue(TEXT("应产出像素"), Pixels.Num() > 0);
	TestEqual(TEXT("像素数应与尺寸相符"), Pixels.Num(), ImageWidth * ImageHeight);

	// GetImageSize 与 Rasterize 必须给出同一尺寸
	{
		int32 W = 0, H = 0;
		XWHexRaster::GetImageSize(HexWidth, HexHeight, CellPixels, W, H);
		TestEqual(TEXT("GetImageSize 应与实际输出一致（宽）"), W, ImageWidth);
		TestEqual(TEXT("GetImageSize 应与实际输出一致（高）"), H, ImageHeight);
	}

	// --- ★ 绘制与点击换算必须自洽 ---
	// 逐像素扫：凡是被画上了某格颜色的位置，反查回来必须是那一格。
	{
		int32 Checked = 0;
		for (int32 Py = 0; Py < ImageHeight; ++Py)
		{
			for (int32 Px = 0; Px < ImageWidth; ++Px)
			{
				const FColor& Pixel = Pixels[Py * ImageWidth + Px];
				if (Pixel == FColor(15, 15, 20, 255))
				{
					continue;   // 背景（缝隙）
				}

				// 从颜色反推格号
				const int32 ExpectedIndex = (Pixel.G - 1) * 251 + (Pixel.R - 1);

				const int32 Hit = XWHexRaster::HexFromPixel(
					Px + 0.5f, Py + 0.5f, HexWidth, HexHeight, CellPixels);

				if (Hit != ExpectedIndex)
				{
					AddError(FString::Printf(
						TEXT("★ 像素 (%d,%d) 画的是第 %d 格，但点击换算得到第 %d 格 —— 几何不自洽"),
						Px, Py, ExpectedIndex, Hit));
					return false;
				}
				++Checked;
			}
		}

		TestTrue(TEXT("应检查到足够多的像素"), Checked > 1000);
	}

	// --- 图外应返回无效 ---
	TestEqual(TEXT("负坐标应无效"),
		XWHexRaster::HexFromPixel(-10.0f, 10.0f, HexWidth, HexHeight, CellPixels),
		(int32)INDEX_NONE);
	TestEqual(TEXT("超出右边界应无效"),
		XWHexRaster::HexFromPixel(ImageWidth + 50.0f, 10.0f,
			HexWidth, HexHeight, CellPixels),
		(int32)INDEX_NONE);
	TestEqual(TEXT("超出下边界应无效"),
		XWHexRaster::HexFromPixel(10.0f, ImageHeight + 50.0f,
			HexWidth, HexHeight, CellPixels),
		(int32)INDEX_NONE);

	// --- 每一格都应该被画出来（不能有格子完全丢失） ---
	{
		TSet<int32> Painted;
		for (const FColor& Pixel : Pixels)
		{
			if (Pixel == FColor(15, 15, 20, 255))
			{
				continue;
			}
			Painted.Add((Pixel.G - 1) * 251 + (Pixel.R - 1));
		}
		TestEqual(TEXT("每一格都应被画出"), Painted.Num(), HexWidth * HexHeight);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
