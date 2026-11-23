// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenDebugImage.h"

#include "MapGen/MapGenContext.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace XWMapGenDebug
{
namespace
{
	FDebugColor LerpColor(const FDebugColor& A, const FDebugColor& B, float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		auto Mix = [T](uint8 X, uint8 Y)
		{
			return static_cast<uint8>(FMath::RoundToInt(
				FMath::Lerp(static_cast<float>(X), static_cast<float>(Y), T)));
		};
		return FDebugColor(Mix(A.R, B.R), Mix(A.G, B.G), Mix(A.B, B.B));
	}

	FDebugColor SampleRamp(const FDebugColor* Ramp, int32 RampSize, float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		const float Scaled = T * (RampSize - 1);
		const int32 Low = FMath::Clamp(FMath::FloorToInt(Scaled), 0, RampSize - 1);
		const int32 High = FMath::Clamp(Low + 1, 0, RampSize - 1);
		return LerpColor(Ramp[Low], Ramp[High], Scaled - Low);
	}

	FDebugColor HashColor(int32 Index, uint8 Floor = 70)
	{
		if (Index < 0)
		{
			return FDebugColor(20, 30, 60);
		}
		const uint32 Hash = static_cast<uint32>(Index) * 2654435761u;
		const uint8 Range = 255 - Floor;
		return FDebugColor(
			static_cast<uint8>(Floor + ((Hash >> 0) & 0xFF) * Range / 255),
			static_cast<uint8>(Floor + ((Hash >> 8) & 0xFF) * Range / 255),
			static_cast<uint8>(Floor + ((Hash >> 16) & 0xFF) * Range / 255));
	}

	// --- 各种色标 ---
	const FDebugColor TemperatureRamp[] =
	{
		FDebugColor(30,  40, 130), FDebugColor(40, 150, 190), FDebugColor(70, 180, 100),
		FDebugColor(230, 210, 80), FDebugColor(210,  60,  40),
	};
	const FDebugColor RainfallRamp[] =
	{
		FDebugColor(200, 170, 110), FDebugColor(180, 190, 90), FDebugColor(90, 180, 90),
		FDebugColor(40, 130, 150), FDebugColor(20,  50, 140),
	};
	const FDebugColor OceanRamp[] =
	{
		FDebugColor(8, 20, 70), FDebugColor(20, 60, 140), FDebugColor(60, 130, 200),
	};
	const FDebugColor LandRamp[] =
	{
		FDebugColor(50, 120, 60), FDebugColor(120, 160, 70), FDebugColor(190, 180, 110),
		FDebugColor(140, 110, 80), FDebugColor(245, 245, 245),
	};

	// -----------------------------------------------------------------
	// 标量场 → 像素
	// -----------------------------------------------------------------
	void FieldToGrayscale(const FScalarField& Field, TArray<FDebugColor>& Out)
	{
		float MinValue, MaxValue;
		Field.GetRange(MinValue, MaxValue);
		const float Range = FMath::Max(MaxValue - MinValue, KINDA_SMALL_NUMBER);

		Out.SetNum(Field.Num());
		for (int32 Index = 0; Index < Field.Num(); ++Index)
		{
			const uint8 Level = static_cast<uint8>(FMath::Clamp(
				FMath::RoundToInt((Field[Index] - MinValue) / Range * 255.0f), 0, 255));
			Out[Index] = FDebugColor(Level, Level, Level);
		}
	}

	/** 双极：负→蓝，零→黑，正→红。用绝对值最大值做对称归一化，零点恒在正中 */
	void FieldToDivergent(const FScalarField& Field, TArray<FDebugColor>& Out)
	{
		float MinValue, MaxValue;
		Field.GetRange(MinValue, MaxValue);
		const float Extent = FMath::Max(
			FMath::Max(FMath::Abs(MinValue), FMath::Abs(MaxValue)), KINDA_SMALL_NUMBER);

		Out.SetNum(Field.Num());
		for (int32 Index = 0; Index < Field.Num(); ++Index)
		{
			const float Value = Field[Index] / Extent;
			const uint8 Level = static_cast<uint8>(
				FMath::Clamp(FMath::RoundToInt(FMath::Abs(Value) * 255.0f), 0, 255));
			Out[Index] = (Value >= 0.0f)
				? FDebugColor(Level, 0, 0) : FDebugColor(0, 0, Level);
		}
	}

	void FieldToRamp(const FScalarField& Field, const FDebugColor* Ramp, int32 RampSize,
		TArray<FDebugColor>& Out)
	{
		Out.SetNum(Field.Num());
		for (int32 Index = 0; Index < Field.Num(); ++Index)
		{
			Out[Index] = SampleRamp(Ramp, RampSize, Field[Index]);
		}
	}

	void FieldToTerrainHeight(const FScalarField& Field, float SeaLevel,
		TArray<FDebugColor>& Out)
	{
		const float SeaRange = FMath::Max(SeaLevel, KINDA_SMALL_NUMBER);
		const float LandRange = FMath::Max(1.0f - SeaLevel, KINDA_SMALL_NUMBER);

		Out.SetNum(Field.Num());
		for (int32 Index = 0; Index < Field.Num(); ++Index)
		{
			const float H = Field[Index];
			Out[Index] = (H <= SeaLevel)
				? SampleRamp(OceanRamp, UE_ARRAY_COUNT(OceanRamp), H / SeaRange)
				: SampleRamp(LandRamp, UE_ARRAY_COUNT(LandRamp), (H - SeaLevel) / LandRange);
		}
	}

	// -----------------------------------------------------------------
	// 六边形网格光栅化
	// -----------------------------------------------------------------
	/** 沿边画河：每格按河流位掩码，在对应的六边形边上画一条两像素粗的线 */
	void DrawHexRiverEdges(int32 HexWidth, int32 HexHeight, const TArray<uint8>& RiverEdges,
		float HalfW, float HalfH, float QuarterH,
		TFunctionRef<void(int32, int32, float&, float&)> GetCenter,
		TArray<FDebugColor>& OutPixels, int32 OutWidth, int32 OutHeight)
	{
		// 六个角（相对格心），自上顺时针：0上 1右上 2右下 3下 4左下 5左上
		const FVector2f CornerOffsets[6] =
		{
			FVector2f(0.0f, -HalfH),    FVector2f(HalfW, -QuarterH),
			FVector2f(HalfW, QuarterH), FVector2f(0.0f, HalfH),
			FVector2f(-HalfW, QuarterH),FVector2f(-HalfW, -QuarterH),
		};
		// 每个方向的边由哪两个角围成（顺序与 EHexDirection 一致）
		const int32 EdgeCornerPairs[HexDirectionCount][2] =
		{
			{ 1, 2 }, { 0, 1 }, { 5, 0 }, { 4, 5 }, { 3, 4 }, { 2, 3 },
		};

		const FDebugColor RiverColor(70, 170, 235);

		auto DrawThickLine = [&](float X0, float Y0, float X1, float Y1)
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
						if (Nx >= 0 && Nx < OutWidth && Ny >= 0 && Ny < OutHeight)
						{
							OutPixels[Ny * OutWidth + Nx] = RiverColor;
						}
					}
				}
			}
		};

		for (int32 Row = 0; Row < HexHeight; ++Row)
		{
			for (int32 Col = 0; Col < HexWidth; ++Col)
			{
				const uint8 Edges = RiverEdges[Row * HexWidth + Col];
				if (Edges == 0) { continue; }

				float CenterX, CenterY;
				GetCenter(Col, Row, CenterX, CenterY);

				for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
				{
					if ((Edges & (1u << DirIndex)) == 0) { continue; }
					const FVector2f& A = CornerOffsets[EdgeCornerPairs[DirIndex][0]];
					const FVector2f& B = CornerOffsets[EdgeCornerPairs[DirIndex][1]];
					DrawThickLine(CenterX + A.X, CenterY + A.Y, CenterX + B.X, CenterY + B.Y);
				}
			}
		}
	}

	/**
	 * 把每格一色的数组画成真正的尖顶六边形，可选叠加沿边的河流。
	 *
	 * 画成方块糊弄不行 —— 这是唯一能看到降采样之后真实效果的方式，
	 * 而六边形的错行排列本身就会影响对地图形状的判断。
	 */
	void RasterizeHexMap(int32 HexWidth, int32 HexHeight,
		const TArray<FDebugColor>& HexColors, const TArray<uint8>* RiverEdges,
		int32 CellPixels, TArray<FDebugColor>& OutPixels, int32& OutWidth, int32& OutHeight)
	{
		CellPixels = FMath::Max(4, CellPixels);

		// 尖顶六边形：宽 = 平边到平边（横向），高 = 尖到尖 = 宽 × 2/√3
		const float HexPixelWidth = static_cast<float>(CellPixels);
		const float HexPixelHeight = HexPixelWidth * 2.0f / FMath::Sqrt(3.0f);
		// 相邻两行纵向重叠 1/4，所以行距是高度的 3/4
		const float RowSpacing = HexPixelHeight * 0.75f;

		OutWidth = FMath::CeilToInt(HexWidth * HexPixelWidth + HexPixelWidth * 0.5f);
		OutHeight = FMath::CeilToInt((HexHeight - 1) * RowSpacing + HexPixelHeight);

		OutPixels.Reset();
		OutPixels.Init(FDebugColor(15, 15, 20), OutWidth * OutHeight);

		const float HalfW = HexPixelWidth * 0.5f;
		const float HalfH = HexPixelHeight * 0.5f;
		const float QuarterH = HexPixelHeight * 0.25f;
		const float EdgeSlope = HexPixelHeight / (2.0f * HexPixelWidth);

		auto GetCenter = [&](int32 Col, int32 Row, float& OutX, float& OutY)
		{
			OutX = Col * HexPixelWidth + ((Row & 1) ? HalfW : 0.0f) + HalfW;
			OutY = Row * RowSpacing + HalfH;
		};

		for (int32 Row = 0; Row < HexHeight; ++Row)
		{
			for (int32 Col = 0; Col < HexWidth; ++Col)
			{
				const FDebugColor& Color = HexColors[Row * HexWidth + Col];
				float CenterX, CenterY;
				GetCenter(Col, Row, CenterX, CenterY);

				const int32 MinX = FMath::Max(0, FMath::FloorToInt(CenterX - HalfW));
				const int32 MaxX = FMath::Min(OutWidth - 1, FMath::CeilToInt(CenterX + HalfW));
				const int32 MinY = FMath::Max(0, FMath::FloorToInt(CenterY - HalfH));
				const int32 MaxY = FMath::Min(OutHeight - 1, FMath::CeilToInt(CenterY + HalfH));

				for (int32 Py = MinY; Py <= MaxY; ++Py)
				{
					for (int32 Px = MinX; Px <= MaxX; ++Px)
					{
						const float Dx = FMath::Abs(Px + 0.5f - CenterX);
						const float Dy = FMath::Abs(Py + 0.5f - CenterY);
						// 尖顶六边形内部：|x| <= W/2 且 |y| <= H/2 - (H/2W)·|x|
						if (Dx <= HalfW && Dy <= HalfH - EdgeSlope * Dx)
						{
							OutPixels[Py * OutWidth + Px] = Color;
						}
					}
				}
			}
		}

		if (RiverEdges == nullptr || RiverEdges->Num() != HexWidth * HexHeight)
		{
			return;
		}

		DrawHexRiverEdges(HexWidth, HexHeight, *RiverEdges, HalfW, HalfH, QuarterH, GetCenter,
			OutPixels, OutWidth, OutHeight);
	}

	// -----------------------------------------------------------------
	// 各种 hex 视图的着色
	// -----------------------------------------------------------------
	void BuildHexTerrainColors(const FMapGenContext& Context, TArray<FDebugColor>& Out)
	{
		const int32 Count = Context.GetHexTileCount();
		Out.SetNum(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float H = Context.HexHeight[Index];
			if (H <= Context.HexSeaLevel)
			{
				const float T = FMath::Clamp(
					H / FMath::Max(Context.HexSeaLevel, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
				Out[Index] = LerpColor(FDebugColor(10, 25, 80), FDebugColor(70, 140, 200), T);
			}
			else
			{
				switch (Context.HexElevation[Index])
				{
				case EElevationType::Mountains: Out[Index] = FDebugColor(225, 225, 230); break;
				case EElevationType::Hills:     Out[Index] = FDebugColor(170, 140,  85); break;
				default:                        Out[Index] = FDebugColor(75, 145,  70); break;
				}
			}
		}
	}

	void BuildHexBiomeColors(const FMapGenContext& Context, TArray<FDebugColor>& Out)
	{
		const int32 Count = Context.GetHexTileCount();
		Out.SetNum(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FDebugColor Color;
			switch (Context.HexTerrain[Index])
			{
			case ETerrainType::Ocean:     Color = FDebugColor(18,  38,  92);  break;
			case ETerrainType::Coast:     Color = FDebugColor(58, 118, 178);  break;
			case ETerrainType::Lake:      Color = FDebugColor(80, 160, 200);  break;
			case ETerrainType::Grassland: Color = FDebugColor(96, 156,  62);  break;
			case ETerrainType::Plains:    Color = FDebugColor(166, 168,  84); break;
			case ETerrainType::Desert:    Color = FDebugColor(216, 198, 130); break;
			case ETerrainType::Tundra:    Color = FDebugColor(150, 148, 124); break;
			case ETerrainType::Snow:      Color = FDebugColor(232, 234, 238); break;
			default:                      Color = FDebugColor(255,   0, 255); break;
			}

			switch (Context.HexFeature[Index])
			{
			case EFeatureType::Forest:      Color = FDebugColor(46,  92,  44); break;
			case EFeatureType::Rainforest:  Color = FDebugColor(24,  70,  34); break;
			case EFeatureType::Marsh:       Color = FDebugColor(84, 100,  56); break;
			case EFeatureType::Oasis:       Color = FDebugColor(70, 200, 160); break;
			case EFeatureType::Ice:         Color = FDebugColor(214, 228, 240); break;
			case EFeatureType::Reef:        Color = FDebugColor(70, 158, 160); break;
			case EFeatureType::Floodplains: Color = FDebugColor(126, 170,  76); break;
			case EFeatureType::Volcano:           Color = FDebugColor(170,  40,  20); break;
			case EFeatureType::VolcanicSoil:      Color = FDebugColor( 70,  52,  44); break;
			case EFeatureType::GeothermalFissure: Color = FDebugColor(230, 140,  40); break;
			default: break;
			}

			switch (Context.HexElevation[Index])
			{
			case EElevationType::Hills:
				Color = LerpColor(Color, FDebugColor(60, 45, 30), 0.30f);
				break;
			case EElevationType::Mountains:
				Color = FDebugColor(178, 174, 170);
				break;
			default: break;
			}

			Out[Index] = Color;
		}
	}

	/** 最终视图的叠加标记：资源淡黄染色，神迹洋红，起始点正红 */
	void ApplyHexFinalMarkers(const FMapGenContext& Context, int32 HexCount,
		TArray<FDebugColor>& HexColors)
	{
		// 资源：淡黄染色，不盖掉底下的地形
		if (Context.HexResource.Num() == HexCount)
		{
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (Context.HexResource[Index] != INDEX_NONE)
				{
					HexColors[Index] =
						LerpColor(HexColors[Index], FDebugColor(255, 240, 120), 0.45f);
				}
			}
		}
		// 神迹：洋红。起始点：正红
		for (int32 TileIndex : Context.LandmarkTiles)
		{
			if (HexColors.IsValidIndex(TileIndex))
			{
				HexColors[TileIndex] = FDebugColor(230, 60, 220);
			}
		}
		for (int32 TileIndex : Context.StartPositions)
		{
			if (HexColors.IsValidIndex(TileIndex))
			{
				HexColors[TileIndex] = FDebugColor(255, 40, 40);
			}
		}
	}

	/**
	 * 六边形网格视图：每格的颜色、要叠的河流、每格画几像素。
	 * 对应的数据还没生成（或不是六边形视图）时返回 false。
	 */
	bool BuildHexViewColors(const FMapGenContext& Context, EMapGenDebugView View, int32 HexCount,
		TArray<FDebugColor>& HexColors, const TArray<uint8>*& Rivers, int32& CellPixels)
	{
		switch (View)
		{
		case EMapGenDebugView::HexTerrain:
			BuildHexTerrainColors(Context, HexColors);
			break;

		case EMapGenDebugView::HexTemperature:
			HexColors.SetNum(HexCount);
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				HexColors[Index] = SampleRamp(TemperatureRamp,
					UE_ARRAY_COUNT(TemperatureRamp), Context.HexTemperature[Index]);
			}
			break;

		case EMapGenDebugView::HexRainfall:
			HexColors.SetNum(HexCount);
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				FDebugColor Color = SampleRamp(RainfallRamp,
					UE_ARRAY_COUNT(RainfallRamp), Context.HexRainfall[Index]);
				// 海洋压暗，突出陆地上的降水分布
				if (!Context.IsHexLand(Index))
				{
					Color = LerpColor(Color, FDebugColor(20, 25, 45), 0.75f);
				}
				HexColors[Index] = Color;
			}
			break;

		case EMapGenDebugView::HexContinents:
			if (Context.HexContinentId.Num() != HexCount) { return false; }
			HexColors.SetNum(HexCount);
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				HexColors[Index] = HashColor(Context.HexContinentId[Index]);
			}
			break;

		case EMapGenDebugView::HexBiome:
			if (Context.HexTerrain.Num() != HexCount) { return false; }
			BuildHexBiomeColors(Context, HexColors);
			CellPixels = 12;
			break;

		case EMapGenDebugView::HexFinal:
		{
			if (Context.HexTerrain.Num() != HexCount) { return false; }
			BuildHexBiomeColors(Context, HexColors);
			ApplyHexFinalMarkers(Context, HexCount, HexColors);

			if (Context.HexRiverEdges.Num() == HexCount)
			{
				Rivers = &Context.HexRiverEdges;
			}
			CellPixels = 14;
			break;
		}

		default:
			return false;
		}
		return true;
	}
}

