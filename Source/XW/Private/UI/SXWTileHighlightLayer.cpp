// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWTileHighlightLayer.h"
#include "Render/XWLambLook.h"

#include "Render/XWMapRenderer.h"
#include "UI/XWMapHighlights.h"
#include "UI/XWStyle.h"
#include "Fonts/FontMeasure.h"
#include "World/XWWorld.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"

namespace
{
	/** 高亮抬离顶面多少（世界单位），免得和地面打架 */
	constexpr float Lift = 4.0f;
	/** 超出屏幕这么多仍然画（边缘的格子不突然消失） */
	constexpr float HLScreenMargin = 200.0f;

	constexpr float HoverThickness = 1.6f;
	constexpr float SelectedThickness = 3.2f;
	constexpr float GlowThickness = 6.0f;
	/** 内发光那圈往里缩到多少 */
	constexpr float GlowInset = 0.84f;
	constexpr float RangeThickness = 2.4f;
	/** 范围里面填色的透明度 */
	constexpr float RangeFillAlpha = 0.16f;

	/** 投屏用的上下文：一帧算一次 */
	struct FHLProjector
	{
		FMatrix ViewProjection;
		FIntRect ViewRect;
		FVector2D PixelToLocal;
		FVector2D LocalSize;

		bool Project(const FVector& World, FVector2f& Out) const
		{
			FVector2D Px;
			if (!FSceneView::ProjectWorldToScreen(World, ViewRect, ViewProjection, Px)) { return false; }
			Px = XWFisheye::RenderToDisplay(Px - FVector2D(ViewRect.Min), FVector2D(ViewRect.Size())) + FVector2D(ViewRect.Min);   // 鱼眼
			Out = FVector2f(Px.X * PixelToLocal.X, Px.Y * PixelToLocal.Y);
			return true;
		}

		bool OnScreen(const FVector2f& P) const
		{
			return P.X > -HLScreenMargin && P.Y > -HLScreenMargin && P.X < LocalSize.X + HLScreenMargin && P.Y < LocalSize.Y + HLScreenMargin;
		}
	};

	/** 一格顶面投到屏幕上的格心和 6 个角；在镜头背后或离屏太远返回 false */
	bool ProjectTile(const AXWMapRenderer& Renderer, const FHLProjector& P, int32 Tile, FVector2f& OutCentre, FVector2f OutCorners[6])
	{
		FVector Corners[6];
		FVector Centre;
		if (!Renderer.GetTileTopCorners(Tile, Lift, Corners, Centre)) { return false; }
		if (!P.Project(Centre, OutCentre) || !P.OnScreen(OutCentre)) { return false; }
		for (int32 I = 0; I < 6; ++I) { if (!P.Project(Corners[I], OutCorners[I])) { return false; } }
		return true;
	}

	/** 半透明填一格（扇形 6 个三角） */
	void FillHex(TArray<FSlateVertex>& Verts, TArray<SlateIndex>& Indices, const FSlateRenderTransform& Xf,
		const FVector2f& Centre, const FVector2f Corners[6], const FColor& Color)
	{
		const SlateIndex Base = (SlateIndex)Verts.Num();
		Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, Centre, FVector2f(0.5f, 0.5f), Color));
		for (int32 I = 0; I < 6; ++I) { Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, Corners[I], FVector2f(0.5f, 0.5f), Color)); }
		for (int32 I = 0; I < 6; ++I)
		{
			Indices.Add(Base);
			Indices.Add(Base + 1 + I);
			Indices.Add(Base + 1 + (I + 1) % 6);
		}
	}

	void Outline(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FVector2f Corners[6], float Scale,
		const FVector2f& Centre, const FLinearColor& Color, float Thickness)
	{
		TArray<FVector2f> Points;
		for (int32 I = 0; I <= 6; ++I) { Points.Add(Centre + (Corners[I % 6] - Centre) * Scale); }
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
	}
}

void SXWTileHighlightLayer::Construct(const FArguments& InArgs)
{
	RendererGetter = InArgs._RendererGetter;
	WorldGetter = InArgs._WorldGetter;
	Highlights = InArgs._Highlights;
	SetVisibility(EVisibility::HitTestInvisible);   // 铺满视口：必须让鼠标穿过去
}

