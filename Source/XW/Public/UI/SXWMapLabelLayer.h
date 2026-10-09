// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Layout/SlateRect.h"
#include "Widgets/SLeafWidget.h"

class AXWMapRenderer;
class FXWWorld;

/** 一条飘字（玩家介入 A-6c）：在那一格上方往上飘、淡出 */
struct FXWFloatText
{
	int32 Tile = INDEX_NONE;
	FString Text;
	FLinearColor Color = FLinearColor::White;
	double Start = 0.0;
};

/** 地图上的字要画什么（由 PlayerController 持有） */
struct FXWMapLabels
{
	/** 横幅、倒计时、飘字按谁的眼睛看（犹格文明；没有就不画别国城、不画别人的倒计时和飘字） */
	FCivilizationHandle Viewer;
	TArray<FXWFloatText> Floats;
	FCityHandle SelectedCity;
	/** 画的时候记下每块横幅在本地坐标里的位置（点横幅选城用） */
	mutable TArray<TPair<FCityHandle, FSlateRect>> BannerRects;
};

/**
 * 地图文字层（玩家介入 A-6c）：城市横幅、倒下的人头顶倒计时、飘字。屏幕叠加、鼠标穿透（点横幅由宿主按 `BannerRects` 判断）。
 *
 * | 画什么 | 规则 |
 * | --- | --- |
 * | 横幅 | 本国的城，加看见过市中心的别国城（用户 2026-10-09 定甲）。本国写人口、城名、在建项目和还要几回合、进度条；别国写人口、城名，左边一条文明色。选中的城描金边。拉得太远不画 |
 * | 倒计时 | 倒下的人（犹格文明正看得见的格上）头顶「倒下 · 还剩 n 回合」 |
 * | 飘字 | 宿主塞进来的每一条：往上飘 40 像素、1.5 秒淡出 |
 */
class XW_API SXWMapLabelLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SXWMapLabelLayer) {}
		SLATE_ARGUMENT(TFunction<AXWMapRenderer*()>, RendererGetter)
		SLATE_ARGUMENT(TFunction<const FXWWorld*()>, WorldGetter)
		SLATE_ARGUMENT(TSharedPtr<const FXWMapLabels>, Labels)
	SLATE_END_ARGS()

	/** 飘多久（秒） */
	static constexpr double FloatSeconds = 1.5;

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	TFunction<AXWMapRenderer*()> RendererGetter;
	TFunction<const FXWWorld*()> WorldGetter;
	TSharedPtr<const FXWMapLabels> Labels;
	/** 本国城的生产力（每 0.5 秒重算一次） */
	mutable TMap<FCityHandle, float> CachedProduction;
	mutable double CachedAt = -1.0;
};
