// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWTileResourceLayer.h"
#include "Render/XWLambLook.h"

#include "UI/XWStyle.h"
#include "Render/XWMapRenderer.h"

#include "World/XWWorld.h"
#include "World/WorldMap.h"
#include "World/ResourceTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Vision/CivilizationKnowledge.h"

#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "SceneView.h"

#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

namespace
{
	/** 标记的边长（Slate 本地单位） */
	constexpr float MarkerSize = 18.0f;

	/** 标记相对格心往下挪多少（本地单位）—— 让出上面的产出图标 */
	constexpr float MarkerOffsetY = 22.0f;

	/** 标记浮在地块顶面之上多少厘米（与产出层一致） */
	constexpr float ResourceIconWorldZOffset = 40.0f;

	/** 一格在屏幕上窄于这个宽度就整层不画（与产出层一致） */
	constexpr float ResourceMinHexScreenWidth = 46.0f;

	constexpr float ResourceScreenMargin = 64.0f;

	FLinearColor BackgroundOf(EResourceClass Class)
	{
		switch (Class)
		{
		case EResourceClass::Strategic:   return XWColors::Cinnabar;
		case EResourceClass::Luxury:      return XWColors::Gold;
		case EResourceClass::Appeasement: return XWColors::Ink;
		default:                          return XWColors::Paper;   // 奖励
		}
	}

	FLinearColor ForegroundOf(EResourceClass Class)
	{
		switch (Class)
		{
		case EResourceClass::Strategic:
		case EResourceClass::Appeasement:
			return XWColors::Paper;
		default:
			return XWColors::Ink;
		}
	}
}

void SXWTileResourceLayer::Construct(const FArguments& InArgs)
{
	RendererGetter = InArgs._RendererGetter;
	WorldGetter = InArgs._WorldGetter;
	TurnGetter = InArgs._TurnGetter;
	ViewpointGetter = InArgs._ViewpointGetter;

	// ⚠️ 铺满视口，必须让鼠标穿过去
	SetVisibility(EVisibility::HitTestInvisible);
}

void SXWTileResourceLayer::RebuildCache(const FXWWorld& World, FCivilizationHandle Viewpoint) const
{
	CachedMarkers.Reset();

	const FWorldMap& Map = World.GetMap();
	const int32 TileCount = Map.GetMainGrid().GetTileCount();   // 隐藏带子不画

	// 句柄未设 = 自由视角：不过滤
	const FCivilizationProgress* Viewer = nullptr;
	const FCivilizationKnowledge* Knowledge = nullptr;
	if (Viewpoint.IsSet())
	{
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(Viewpoint))
		{
			Viewer = &Civ->Progress;
		}
		Knowledge = World.GetKnowledge(Viewpoint);
	}

	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FResourceDefinition* Resource = nullptr;

		if (Knowledge && Viewer)
		{
			// 文明视角：与 AI 同一个查询——见过 + 学会认
			Resource = Knowledge->GetPerceivedResource(Index, *Viewer);
		}
		else
		{
			// 自由视角，或查不到认知记录：按真相画（宁可多显示）
			const FTile& Tile = Map.GetTile(Index);
			Resource = Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
			if (Resource && !XWResources::IsVisibleTo(*Resource, Viewer))
			{
				Resource = nullptr;
			}
		}

		if (!Resource)
		{
			continue;
		}

		CachedMarkers.Add({ Index, Resource });
	}
}

