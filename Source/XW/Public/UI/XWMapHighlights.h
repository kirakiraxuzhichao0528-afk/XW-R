// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 地图高亮的颜色约定（玩家介入 A-4b，2026-10-09 用户定）：各个界面统一用这几种。
 * 悬停 = 细的淡金描边；选中 = 照样稿的金色粗描边加内发光；范围 = 只画外轮廓、里面淡填一层色
 */
namespace XWHighlightColors
{
	/** 悬停：淡金细描边 */
	inline const FLinearColor Hover    = FLinearColor::FromSRGBColor(FColor(0xE6, 0xC2, 0x7A, 0xC0));
	/** 选中：赤金 */
	inline const FLinearColor Selected = FLinearColor::FromSRGBColor(FColor(0xE6, 0xC2, 0x7A, 0xFF));
	/** 范围：移动 = 青蓝 */
	inline const FLinearColor Move     = FLinearColor::FromSRGBColor(FColor(0x3F, 0xB8, 0xD8, 0xFF));
	/** 范围：攻击 = 朱砂红 */
	inline const FLinearColor Attack   = FLinearColor::FromSRGBColor(FColor(0xD0, 0x4A, 0x36, 0xFF));
	/** 范围：放置 / 可建 = 绿 */
	inline const FLinearColor Place    = FLinearColor::FromSRGBColor(FColor(0x5C, 0xC0, 0x5A, 0xFF));
	/** 范围：不可用 = 灰 */
	inline const FLinearColor Unusable = FLinearColor::FromSRGBColor(FColor(0x8A, 0x86, 0x80, 0xFF));
	/** 交战区域 = 米白细轮廓（A-6b，用户 2026-10-09 定甲） */
	inline const FLinearColor Zone     = FLinearColor::FromSRGBColor(FColor(0xE8, 0xDF, 0xCC, 0xD0));
	/** 亲临的那一片 = 淡紫（第一版落地 L9a-14，照批三样张） */
	inline const FLinearColor Presence = FLinearColor::FromSRGBColor(FColor(0xC9, 0xB8, 0xFF, 0xFF));
}

/** 一个标记（玩家介入 A-4c）：这一格描一圈，格心画一个小牌子写字（推荐城址的名次） */
struct FXWHighlightMarker
{
	int32 Tile = INDEX_NONE;
	FString Label;
	FLinearColor Color = XWHighlightColors::Selected;
};

/**
 * 路径预览（玩家介入 A-6a）：一条线连起格心，Labels 不空的格画小牌子（每回合走到的格标回合数、「会在这里停下」），终点描边；
 * 走不到时只有目标一格（画红）和 Note（原因，写在目标格上）
 */
struct FXWHighlightPath
{
	TArray<int32> Tiles;
	TArray<FString> Labels;
	FLinearColor Color = XWHighlightColors::Move;
	FString Note;
};

/** 一组范围：只画外轮廓，里面淡填一层同色 */
struct FXWHighlightRange
{
	FName Id;
	TSet<int32> Tiles;
	FLinearColor Color = XWHighlightColors::Move;
	/** 里面淡填一层（A-6b：攻击范围、交战区域只画轮廓） */
	bool bFill = true;
	float Thickness = 2.4f;
};

/**
 * 地图上现在要高亮什么（玩家介入 A-4b）。由 `AXWDemoPlayerController` 持有，高亮层（`SXWTileHighlightLayer`）每帧照它画。
 * 五个通道互不覆盖：悬停（一格）· 选中（一格）· 范围（可以同时几组）· 逐格上色（整片滤镜，A-4c 的开拓者透镜用）· 标记（格心写字，A-4c 推荐城址的名次）
 */
struct FXWMapHighlights
{
	int32 Hover = INDEX_NONE;
	int32 Selected = INDEX_NONE;
	TArray<FXWHighlightRange> Ranges;
	/** 逐格上色：格 → 颜色（带透明度） */
	TMap<int32, FLinearColor> TileFills;
	TArray<FXWHighlightMarker> Markers;
	/** 路径预览（A-6a；Tiles 空 = 没有） */
	FXWHighlightPath Path;

	/** 设一组范围（同 Id 的替换掉） */
	void SetRange(FName Id, const TArray<int32>& Tiles, const FLinearColor& Color, bool bFill = true, float Thickness = 2.4f)
	{
		ClearRange(Id);
		FXWHighlightRange& R = Ranges.AddDefaulted_GetRef();
		R.Id = Id;
		R.Tiles = TSet<int32>(Tiles);
		R.Color = Color;
		R.bFill = bFill;
		R.Thickness = Thickness;
	}
	void ClearRange(FName Id) { Ranges.RemoveAll([Id](const FXWHighlightRange& R) { return R.Id == Id; }); }
	void ClearRanges() { Ranges.Reset(); }
};