// ---------------------------------------------------------------------------

const TCHAR* GetViewName(EMapGenDebugView View)
{
	switch (View)
	{
	case EMapGenDebugView::Plates:            return TEXT("01a_Plates");
	case EMapGenDebugView::BoundaryProximity: return TEXT("01b_BoundaryProximity");
	case EMapGenDebugView::Convergence:       return TEXT("01c_Convergence");
	case EMapGenDebugView::HeightRaw:         return TEXT("02a_HeightRaw");
	case EMapGenDebugView::Terrain:           return TEXT("02b_Terrain");
	case EMapGenDebugView::Temperature:       return TEXT("03_Temperature");
	case EMapGenDebugView::Wind:              return TEXT("04_Wind");
	case EMapGenDebugView::Rainfall:          return TEXT("05_Rainfall");
	case EMapGenDebugView::HexTerrain:        return TEXT("06a_HexTerrain");
	case EMapGenDebugView::HexTemperature:    return TEXT("06b_HexTemperature");
	case EMapGenDebugView::HexRainfall:       return TEXT("06c_HexRainfall");
	case EMapGenDebugView::HexContinents:     return TEXT("09_HexContinents");
	case EMapGenDebugView::HexBiome:          return TEXT("07_HexBiome");
	case EMapGenDebugView::HexFinal:          return TEXT("13_HexFinal");
	default:                                  return TEXT("Unknown");
	}
}

