// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FXWNewGameConfig;
class FJsonObject;

/**
 * ============================================================================
 * 「上次的开局设置」读写（MF.6）
 * ============================================================================
 *
 * 【存什么】地图参数（含种子、尺寸）· 光照与天空 · 美术参数，项数以两张参数表为准（2026-10-30 删了过期的四项地图参数与一项美术参数）。
 *    键名取两张参数表条目的 Key（XWMapGenParams / XWRenderParams），不是字段名 ——
 *    参数表是「给人调哪些参数」的唯一来源，存档跟着它走。
 *
 * 【什么时候存】只在开局向导里点「开始游戏」时存（用户 2026-09-17 定）：
 *    没开局就返回的改动不留。
 *
 * 【什么时候读】游戏启动时读进会话配置（UXWSessionSubsystem::Initialize）。
 *
 * 【容错】文件没有 / 版本号不对 → 整份当不存在，用默认值；
 *    缺的项用默认值，认不出的键忽略，读到的数值夹进参数表范围。
 *    ⭐ 以后增删参数不会把旧文件读坏。
 *
 * 【位置】Saved/XW/LastNewGame.json
 * ============================================================================
 */
namespace XWNewGameConfigIO
{
	/** 当前格式版本；不兼容的改动要 +1 */
	inline constexpr int32 FormatVersion = 1;

	XW_API FString GetFilePath();

	XW_API bool Save(const FXWNewGameConfig& Config);

	/**
	 * 读进 InOutConfig（只覆盖文件里有、而且认得出的项）。
	 * @return 文件存在且版本对上才返回 true
	 */
	XW_API bool Load(FXWNewGameConfig& InOutConfig);

	/** MF.7：开局配置 ↔ JSON 对象（存档头也用它，与「上次的开局设置」同一套键名） */
	XW_API TSharedRef<class FJsonObject> ToJson(const FXWNewGameConfig& Config);

	/** 只覆盖 InOutConfig 里 JSON 认得出的项；数值夹进参数表范围 */
	XW_API void FromJson(const class FJsonObject& Json, FXWNewGameConfig& InOutConfig);
}

/**
 * 表现层自己的开局设置（外观 `Look`、美术参数 `Render`）由它们在自己的 cpp 里登记读写：
 * 读写开局设置与存档都只调登记进来的函数，不回头调表现层
 */
struct XW_API FXWConfigSectionRegistrar
{
	using FWrite = void (*)(const FXWNewGameConfig& Config, FJsonObject& Root);
	using FRead = void (*)(const FJsonObject& Root, FXWNewGameConfig& InOutConfig);
	FXWConfigSectionRegistrar(FWrite Write, FRead Read);
};
