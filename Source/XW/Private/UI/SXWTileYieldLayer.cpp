// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWTileYieldLayer.h"
#include "Render/XWLambLook.h"

#include "UI/XWStyle.h"
#include "Render/XWMapRenderer.h"

#include "World/XWWorld.h"
#include "World/WorldMap.h"
#include "World/YieldTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Vision/CivilizationKnowledge.h"

#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "SceneView.h"

#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Core/XWText.h"

namespace
{
	/** 一颗图标的边长（Slate 本地单位 ≈ 逻辑像素）。固定值，不随产出多少缩放 */
	constexpr float PipSize = 18.0f;

	/** 相邻两轴产出之间的横向间距 */
	constexpr float AxisSpacing = PipSize * 1.30f;

	/** 图标浮在地块顶面之上多少厘米（世界单位） */
	constexpr float IconWorldZOffset = 40.0f;

	/**
	 * 一格在屏幕上窄于这个宽度就整层不画 —— 拉远之后图标会糊成一片噪点。
	 * 初值是拍的，实机再调。
	 */
	constexpr float YieldMinHexScreenWidth = 46.0f;

	/** 超出屏幕这么多仍然画（免得边缘格子的图标半截被切时突然消失） */
	constexpr float ScreenMargin = 64.0f;

	/**
	 * 簇位表：1~5 颗各自的偏移，单位是 `PipSize` 的倍数，相对簇心。
	 *
	 * Civ6 那边 1~5 是美术**预先画好的五张簇图**，我们只有单符号，
	 *    所以这张表是代码替美术排的版 —— 观感与 Civ6 不会完全一样。
	 */
	const FVector2f PipOffsets[5][5] =
	{
		{ { 0.00f,  0.00f} },                                                       // 1 居中
		{ {-0.50f,  0.00f}, { 0.50f,  0.00f} },                                     // 2 左右
		{ { 0.00f, -0.42f}, {-0.50f,  0.36f}, { 0.50f,  0.36f} },                   // 3 品字
		{ {-0.50f, -0.50f}, { 0.50f, -0.50f}, {-0.50f,  0.50f}, { 0.50f,  0.50f} }, // 4 田字
		{ {-0.55f, -0.55f}, { 0.55f, -0.55f}, { 0.00f,  0.00f},
		  {-0.55f,  0.55f}, { 0.55f,  0.55f} },                                     // 5 梅花
	};
}

/** 一格在屏幕上的宽度够不够画图标（拉太远就整层不画） */
static bool IsHexWideEnough(const AXWMapRenderer* Renderer, const FIntRect& ViewRect, const FMatrix& ViewProjection, const FVector2D& PixelToLocal)
{
	const float ColumnSpacing = FMath::Sqrt(3.0f) * Renderer->HexRadius;
	const FVector ProbeA = Renderer->GetTileIconAnchor(0);
	const FVector ProbeB = ProbeA + FVector(ColumnSpacing, 0.0f, 0.0f);

	FVector2D ScreenA = FVector2D::ZeroVector;
	FVector2D ScreenB = FVector2D::ZeroVector;
	FSceneView::ProjectWorldToScreen(ProbeA, ViewRect, ViewProjection, ScreenA,
		/*bShouldCalcOutsideViewPosition*/ true);
	FSceneView::ProjectWorldToScreen(ProbeB, ViewRect, ViewProjection, ScreenB,
		/*bShouldCalcOutsideViewPosition*/ true);

	const double HexScreenWidth = FMath::Abs((ScreenB.X - ScreenA.X) * PixelToLocal.X);
	if (HexScreenWidth < YieldMinHexScreenWidth)
	{
		return false;
	}
	return true;
}

