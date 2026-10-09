// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AXWMapRenderer;
class FXWWorld;
struct FXWMapHighlights;

/**
 * 地图高亮层（玩家介入 A-4b）：铺满视口、鼠标穿透，把要高亮的格子的顶面 6 个角投到屏幕上画——
 * 跟着高低差走（每格贴自己的顶面）。画法照产出图标层（`SXWTileYieldLayer`）：屏幕叠加，不挡鼠标，
 * 不做遮挡（高处的东西不会盖住它后面格子的高亮）。
 *
 * | 通道 | 画法 |
 * | --- | --- |
 * | 逐格上色 | 每格填半透明色 |
 * | 范围 | 一组格子只画最外面那圈轮廓（邻格不在组里的边），里面淡填同色 |
 * | 悬停 | 细的淡金描边 |
 * | 选中 | 金色粗描边加一圈往里缩的淡金（内发光） |
 */
class XW_API SXWTileHighlightLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTileHighlightLayer) {}
		/** 取地图渲染器（现取不存：读档 / 重开会换掉 Actor） */
		SLATE_ARGUMENT(TFunction<AXWMapRenderer*()>, RendererGetter)
		/** 取当前世界（邻格用；现取不存） */
		SLATE_ARGUMENT(TFunction<const FXWWorld*()>, WorldGetter)
		/** 要画什么（由 PlayerController 持有） */
		SLATE_ARGUMENT(TSharedPtr<const FXWMapHighlights>, Highlights)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	TFunction<AXWMapRenderer*()> RendererGetter;
	TFunction<const FXWWorld*()> WorldGetter;
	TSharedPtr<const FXWMapHighlights> Highlights;
};
