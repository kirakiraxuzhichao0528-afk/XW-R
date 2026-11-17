// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Layout/SlateRect.h"
#include "Widgets/SLeafWidget.h"
#include "UI/XWLens.h"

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

/** 地图文字层画哪一部分：横幅压在地图高亮之下，倒计时与飘字在高亮之上（A-6 验收用户定甲：邻格的字不被横幅盖住） */
enum class EXWMapLabelPart : uint8
{
	Banners,
	Overlay,
};

/** 地图右键菜单的一项（第一版落地 L9a-14）：名字、右边的小字（花费）、点不了时为什么 */
struct FXWMapMenuItem
{
	FName Id;
	FString Label;
	FString Note;
	bool bEnabled = true;
	FString Why;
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
	/** 选中的人能俘获的（倒下、投降的敌人）：头上画「俘获」，画的时候记下位置（点了俘获，第一版落地 L9a-12） */
	TArray<TPair<FPersonHandle, int32>> Captures;
	mutable TArray<TPair<FPersonHandle, FSlateRect>> CaptureRects;
	/** 地图右键菜单（第一版落地 L9a-14，用户定 C4 甲）：开在哪一格、画在哪（本地坐标，右键松开时的鼠标处）；Items 空 = 没开 */
	int32 MenuTile = INDEX_NONE;
	FVector2f MenuAt = FVector2f::ZeroVector;
	TArray<FXWMapMenuItem> MenuItems;
	/** 菜单底下一行说明（亲临会被注视） */
	FString MenuHint;
	/** 现在开的透镜（C3 第 26 步 O18：地图透镜之外只留城上的小标，地上的标收起） */
	EXWLens Lens = EXWLens::None;
	mutable TArray<FSlateRect> MenuItemRects;
	mutable FSlateRect MenuRect;
};

/**
 * 地图文字层（玩家介入 A-6c）：城市横幅、倒下的人头顶倒计时、飘字。屏幕叠加、鼠标穿透（点横幅由宿主按 `BannerRects` 判断）。
 *
 * | 画什么 | 规则 |
 * | --- | --- |
 * | 横幅 | 本国的城，加看见过市中心的别国城（用户 2026-10-09 定甲）。本国写人口、城名、在建项目和还要几回合、进度条；别国写人口、城名，左边一条文明色。选中的城描金边。拉得太远不画 |
 * | 倒计时 | 倒下的人（犹格文明正看得见的格上）头顶「倒下 · 还剩 n 回合」 |
 * | 飘字 | 宿主塞进来的每一条：往上飘 40 像素、1.5 秒淡出 |
 * | 受灾、染病（L9a-14） | 横幅右边挂小圆标：洪水（这一回合或上一回合泡过）、旱、疫轻 / 疫重、闭城（记忆中的别国城不挂）；看得见的格上在城外染病的人头上一个「病」 |
 * | 工地（L9a-14） | 看得见的格上正在修改良（`TileWork` 差事）：金色虚线框 + 「改良名 · 在建 n / 3」，n 按差事进度三等分 |
 * | 探索点（L9a-14） | 本国发现了的：青色菱形 + 种类、难度、第几章、谁在探；探完的变灰。落叶之地只在本国城里有宝图时标 |
 * | 右键菜单（L9a-14） | 宿主开、宿主判点击（`MenuItemRects`）；画在最上层，鼠标停着的那一项亮一层 |
 */
class XW_API SXWMapLabelLayer : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SXWMapLabelLayer) : _Part(EXWMapLabelPart::Overlay) {}
		/** 这一层画横幅还是画倒计时与飘字（两层分开加进视口，横幅那层在下） */
		SLATE_ARGUMENT(EXWMapLabelPart, Part)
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
	EXWMapLabelPart Part = EXWMapLabelPart::Overlay;
	TFunction<AXWMapRenderer*()> RendererGetter;
	TFunction<const FXWWorld*()> WorldGetter;
	TSharedPtr<const FXWMapLabels> Labels;
	/** 本国城的生产力（每 0.5 秒重算一次） */
	mutable TMap<FCityHandle, float> CachedProduction;
	mutable double CachedAt = -1.0;
};