/** 一格的各轴产出：横向排开，每轴 1~5 颗图标，超过 5 叠数字 */
static void PaintTileAxes(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const FYields& Yields, const FVector2D& Centre, float AxisX,
	int32 BoxLayer, int32 TextLayer, const FSlateFontInfo& BadgeFont)
{
	for (int32 Axis = 0; Axis < static_cast<int32>(EYieldType::Num); ++Axis)
	{
		const int32 Amount = FMath::RoundToInt(Yields.Values[Axis]);
		if (Amount <= 0)
		{
			continue;
		}

		const FSlateBrush* Brush = FXWStyle::YieldIcon(Axis);
		if (!Brush)
		{
			AxisX += AxisSpacing;   // 素材缺了也要占位，否则其余轴会跟着错位
			continue;
		}

		// Civ6 的 `clampedYieldAmount`：超过 5 一律按 5 颗画
		const int32 PipCount = FMath::Min(Amount, 5);

		for (int32 Pip = 0; Pip < PipCount; ++Pip)
		{
			const FVector2f& Offset = PipOffsets[PipCount - 1][Pip];
			const FVector2f TopLeft(
				AxisX + Offset.X * PipSize - PipSize * 0.5f,
				static_cast<float>(Centre.Y) + Offset.Y * PipSize - PipSize * 0.5f);

			FSlateDrawElement::MakeBox(
				OutDrawElements, BoxLayer,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(PipSize, PipSize),
					FSlateLayoutTransform(TopLeft)),
				Brush, ESlateDrawEffect::None, FLinearColor::White);
		}

		// 6~11 叠准确数字，≥12 叠「多」（Civ6 的 `Yield_Variation_Many`）
		if (Amount > 5)
		{
			const FString Badge = (Amount > 11) ? XWText::Get(TEXT("TileYield.Many")).ToString() : FString::FromInt(Amount);

			const FVector2f BadgeTopLeft(
				AxisX + PipSize * 0.30f,
				static_cast<float>(Centre.Y) + PipSize * 0.25f);

			FSlateDrawElement::MakeText(
				OutDrawElements, TextLayer,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(PipSize * 2.0f, PipSize * 1.4f),
					FSlateLayoutTransform(BadgeTopLeft)),
				Badge, BadgeFont, ESlateDrawEffect::None, XWColors::Paper);
		}

		AxisX += AxisSpacing;
	}
}

/** 逐格画产出图标（跳过整格不画的、没有产出的、在相机背后与屏幕外的）；返回画到的最上一层 */
static int32 PaintYieldIcons(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, const AXWMapRenderer* Renderer, const FIntRect& ViewRect,
	const FMatrix& ViewProjection, const FVector2D& PixelToLocal, const FVector2D& LocalSize, int32 TileCount, const TBitArray<>& CachedTileHidden,
	const TArray<FYields>& CachedYields, int32 LayerId)
{
	const int32 BoxLayer = LayerId;
	const int32 TextLayer = LayerId + 1;
	const FSlateFontInfo BadgeFont = FXWStyle::Font(EXWFontSize::Caption, /*bBold*/ true);

	for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
	{
		if (CachedTileHidden.IsValidIndex(TileIndex) && CachedTileHidden[TileIndex])
		{
			continue;
		}

		const FYields& Yields = CachedYields[TileIndex];

		// 先数一遍要画几轴，一轴都没有就别去做投影
		int32 AxisCount = 0;
		for (int32 Axis = 0; Axis < static_cast<int32>(EYieldType::Num); ++Axis)
		{
			if (FMath::RoundToInt(Yields.Values[Axis]) > 0)
			{
				++AxisCount;
			}
		}
		if (AxisCount == 0)
		{
			continue;
		}

		FVector Anchor = Renderer->GetTileIconAnchor(TileIndex);
		Anchor.Z += IconWorldZOffset;

		FVector2D ScreenPx = FVector2D::ZeroVector;
		if (!FSceneView::ProjectWorldToScreen(Anchor, ViewRect, ViewProjection, ScreenPx))
		{
			continue;   // 在相机背后
		}
		ScreenPx = XWFisheye::RenderToDisplay(ScreenPx - FVector2D(ViewRect.Min), FVector2D(ViewRect.Size())) + FVector2D(ViewRect.Min);   // 鱼眼

		const FVector2D Centre(ScreenPx.X * PixelToLocal.X, ScreenPx.Y * PixelToLocal.Y);
		if (Centre.X < -ScreenMargin || Centre.Y < -ScreenMargin
			|| Centre.X > LocalSize.X + ScreenMargin || Centre.Y > LocalSize.Y + ScreenMargin)
		{
			continue;
		}

		// 各轴横向排开，整体以格心为中心
		float AxisX = static_cast<float>(Centre.X) - (AxisCount - 1) * AxisSpacing * 0.5f;

		PaintTileAxes(OutDrawElements, AllottedGeometry, Yields, Centre, AxisX, BoxLayer, TextLayer, BadgeFont);
	}

	return TextLayer + 1;
}


void SXWTileYieldLayer::Construct(const FArguments& InArgs)
{
	RendererGetter = InArgs._RendererGetter;
	WorldGetter = InArgs._WorldGetter;
	TurnGetter  = InArgs._TurnGetter;
	ViewpointGetter = InArgs._ViewpointGetter;

	// ⚠️ 必须让鼠标穿过去 —— 这一层铺满整个视口，
	//    不设 HitTestInvisible 的话下面的回合条、镜头拖拽全都点不到。
	SetVisibility(EVisibility::HitTestInvisible);
}