bool BuildViewPixels(const FMapGenContext& Context, EMapGenDebugView View,
	TArray<FDebugColor>& OutPixels, int32& OutWidth, int32& OutHeight)
{
	OutPixels.Reset();
	OutWidth = 0;
	OutHeight = 0;

	const int32 HexCount = Context.GetHexTileCount();
	const int32 HexW = Context.GetParams().HexWidth;
	const int32 HexH = Context.GetParams().HexHeight;

	// --- 高分辨率栅格上的视图 ---
	auto EmitField = [&](const FScalarField& Field, TFunctionRef<void(const FScalarField&, TArray<FDebugColor>&)> Colorize)
	{
		if (!Field.IsValid()) { return false; }
		Colorize(Field, OutPixels);
		OutWidth = Field.Width;
		OutHeight = Field.Height;
		return true;
	};

	switch (View)
	{
	case EMapGenDebugView::Plates:
	{
		if (Context.PlateId.Num() == 0) { return false; }
		OutWidth = Context.GetFieldWidth();
		OutHeight = Context.GetFieldHeight();
		OutPixels.SetNum(Context.PlateId.Num());
		for (int32 Index = 0; Index < Context.PlateId.Num(); ++Index)
		{
			OutPixels[Index] = HashColor(Context.PlateId[Index], 60);
		}
		return true;
	}

	case EMapGenDebugView::BoundaryProximity:
		return EmitField(Context.BoundaryProximity, FieldToGrayscale);

	case EMapGenDebugView::Convergence:
		return EmitField(Context.Convergence, FieldToDivergent);

	case EMapGenDebugView::HeightRaw:
		return EmitField(Context.Height, FieldToGrayscale);

	case EMapGenDebugView::Terrain:
	{
		if (!Context.Height.IsValid()) { return false; }
		FieldToTerrainHeight(Context.Height, Context.SeaLevel, OutPixels);
		OutWidth = Context.Height.Width;
		OutHeight = Context.Height.Height;
		return true;
	}

	case EMapGenDebugView::Temperature:
		return EmitField(Context.Temperature, [](const FScalarField& F, TArray<FDebugColor>& O)
		{
			FieldToRamp(F, TemperatureRamp, UE_ARRAY_COUNT(TemperatureRamp), O);
		});

	case EMapGenDebugView::Wind:
		return EmitField(Context.WindZonal, FieldToDivergent);

	case EMapGenDebugView::Rainfall:
		return EmitField(Context.Rainfall, [](const FScalarField& F, TArray<FDebugColor>& O)
		{
			FieldToRamp(F, RainfallRamp, UE_ARRAY_COUNT(RainfallRamp), O);
		});

	default:
		break;
	}

	// --- 六边形网格上的视图 ---
	if (Context.HexHeight.Num() != HexCount || HexCount == 0)
	{
		return false;
	}

	TArray<FDebugColor> HexColors;
	const TArray<uint8>* Rivers = nullptr;
	int32 CellPixels = 10;

	if (!BuildHexViewColors(Context, View, HexCount, HexColors, Rivers, CellPixels))
	{
		return false;
	}

	RasterizeHexMap(HexW, HexH, HexColors, Rivers, CellPixels,
		OutPixels, OutWidth, OutHeight);
	return true;
}