// 标记：描一圈，格心一块墨底小牌子写字
static void PaintMarkers(const FXWMapHighlights& H, const AXWMapRenderer* Renderer, const FHLProjector& P, const FGeometry& AllottedGeometry,
	FSlateWindowElementList& OutDrawElements, int32 LineLayer, FVector2f& Centre, FVector2f (&Corners)[6])
{
	if (H.Markers.Num() > 0)
	{
		const FSlateFontInfo Font = FXWStyle::Font(EXWFontSize::Body, /*bBold*/ true);
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FSlateBrush* Box = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		for (const FXWHighlightMarker& M : H.Markers)
		{
			if (!ProjectTile(*Renderer, P, M.Tile, Centre, Corners)) { continue; }
			Outline(OutDrawElements, LineLayer, AllottedGeometry, Corners, 1.0f, Centre, M.Color, SelectedThickness);
			if (M.Label.IsEmpty()) { continue; }
			const FVector2D TextSize = Measure->Measure(M.Label, Font);
			const FVector2f BoxSize(FMath::Max(26.0f, static_cast<float>(TextSize.X) + 12.0f), static_cast<float>(TextSize.Y) + 4.0f);
			const FVector2f BoxPos = Centre - BoxSize * 0.5f;
			FSlateDrawElement::MakeBox(OutDrawElements, LineLayer + 1, AllottedGeometry.ToPaintGeometry(BoxSize, FSlateLayoutTransform(BoxPos)), Box, ESlateDrawEffect::None, XWColors::InkPanel);
			FSlateDrawElement::MakeText(OutDrawElements, LineLayer + 2,
				AllottedGeometry.ToPaintGeometry(FVector2f(TextSize), FSlateLayoutTransform(Centre - FVector2f(TextSize) * 0.5f)),
				M.Label, Font, ESlateDrawEffect::None, M.Color);
		}
	}
}

// 路径预览：格心连线、每回合终点的小牌子、终点描边；走不到写原因
static void PaintPathPreview(const FXWMapHighlights& H, const AXWMapRenderer* Renderer, const FHLProjector& P, const FGeometry& AllottedGeometry,
	FSlateWindowElementList& OutDrawElements, int32 LineLayer, FVector2f& Centre, FVector2f (&Corners)[6])
{
	if (H.Path.Tiles.Num() > 0)
	{
		const FSlateFontInfo Font = FXWStyle::Font(EXWFontSize::Caption, /*bBold*/ true);
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FSlateBrush* Box = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		auto Label = [&](const FVector2f& At, const FString& Text, const FLinearColor& Color)
		{
			const FVector2D TextSize = Measure->Measure(Text, Font);
			const FVector2f BoxSize(FMath::Max(20.0f, static_cast<float>(TextSize.X) + 10.0f), static_cast<float>(TextSize.Y) + 4.0f);
			FSlateDrawElement::MakeBox(OutDrawElements, LineLayer + 1, AllottedGeometry.ToPaintGeometry(BoxSize, FSlateLayoutTransform(At - BoxSize * 0.5f)), Box, ESlateDrawEffect::None, XWColors::InkPanel);
			FSlateDrawElement::MakeText(OutDrawElements, LineLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(TextSize), FSlateLayoutTransform(At - FVector2f(TextSize) * 0.5f)),
				Text, Font, ESlateDrawEffect::None, Color);
		};
		TArray<FVector2f> Line;
		TArray<TPair<FVector2f, FString>> Labels;
		FVector2f EndCentre;
		FVector2f EndCorners[6];
		bool bEnd = false;
		for (int32 I = 0; I < H.Path.Tiles.Num(); ++I)
		{
			if (!ProjectTile(*Renderer, P, H.Path.Tiles[I], Centre, Corners)) { continue; }
			Line.Add(Centre);
			if (H.Path.Labels.IsValidIndex(I) && !H.Path.Labels[I].IsEmpty()) { Labels.Emplace(Centre, H.Path.Labels[I]); }
			if (I == H.Path.Tiles.Num() - 1) { EndCentre = Centre; FMemory::Memcpy(EndCorners, Corners, sizeof(Corners)); bEnd = true; }
		}
		if (Line.Num() >= 2) { FSlateDrawElement::MakeLines(OutDrawElements, LineLayer, AllottedGeometry.ToPaintGeometry(), Line, ESlateDrawEffect::None, H.Path.Color, true, 3.0f); }
		if (bEnd) { Outline(OutDrawElements, LineLayer, AllottedGeometry, EndCorners, 1.0f, EndCentre, H.Path.Color, SelectedThickness); }
		for (const TPair<FVector2f, FString>& L : Labels) { Label(L.Key, L.Value, XWHighlightColors::Selected); }
		if (bEnd && !H.Path.Note.IsEmpty()) { Label(EndCentre + FVector2f(0.0f, -28.0f), H.Path.Note, XWHighlightColors::Attack); }
	}
}