void SXWTileYieldLayer::RebuildCache(const FXWWorld& World, FCivilizationHandle Viewpoint) const
{
	const FWorldMap& Map = World.GetMap();
	const int32 TileCount = Map.GetMainGrid().GetTileCount();   // 隐藏带子不画

	const FYieldTable& Table = FYieldTable::GetPlaceholder();

	// ⚠️ 用 SetNum 而不是 SetNumUninitialized：`FYields` 带默认成员初始化，不是平凡构造
	CachedYields.SetNum(TileCount);
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		CachedYields[Index] = Table.ComputeTileYields(Map, Index);   // 含相邻神迹
	}

	// --- 哪些格整格不画 ---------------------------------------------------
	CachedTileHidden.Init(false, TileCount);

	// 区域格（市中心除外）。照 Civ6：**不分敌我**，自己的区域一样不画
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetAllDistricts(Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (!District)
			{
				continue;
			}
			if (CachedTileHidden.IsValidIndex(District->TileIndex))
			{
				CachedTileHidden[District->TileIndex] = true;
			}
		}
	}

	// --- 视野过滤 -----------------------------------------------------------
	//
	// 句柄未设 = **自由视角**，看全世界，什么都不过滤。
	// 地形的迷雾由地图迷雾（`Render/XWMapFog`，按这个文明的认知把没见过的格子画成深渊）管，这一层只管图标。
	if (Viewpoint.IsSet())
	{
		if (const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewpoint))
		{
			for (int32 Index = 0; Index < TileCount; ++Index)
			{
				if (!Knowledge->IsExplored(Index))
				{
					CachedTileHidden[Index] = true;
				}
			}
		}
		// 查不到认知记录时**不过滤** —— 宁可多显示，也别让整层莫名其妙空掉
	}
}

int32 SXWTileYieldLayer::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bShowing)
	{
		return LayerId;
	}

	AXWMapRenderer* Renderer = RendererGetter ? RendererGetter() : nullptr;
	const FXWWorld* World = WorldGetter ? WorldGetter() : nullptr;
	if (!Renderer || !World || !World->IsValid() || Renderer->GetLastMapWidth() <= 0)
	{
		return LayerId;
	}

	const int32 TileCount = World->GetMap().GetMainGrid().GetTileCount();
	if (TileCount <= 0)
	{
		return LayerId;
	}

	// --- 相机 --------------------------------------------------------------
	UWorld* LevelWorld = Renderer->GetWorld();
	ULocalPlayer* LocalPlayer = LevelWorld ? LevelWorld->GetFirstLocalPlayerFromController() : nullptr;
	if (!LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport)
	{
		return LayerId;
	}

	FSceneViewProjectionData Projection;
	if (!LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection))
	{
		return LayerId;
	}

	const FMatrix ViewProjection = Projection.ComputeViewProjectionMatrix();
	const FIntRect ViewRect = Projection.GetConstrainedViewRect();

	// 视口像素 → Slate 本地单位。这个比值**就是** DPI 缩放
	//    （本控件按 Fill 铺满视口，本地尺寸 = 视口像素 / DPI），
	//    自己量出来比去问 DPI 接口稳。
	const FIntPoint ViewportPx = LocalPlayer->ViewportClient->Viewport->GetSizeXY();
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (ViewportPx.X <= 0 || ViewportPx.Y <= 0 || LocalSize.X <= 0.0 || LocalSize.Y <= 0.0)
	{
		return LayerId;
	}
	const FVector2D PixelToLocal(LocalSize.X / ViewportPx.X, LocalSize.Y / ViewportPx.Y);

	// --- 拉太远就整层不画 ---------------------------------------------------
	//
	// 不拿相机高度当阈值，而是**直接量一格在屏幕上有多宽** ——
	//    换镜头、换视场角、换六边形半径都不用回来重调。
	// 用 0 号格当探针；斜视角下各处比例并不相同，这是个近似值。
	if (!IsHexWideEnough(Renderer, ViewRect, ViewProjection, PixelToLocal))
	{
		return LayerId;
	}

	// --- 产出缓存 -----------------------------------------------------------
	const int32 Turn = TurnGetter ? TurnGetter() : 0;
	const FCivilizationHandle Viewpoint = ViewpointGetter ? ViewpointGetter() : FCivilizationHandle();

	if (CachedWorld != World || CachedTurn != Turn
		|| CachedViewpoint != Viewpoint || CachedYields.Num() != TileCount)
	{
		RebuildCache(*World, Viewpoint);
		CachedWorld = World;
		CachedTurn = Turn;
		CachedViewpoint = Viewpoint;
	}

	// --- 画 ------------------------------------------------------------------
	return PaintYieldIcons(OutDrawElements, AllottedGeometry, Renderer, ViewRect, ViewProjection, PixelToLocal, LocalSize, TileCount, CachedTileHidden, CachedYields, LayerId);
}
