// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Render/XWMapRenderer.h"

/**
 * ============================================================================
 * 3D 地图的美术参数（MF.5 开局向导第三页「美术」）
 * ============================================================================
 *
 * 【只放 24 项「美术向」参数】（2026-09-17 用户定 A）
 *    AXWMapRenderer 在编辑器里可调的 41 项里，下面这些**不**给玩家调：
 *      - 与第一页重复：种子 / 宽 / 高 / 陆地占比
 *      - 仅白膜网格用：平地 / 丘陵 / 山脉高度
 *      - 材质插槽、材质验证
 *      - 美术定稿标「别动」的：六边形半径、每层高度、水面薄片厚度、水面内缩、隐藏默认天空件
 *      - 「启用 KayKit 素材」：demo 永远开
 *
 * 【为什么是一份独立的值结构】开局配置要存它（跨关卡、以后进存档），
 *    而渲染器是 Actor —— 不能拿 Actor 当配置。开局与第三页重建时 ApplyTo() 写进渲染器。
 *
 * ⚠️ 默认值必须与 AXWMapRenderer 的类默认值一致 —— 测试 XW.Render.ParamTable 逐项比对。
 * ============================================================================
 */
struct XW_API FXWRenderSettings
{
	// --- 起伏 ---
	bool bContinuousHeight = true;
	int32 MaxTiers = 7;
	float HeightExponent = 0.65f;
	int32 HillTiers = 1;
	int32 MountainTiers = 2;
	bool bUseSlopes = true;
	float SlopeChance = 0.15f;

	// --- 水域 ---
	EXWWaterPreset WaterPreset = EXWWaterPreset::Lightweight;
	float SeaBedDepth = 500.0f;
	bool bSeaBed = true;
	float WaterSurfaceHeight = -30.0f;           // AXWMapRenderer::WaterDepth（「水面高度（负值下凹）」）
	EKayKitRiverMode RiverMode = EKayKitRiverMode::EdgeMask;
	float RiverWidth = 20.0f;
	float RiverFeather = 6.0f;
	bool bRiverThroughStack = true;
	float RiverDepth = 25.0f;
	float RiverSurfaceDrop = 1.0f;
	bool bWaterUseRiverVariant = false;

	// --- 装饰 ---
	bool bDecorations = true;
	int32 FoliageMin = 2;
	int32 FoliageMax = 4;
	int32 CloudSparsity = 0;

	// --- 地块 ---
	float TileScale = 1.0f;
	bool bDrawWrapCopies = false;

	/** 写进渲染器（含重新套用水体预设）；⚠️ 不会自动重建，调用方随后 BuildFromWorld */
	void ApplyTo(AXWMapRenderer& Renderer) const;

	/** 从渲染器读回（测试用来比对类默认值） */
	static FXWRenderSettings FromRenderer(const AXWMapRenderer& Renderer);

	bool operator==(const FXWRenderSettings& Other) const;
};

enum class EXWRenderParamKind : uint8
{
	Float,
	Int,
	Bool,
	Enum,
};

struct XW_API FXWRenderParamEntry
{
	/** MF.6：稳定键名（存「上次的开局设置」用）—— ⚠️ 改名会让旧存档里这一项读不回来 */
	FName Key;

	FText Label;
	EXWRenderParamKind Kind = EXWRenderParamKind::Float;

	/** 统一用 float 读写：Bool 为 0/1，Enum 为选项下标 */
	TFunction<float(const FXWRenderSettings&)> Get;
	TFunction<void(FXWRenderSettings&, float)> Set;

	float Min = 0.0f;
	float Max = 1.0f;

	/** Enum 的选项显示名（下标即值） */
	TArray<FText> Options;
};

struct XW_API FXWRenderParamGroup
{
	FText Title;
	TArray<FXWRenderParamEntry> Entries;
	bool bExpandedByDefault = true;
};

namespace XWRenderParams
{
	XW_API const TArray<FXWRenderParamGroup>& GetGroups();
	XW_API int32 CountEntries();
}
