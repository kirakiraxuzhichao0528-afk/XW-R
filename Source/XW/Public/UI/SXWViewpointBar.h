// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
class SVerticalBox;

/**
 * 选了哪个视角。⭐ **句柄未设 = 自由视角**（看全世界）。
 *
 * ⚠️ 不另立一个 `bFree` 布尔 —— 两个字段表示同一件事，迟早会不同步。
 */
DECLARE_DELEGATE_OneParam(FOnXWViewpointSelected, FCivilizationHandle);

/**
 * ============================================================================
 * SXWViewpointBar —— 左上角的视角切换条（2026-09-20 用户定）
 * ============================================================================
 *
 * ```
 *   自由视角          ← 未设句柄，看全世界的产出
 *   克图格亚之民      ← 按该文明的认知过滤：没探索过的格不画产出
 *   伊格之民
 *   …
 * ```
 *
 * 【⭐ 为什么视角状态不放在这里】
 *    视角是个**比产出图标大**的概念 —— 以后地形迷雾、单位可见性都要用同一个。
 *    ⚠️ 埋进某个 UI 控件里，别的地方就复用不了。
 *    ⭐ 状态住在 `AXWDemoPlayerController`，本控件只负责**显示与点击**。
 *
 * 【⚠️⚠️ 现在切到文明视角只有图标会消失，地形仍然全看得见】
 *    `ApplyFog()` 全工程零调用，地图根本没有战争迷雾（挂起 旧 H-76）。
 *    ⭐ 等迷雾接进渲染，地形与图标才会一起暗下去。
 *
 * 【文明名单是会变的】
 *    文明会在无主之地上**随时诞生**，也会灭亡。⭐ 所以名单按回合重新收一次，
 *    只有真的变了才重建控件（`Tick` 里比对）。
 *    ⚠️ 当前视角的文明若已不在名单里，回退自由视角 —— 由 `OnSelect` 通知外面改。
 * ============================================================================
 */
class XW_API SXWViewpointBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWViewpointBar) {}
		/** 取当前世界。⚠️ 读档会换掉整个世界对象，所以现取不存 */
		SLATE_ARGUMENT(TFunction<const FXWWorld*()>, WorldGetter)

		/** 取当前回合。名单靠它决定要不要重收 */
		SLATE_ARGUMENT(TFunction<int32()>, TurnGetter)

		/** 当前视角；⭐ 未设 = 自由视角 */
		SLATE_ATTRIBUTE(FCivilizationHandle, Current)

		/** 点了某一项（含自由视角） */
		SLATE_EVENT(FOnXWViewpointSelected, OnSelect)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime,
		const float InDeltaTime) override;

private:
	/** 按 `CachedCivs` 重新拼一遍按钮列 */
	void Rebuild();

	/**
	 * ⭐ 折叠开关（用户 2026-09-23 定：文明多了列表会很长，要能收起来）。
	 * ⚠️ 折起来时标题栏改显示"当前选的是哪个"，不然收起来就看不出选了谁。
	 */
	bool bCollapsed = false;

	/** 当前视角对应的显示名——折叠时标题栏要用，展开时每一行也要用，抽出来共用一份 */
	FText GetCurrentLabel() const;

	TFunction<const FXWWorld*()> WorldGetter;
	TFunction<int32()> TurnGetter;
	TAttribute<FCivilizationHandle> Current;
	FOnXWViewpointSelected OnSelect;

	TSharedPtr<SVerticalBox> List;

	/** 上一次收到的名单与显示名。⚠️ 名字也要比 —— 文明可以改名而句柄不变 */
	TArray<FCivilizationHandle> CachedCivs;
	TArray<FText> CachedLabels;

	const FXWWorld* CachedWorld = nullptr;
	int32 CachedTurn = MIN_int32;
};
