// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 模型效果表（2026-10-25 地图美术重做 R-8）：`Content/XW/Data/ModelFX.json`
 * ============================================================================
 *
 * 由 `Scripts/three/build_models.mjs` 从 three.js 模型库导出（网页 `Scripts/three/showcase.html` 用同一份描述），
 * 按模型名（= /Game/XW/Prim/Meshes/ 下的网格名）查：灯、粒子、雾、特殊着色面、低语、建模时埋的发射点（烟囱、火盆、钟……）。
 * 发射点在读表时就换成粒子（同 `Scripts/three/fx.mjs` 的 createFX 那张表）。
 *
 * ⚠️ 位置是 three 的模型本地坐标（厘米、Y 朝上、门朝 +Z）；UE 里是 (x, z, y)（glTF 导入时 Y、Z 对调），`ToUE` 换算。
 * 渲染器怎么画见 `AXWMapRenderer` 的效果层（SpawnModelFX）；材质见 `Scripts/import_prim_fx.py`。
 * ============================================================================
 */

enum class EXWModelFXType : uint8
{
	Light,
	Particles,
	Mist,
	Surface,
};

struct FXWModelFXItem
{
	EXWModelFXType Type = EXWModelFXType::Light;
	FVector Pos = FVector::ZeroVector;   // three 本地坐标
	FLinearColor Color = FLinearColor::White;
	FLinearColor Color2 = FLinearColor::White;
	float Intensity = 2.0f;
	float Radius = 40.0f;
	float Pulse = 0.0f;
	/** 粒子：fx.mjs 的 PARTICLE_KINDS（0 孢子 · 1 萤火 · 2 火星 · 3 灰 · 4 雪 · 5 气泡 · 6 落叶 · 7 浮尘 · 8 烟 · 9 蒸汽 · 10 滴） */
	int32 Kind = 0;
	int32 Count = 0;
	float Height = 120.0f;
	float Size = 4.0f;
	float Speed = 1.0f;
	bool bBurstOnly = false;
	/** 雾 */
	float Inner = 20.0f;
	float Outer = 110.0f;
	float Opacity = 0.35f;
	/** 特殊着色面：0 眼 · 1 岩浆 · 2 水池 · 3 原生质 · 4 漩涡 · 5 半透明水面 · 6 符文圈（同 import_prim_fx.py） */
	int32 Shader = 0;

	/** 粒子是不是加亮混合（灰、雪、落叶、烟、蒸汽、滴是普通混合，同 fx.mjs） */
	bool IsAdditive() const { return Kind <= 2 || Kind == 5 || Kind == 7; }
};

struct FXWModelFX
{
	/** 点击反应的类别：building / tree / water / lava / wonder / field / rock */
	FString React;
	FString Whisper;
	TArray<FXWModelFXItem> Items;
};

namespace XWModelFX
{
	/** 按网格名查；没有效果返回 nullptr。第一次调用时读表 */
	XW_API const FXWModelFX* Find(FName MeshName);

	/** three 本地坐标 → UE 本地坐标 */
	inline FVector ToUE(const FVector& Three) { return FVector(Three.X, Three.Z, Three.Y); }
}
