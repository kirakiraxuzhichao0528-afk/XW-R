// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Entity/EntityHandles.h"

class AXWMapRenderer;
class FXWWorld;
struct FResourceDefinition;

/**
 * ============================================================================
 * SXWTileResourceLayer —— 地块资源标记（叠在 3D 地图之上的一层，2026-09-26）
 * ============================================================================
 *
 * 【为什么有这一层】星位图的「资源显示」：战略资源要学会对应节点才看得见
 *    （远古：马 放牧 · 铁 冶铜）。用户定方案甲——地块产出层照旧按地图真实数据算，
 *    **另加这一层**只画看得见的资源。
 *
 * 【视角】与产出层同一个视角开关（住在 `AXWDemoPlayerController`，本层只读）：
 *
 *      自由视角（句柄未设）   画全图所有资源
 *      某个文明             只画这个文明**看得见**的资源（`XWResources::IsVisibleTo`），
 *                          且只画它探索过的格
 *
 * 【画法】还没有资源图标素材：每个资源画一块小色块 + 中文名的第一个字。
 *    色块按类别：奖励 纸色 · 战略 朱砂 · 奇珍 金 · 安抚物 墨。
 *    ⏳ 有图标素材后换成图标。与产出层共用 Y 键显隐。
 * ============================================================================
 */
class XW_API SXWTileResourceLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTileResourceLayer) {}
		SLATE_ARGUMENT(TFunction<AXWMapRenderer*()>, RendererGetter)
		SLATE_ARGUMENT(TFunction<const FXWWorld*()>, WorldGetter)
		SLATE_ARGUMENT(TFunction<int32()>, TurnGetter)
		/** 取当前视角文明。返回未设的句柄 = 自由视角 */
		SLATE_ARGUMENT(TFunction<FCivilizationHandle()>, ViewpointGetter)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void ToggleShowing() { bShowing = !bShowing; }
	bool IsShowing() const { return bShowing; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	/** 重算「哪些格画什么资源」。⚠️ 在 `OnPaint` 里调，故全是 mutable */
	void RebuildCache(const FXWWorld& World, FCivilizationHandle Viewpoint) const;

	TFunction<AXWMapRenderer*()> RendererGetter;
	TFunction<const FXWWorld*()> WorldGetter;
	TFunction<int32()> TurnGetter;
	TFunction<FCivilizationHandle()> ViewpointGetter;

	bool bShowing = false;   // 2026-11-07 用户定：同产出层，默认关

	struct FMarker
	{
		int32 TileIndex = INDEX_NONE;
		const FResourceDefinition* Resource = nullptr;
	};

	mutable const FXWWorld* CachedWorld = nullptr;
	mutable int32 CachedTurn = MIN_int32;
	mutable FCivilizationHandle CachedViewpoint;
	mutable TArray<FMarker> CachedMarkers;
};