// 逐格画缓存里的资源标记：色块 + 中文名的第一个字
void SXWTileResourceLayer::PaintMarkers(AXWMapRenderer* Renderer, const FIntRect& ViewRect, const FMatrix& ViewProjection, const FVector2D& PixelToLocal, const FVector2D& LocalSize,
	const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 BoxLayer, int32 TextLayer, const FSlateBrush* Box, const FSlateFontInfo& LabelFont) const
{
	for (const FMarker& Marker : CachedMarkers)
	{
		FVector Anchor = Renderer->GetTileIconAnchor(Marker.TileIndex);
		Anchor.Z += ResourceIconWorldZOffset;

		FVector2D ScreenPx = FVector2D::ZeroVector;
		if (!FSceneView::ProjectWorldToScreen(Anchor, ViewRect, ViewProjection, ScreenPx))
		{
			continue;
		}
		ScreenPx = XWFisheye::RenderToDisplay(ScreenPx - FVector2D(ViewRect.Min), FVector2D(ViewRect.Size())) + FVector2D(ViewRect.Min);   // 鱼眼

		const FVector2D Centre(ScreenPx.X * PixelToLocal.X, ScreenPx.Y * PixelToLocal.Y + MarkerOffsetY);
		if (Centre.X < -ResourceScreenMargin || Centre.Y < -ResourceScreenMargin
			|| Centre.X > LocalSize.X + ResourceScreenMargin || Centre.Y > LocalSize.Y + ResourceScreenMargin)
		{
			continue;
		}

		const FVector2f TopLeft(static_cast<float>(Centre.X) - MarkerSize * 0.5f, static_cast<float>(Centre.Y) - MarkerSize * 0.5f);
		const EResourceClass Class = Marker.Resource->Class;

		FSlateDrawElement::MakeBox(
			OutDrawElements, BoxLayer,
			AllottedGeometry.ToPaintGeometry(FVector2f(MarkerSize, MarkerSize), FSlateLayoutTransform(TopLeft)),
			Box, ESlateDrawEffect::None, BackgroundOf(Class));

		// 中文名的第一个字
		const FString Label = Marker.Resource->DisplayName.Left(1);
		const FVector2f TextTopLeft(TopLeft.X + MarkerSize * 0.14f, TopLeft.Y - MarkerSize * 0.04f);
		FSlateDrawElement::MakeText(
			OutDrawElements, TextLayer,
			AllottedGeometry.ToPaintGeometry(FVector2f(MarkerSize, MarkerSize), FSlateLayoutTransform(TextTopLeft)),
			Label, LabelFont, ESlateDrawEffect::None, ForegroundOf(Class));
	}
}

int32 SXWTileResourceLayer::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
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

	if (World->GetMap().GetTileCount() <= 0)
	{
		return LayerId;
	}

	// --- 相机（与产出层同一套投影）----------------------------------------------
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

	const FIntPoint ViewportPx = LocalPlayer->ViewportClient->Viewport->GetSizeXY();
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (ViewportPx.X <= 0 || ViewportPx.Y <= 0 || LocalSize.X <= 0.0 || LocalSize.Y <= 0.0)
	{
		return LayerId;
	}
	const FVector2D PixelToLocal(LocalSize.X / ViewportPx.X, LocalSize.Y / ViewportPx.Y);

	// --- 拉太远就整层不画 -------------------------------------------------------
	{
		const float ColumnSpacing = FMath::Sqrt(3.0f) * Renderer->HexRadius;
		const FVector ProbeA = Renderer->GetTileIconAnchor(0);
		const FVector ProbeB = ProbeA + FVector(ColumnSpacing, 0.0f, 0.0f);

		FVector2D ScreenA = FVector2D::ZeroVector;
		FVector2D ScreenB = FVector2D::ZeroVector;
		FSceneView::ProjectWorldToScreen(ProbeA, ViewRect, ViewProjection, ScreenA, true);
		FSceneView::ProjectWorldToScreen(ProbeB, ViewRect, ViewProjection, ScreenB, true);

		if (FMath::Abs((ScreenB.X - ScreenA.X) * PixelToLocal.X) < ResourceMinHexScreenWidth)
		{
			return LayerId;
		}
	}

	// --- 缓存 ---------------------------------------------------------------
	const int32 Turn = TurnGetter ? TurnGetter() : 0;
	const FCivilizationHandle Viewpoint = ViewpointGetter ? ViewpointGetter() : FCivilizationHandle();
	if (CachedWorld != World || CachedTurn != Turn || CachedViewpoint != Viewpoint)
	{
		RebuildCache(*World, Viewpoint);
		CachedWorld = World;
		CachedTurn = Turn;
		CachedViewpoint = Viewpoint;
	}

	// --- 画 ------------------------------------------------------------------
	const int32 BoxLayer = LayerId;
	const int32 TextLayer = LayerId + 1;
	const FSlateBrush* Box = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	const FSlateFontInfo LabelFont = FXWStyle::Font(EXWFontSize::Caption, /*bBold*/ true);

	PaintMarkers(Renderer, ViewRect, ViewProjection, PixelToLocal, LocalSize, AllottedGeometry, OutDrawElements, BoxLayer, TextLayer, Box, LabelFont);

	return TextLayer + 1;
}
