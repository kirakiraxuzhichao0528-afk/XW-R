// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Entity/EntityHandles.h"
#include "World/YieldTypes.h"   // ⚠️ 不能只前置声明：下面 TArray<FYields> 是成员，析构要完整类型

class AXWMapRenderer;
class FXWWorld;

/**
 * ============================================================================
 * SXWTileYieldLayer —— 地块产出图标（叠在 3D 地图之上的一层）
 * ============================================================================
 *
 * 【⭐ 规则照搬文明6】来源是 Civ6 的 UI 源码 `WorldView/PlotInfo.lua`
 *    里的 `GetPlotYields`，2026-09-20 逐行核过：
 *
 * ```lua
 * local clampedYieldAmount:number = yieldAmt > 5 and 5 or yieldAmt;
 * local yieldType:string = YIELD_VARIATION_MAP[row.YieldType] .. clampedYieldAmount;
 * -- Variations are used to overlay a number from 6 - 12 on top of largest yield icon (5)
 * if yieldAmt > 5 then
 *     if yieldAmt > 11 then  ... YIELD_VARIATION_MANY ...
 *     else                   ... YIELD_NUMBER_VARIATION .. yieldAmt ...
 * ```
 *
 *   0        不画
 *   1 – 5    画对应颗数的图标
 *   6 – 11   画满 5 颗，右下角叠**准确数字**
 *   ≥ 12     画满 5 颗，右下角叠「多」
 *   区域格   整格不画（⚠️ 市中心除外，且**不分敌我** —— 见下）
 *
 * 【⚠️⚠️ 「区域格不画」跟归属、视野都没有关系】
 *    Civ6 那一句是 `districtType ~= -1 and districtType ~= CITY_CENTER` 就直接
 *    `return` —— ⭐ 自己的区域一样不画。理由是区域格的产出由区域自己的 UI 呈现，
 *    不走地块产出图标这条路。⚠️ 别把它读成「看不到别人的地」。
 *
 * 【⚠️ 我们和 Civ6 照搬不了的三处】
 *    1. Civ6 的 1~5 是美术**预先画好的五张簇图**；我们只有七张单符号 PNG，
 *       所以簇位是代码排的（见 `PipOffsets`），观感与 Civ6 有差别。
 *    2. Civ6 的数字叠加是图集贴图；我们用 Slate 字体画。
 *    3. Civ6 的产出恒为整数；我们的 `FYields` 是 float，这里**四舍五入**后再分档。
 *       ⏳ 小数的准确值等悬浮详情那一步再给，现在看不到。
 *
 * 【⭐ 视角（2026-09-20 用户定：自由视角 + 各文明视角）】
 *    Civ6 不按**归属**过滤产出图标（`GetPlotYields` 里没有 owner 检查，
 *    `InitYieldIcons` 遍历全图每一格），过滤发生在透镜层按本地玩家的**视野**遮罩。
 *    我们照这个做，并按用户要求加了「自由视角」这一档：
 *
 *      自由视角（句柄未设）   不过滤，看全世界的产出
 *      某个文明             按该文明 `GetKnowledge()` 过滤掉 `Unexplored` 的格
 *
 *    ⚠️ 视角状态**不住在这里** —— 它比产出图标大，以后地形迷雾、单位可见性
 *       都要用同一个。⭐ 住在 `AXWDemoPlayerController`，本层只读。
 *
 *    ⚠️⚠️ **现在切到文明视角只有图标会消失，地形仍然全看得见。**
 *       `ApplyFog()` 全工程零调用，地图根本没有战争迷雾（挂起 旧 H-76）——
 *       ⭐ 等迷雾接进渲染，地形与图标才会一起暗下去。
 *
 * 【实现】整层只有这一个控件，几百个图标全在 `OnPaint` 里逐个 `MakeBox` 画出来，
 *    ⭐ 不是几百个子控件。产出值按回合缓存，不每帧重算。
 * ============================================================================
 */
class XW_API SXWTileYieldLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SXWTileYieldLayer) {}
		/**
		 * 取地图渲染器：格心与顶面高度都从它拿。
		 * ⚠️ 也是现取不存 —— 读档 / 重开会换掉渲染器 Actor。
		 */
		SLATE_ARGUMENT(TFunction<AXWMapRenderer*()>, RendererGetter)

		/** 取当前世界。⚠️ 读档会换掉整个世界对象，所以每帧现取，不存指针 */
		SLATE_ARGUMENT(TFunction<const FXWWorld*()>, WorldGetter)

		/** 取当前回合。产出缓存靠它判断要不要重算 */
		SLATE_ARGUMENT(TFunction<int32()>, TurnGetter)

		/**
		 * 取当前视角文明。⭐ **返回未设的句柄 = 自由视角**，不过滤。
		 * ⚠️ 同样现取不存：视角随时可能被左上角那条切掉。
		 */
		SLATE_ARGUMENT(TFunction<FCivilizationHandle()>, ViewpointGetter)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Y 键：切显隐 */
	void ToggleShowing() { bShowing = !bShowing; }
	bool IsShowing() const { return bShowing; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** ⚠️ 叠加层不参与布局，尺寸由 viewport 的 Fill 对齐给满 */
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	/** 重算产出缓存与「哪些格不画」。⚠️ 在 `OnPaint` 里调，故全是 mutable */
	void RebuildCache(const FXWWorld& World, FCivilizationHandle Viewpoint) const;

	TFunction<AXWMapRenderer*()> RendererGetter;
	TFunction<const FXWWorld*()> WorldGetter;
	TFunction<int32()> TurnGetter;
	TFunction<FCivilizationHandle()> ViewpointGetter;

	bool bShowing = false;   // 2026-11-07 用户定：格子上默认不铺图标，看产出走地图右键「看这一格」；开发命令 XW.TileIcons 能打开

	// --- 缓存（⚠️ OnPaint 是 const）---------------------------------------
	mutable const FXWWorld* CachedWorld = nullptr;
	mutable int32 CachedTurn = MIN_int32;

	/** ⚠️ 视角也是缓存键 —— 切了视角要重算「哪些格不画」 */
	mutable FCivilizationHandle CachedViewpoint;
	mutable TArray<FYields> CachedYields;

	/** 该格整格不画（区域格，且非市中心） */
	mutable TBitArray<> CachedTileHidden;
};