// ---------------------------------------------------------------------------

bool SaveBMP(const FString& FilePath, int32 Width, int32 Height,
	const TArray<FDebugColor>& Pixels)
{
	if (Width <= 0 || Height <= 0 || Pixels.Num() != Width * Height)
	{
		return false;
	}

	// BMP 每行的字节数必须是 4 的倍数
	const int32 RowStride = ((Width * 3) + 3) & ~3;
	const int32 PixelDataSize = RowStride * Height;
	const int32 HeaderSize = 14 + 40;
	const int32 FileSize = HeaderSize + PixelDataSize;

	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(FileSize);
	uint8* Data = Bytes.GetData();

	auto WriteU16 = [](uint8* Dst, uint16 Value)
	{
		Dst[0] = static_cast<uint8>(Value & 0xFF);
		Dst[1] = static_cast<uint8>((Value >> 8) & 0xFF);
	};
	auto WriteU32 = [](uint8* Dst, uint32 Value)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			Dst[i] = static_cast<uint8>((Value >> (i * 8)) & 0xFF);
		}
	};

	Data[0] = 'B';
	Data[1] = 'M';
	WriteU32(Data + 2, static_cast<uint32>(FileSize));
	WriteU32(Data + 10, static_cast<uint32>(HeaderSize));
	WriteU32(Data + 14, 40);
	WriteU32(Data + 18, static_cast<uint32>(Width));
	WriteU32(Data + 22, static_cast<uint32>(Height));
	WriteU16(Data + 26, 1);
	WriteU16(Data + 28, 24);
	WriteU32(Data + 34, static_cast<uint32>(PixelDataSize));

	// BMP 行序自下而上，像素按 BGR 存
	uint8* PixelBase = Data + HeaderSize;
	for (int32 Y = 0; Y < Height; ++Y)
	{
		const int32 SourceRow = Height - 1 - Y;
		uint8* DestRow = PixelBase + Y * RowStride;
		for (int32 X = 0; X < Width; ++X)
		{
			const FDebugColor& Color = Pixels[SourceRow * Width + X];
			DestRow[X * 3 + 0] = Color.B;
			DestRow[X * 3 + 1] = Color.G;
			DestRow[X * 3 + 2] = Color.R;
		}
	}

	return FFileHelper::SaveArrayToFile(Bytes, *FilePath);
}

void DumpAll(const FMapGenContext& Context, const FString& Directory)
{
	if (!Context.IsValid() || Directory.IsEmpty())
	{
		return;
	}

	const int32 Seed = Context.GetParams().Seed;
	TArray<FDebugColor> Pixels;
	int32 Width = 0;
	int32 Height = 0;

	for (int32 ViewIndex = 0; ViewIndex < static_cast<int32>(EMapGenDebugView::Num); ++ViewIndex)
	{
		const EMapGenDebugView View = static_cast<EMapGenDebugView>(ViewIndex);
		if (!BuildViewPixels(Context, View, Pixels, Width, Height))
		{
			continue;   // 该视图的数据还没生成
		}

		const FString Path = FPaths::Combine(Directory,
			FString::Printf(TEXT("Seed%d_%s.bmp"), Seed, GetViewName(View)));
		SaveBMP(Path, Width, Height, Pixels);
	}
}

} // namespace XWMapGenDebug
