// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenTypes.h"

class FMapGenContext;

/**
 * ============================================================================
 * 地图生成的调试可视化
 * ============================================================================
 *
 * 【为什么必须有】
 *   板块画得对不对、雨影有没有形成、降水场合不合理 —— 这些**单元测试测不出来**，
 *   只能看图。而调地图生成器如果只能看最终结果，等于盲调：
 *   沙漠位置不对，你分不清是板块错了、风带错了、还是雨影算错了。
 *
 * 【结构】
 *   核心是 BuildViewPixels()：给定 Context 与视图类型，产出**像素缓冲**。
 *   BMP 导出消费它 —— 着色实现只此一份，不会慢慢走样。
 *
 * 【为什么是 BMP 不是 PNG】
 *   PNG 需要 ImageWrapper 模块。24 位未压缩 BMP 的编码器只要几十行、零依赖，
 *   不用去赌 XWCore「不依赖 Engine」的约束会不会被间接破坏。
 * ============================================================================
 */
namespace XWMapGenDebug
{
	/** 一个像素（BMP 内部按 BGR 存，这里对外用 RGB 顺序） */
	struct FDebugColor
	{
		uint8 R = 0;
		uint8 G = 0;
		uint8 B = 0;

		FDebugColor() = default;
		FDebugColor(uint8 InR, uint8 InG, uint8 InB) : R(InR), G(InG), B(InB) {}
	};

	/**
	 * 可查看的视图。
	 * 前半段是高分辨率栅格上的中间场，后半段是降采样之后的六边形网格。
	 */
	enum class EMapGenDebugView : uint8
	{
		// --- 高分辨率栅格 ---
		Plates = 0,            // 板块归属
		BoundaryProximity,     // 离板块边界有多近
		Convergence,           // 碰撞 / 张裂
		HeightRaw,             // 原始高度场（灰度）
		Terrain,               // 地形高度（海陆着色）
		Temperature,
		Wind,
		Rainfall,

		// --- 六边形网格 ---
		HexTerrain,            // 起伏分色
		HexTemperature,
		HexRainfall,
		HexContinents,         // 大陆划分
		HexBiome,              // 生物群系
		HexFinal,              // ★ 全部叠加：群系+河流+资源+神迹+起始点

		Num
	};

	XWCORE_API const TCHAR* GetViewName(EMapGenDebugView View);

	/** 该视图是否需要降采样之后的数据（决定它在哪个 Pass 之后才可用） */
	XWCORE_API bool IsHexView(EMapGenDebugView View);

	/**
	 * 产出某个视图的像素缓冲。
	 *
	 * @return 是否成功（对应的数据还没生成时返回 false）
	 */
	XWCORE_API bool BuildViewPixels(const FMapGenContext& Context, EMapGenDebugView View,
		TArray<FDebugColor>& OutPixels, int32& OutWidth, int32& OutHeight);

	/**
	 * 写一张 24 位未压缩 BMP。
	 * @param Pixels 长度必须为 Width*Height，行序从上到下（函数内部会翻转）
	 */
	XWCORE_API bool SaveBMP(const FString& FilePath, int32 Width, int32 Height,
		const TArray<FDebugColor>& Pixels);

	/** 把 Context 当前所有可用的视图导出到指定目录 */
	XWCORE_API void DumpAll(const FMapGenContext& Context, const FString& Directory);

	/** 默认输出目录：<项目>/Saved/MapGenDebug/ */
	XWCORE_API FString GetDefaultDebugDirectory();
}