int32 SXWTileHighlightLayer::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const AXWMapRenderer* Renderer = RendererGetter ? RendererGetter() : nullptr;
	const FXWWorld* World = WorldGetter ? WorldGetter() : nullptr;
	if (!Renderer || !World || !World->IsValid() || !Highlights.IsValid() || Renderer->GetLastMapWidth() <= 0) { return LayerId; }
	const FXWMapHighlights& H = *Highlights;
	if (H.Hover == INDEX_NONE && H.Selected == INDEX_NONE && H.Ranges.Num() == 0 && H.TileFills.Num() == 0 && H.Markers.Num() == 0 && H.Path.Tiles.Num() == 0) { return LayerId; }

	// --- 相机（同产出图标层） ---
	UWorld* LevelWorld = Renderer->GetWorld();
	ULocalPlayer* LocalPlayer = LevelWorld ? LevelWorld->GetFirstLocalPlayerFromController() : nullptr;
	if (!LocalPlayer || !LocalPlayer->ViewportClient || !LocalPlayer->ViewportClient->Viewport) { return LayerId; }
	FSceneViewProjectionData Projection;
	if (!LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection)) { return LayerId; }
	const FIntPoint ViewportPx = LocalPlayer->ViewportClient->Viewport->GetSizeXY();
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (ViewportPx.X <= 0 || ViewportPx.Y <= 0 || LocalSize.X <= 0.0 || LocalSize.Y <= 0.0) { return LayerId; }
	FHLProjector P;
	P.ViewProjection = Projection.ComputeViewProjectionMatrix();
	P.ViewRect = Projection.GetConstrainedViewRect();
	P.PixelToLocal = FVector2D(LocalSize.X / ViewportPx.X, LocalSize.Y / ViewportPx.Y);
	P.LocalSize = LocalSize;

	const FSlateRenderTransform& Xf = AllottedGeometry.GetAccumulatedRenderTransform();
	const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));
	const FHexGrid& Grid = World->GetGrid();
	const int32 FillLayer = LayerId;
	const int32 LineLayer = LayerId + 1;

	// --- 填色：逐格上色 + 范围里面的淡填 ---
	TArray<FSlateVertex> Verts;
	TArray<SlateIndex> Indices;
	FVector2f Centre;
	FVector2f Corners[6];
	for (const TPair<int32, FLinearColor>& Fill : H.TileFills)
	{
		if (ProjectTile(*Renderer, P, Fill.Key, Centre, Corners)) { FillHex(Verts, Indices, Xf, Centre, Corners, Fill.Value.ToFColor(true)); }
	}
	for (const FXWHighlightRange& Range : H.Ranges)
	{
		if (!Range.bFill) { continue; }
		FLinearColor C = Range.Color;
		C.A = RangeFillAlpha;
		const FColor FillColor = C.ToFColor(true);
		for (int32 Tile : Range.Tiles)
		{
			if (ProjectTile(*Renderer, P, Tile, Centre, Corners)) { FillHex(Verts, Indices, Xf, Centre, Corners, FillColor); }
		}
	}
	if (Indices.Num() > 0) { FSlateDrawElement::MakeCustomVerts(OutDrawElements, FillLayer, White, Verts, Indices, nullptr, 0, 0); }

	// --- 范围：只画外轮廓（邻格不在这组里的边，各贴各的顶面） ---
	for (const FXWHighlightRange& Range : H.Ranges)
	{
		for (int32 Tile : Range.Tiles)
		{
			if (!ProjectTile(*Renderer, P, Tile, Centre, Corners)) { continue; }
			for (int32 Edge = 0; Edge < 6; ++Edge)
			{
				const int32 Neighbor = Grid.GetNeighbor(Tile, AXWMapRenderer::GetEdgeDirection(Edge));
				if (Neighbor != INDEX_NONE && Range.Tiles.Contains(Neighbor)) { continue; }
				TArray<FVector2f> Segment = { Corners[Edge], Corners[(Edge + 1) % 6] };
				FSlateDrawElement::MakeLines(OutDrawElements, LineLayer, AllottedGeometry.ToPaintGeometry(), MoveTemp(Segment), ESlateDrawEffect::None, Range.Color, true, Range.Thickness);
			}
		}
	}

	// --- 标记：描一圈，格心一块墨底小牌子写字（推荐城址的名次） ---
	PaintMarkers(H, Renderer, P, AllottedGeometry, OutDrawElements, LineLayer, Centre, Corners);

	// --- 路径预览：格心连线、每回合终点的小牌子、终点描边；走不到写原因 ---
	PaintPathPreview(H, Renderer, P, AllottedGeometry, OutDrawElements, LineLayer, Centre, Corners);

	// --- 悬停：淡金细描边（选中的那格不再描） ---
	if (H.Hover != INDEX_NONE && H.Hover != H.Selected && ProjectTile(*Renderer, P, H.Hover, Centre, Corners))
	{
		Outline(OutDrawElements, LineLayer, AllottedGeometry, Corners, 1.0f, Centre, XWHighlightColors::Hover, HoverThickness);
	}

	// --- 选中：金色粗描边 + 往里缩一圈的淡金（内发光） ---
	if (H.Selected != INDEX_NONE && ProjectTile(*Renderer, P, H.Selected, Centre, Corners))
	{
		FLinearColor Glow = XWHighlightColors::Selected;
		Glow.A = 0.28f;
		Outline(OutDrawElements, LineLayer, AllottedGeometry, Corners, GlowInset, Centre, Glow, GlowThickness);
		Outline(OutDrawElements, LineLayer + 1, AllottedGeometry, Corners, 1.0f, Centre, XWHighlightColors::Selected, SelectedThickness);
	}
	return LineLayer + 2;
}
