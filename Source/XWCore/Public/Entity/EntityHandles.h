// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/XWHandle.h"

/**
 * ============================================================================
 * 所有实体句柄的 typedef
 * ============================================================================
 *
 * 【为什么单独一个头文件】
 *   句柄的 typedef 原本散落在各自的类型头里（FCityHandle 在 CityTypes.h、
 *   FDistrictHandle 在 DistrictTypes.h…）。于是任何想引用另一种实体的结构体
 *   都得 include 对方的**整个**类型头 —— 很快就转出了循环：
 *
 *       CityTypes → ProductionQueue → DistrictTypes → CityTypes
 *
 *   把 typedef 单独抽出来，引用者只需要句柄时就不必拖进整个类型定义。
 *
 * ⚠️ 这里**只放句柄**。任何带字段的结构体都不属于这个文件 ——
 *    一旦开始往里塞别的，循环会以另一种形式长回来。
 * ============================================================================
 */

struct FXWPersonTag {};
struct FXWCivilizationTag {};
struct FXWCityTag2 {};
struct FXWDistrictTag {};

/**
 * ⭐ 神的 tag（M6.1 从 CivilizationTypes.h 挪过来）。
 *
 * ⚠️ 神是**一等实体**（L1-0），会被 GodTypes / GodRegistry / Pantheon
 *    等多个头文件引用 —— 留在 CivilizationTypes.h 里会把整个文明结构体
 *    拖进这些头文件，进而长出循环。
 *    ⭐ 与本文件存在的理由一致：**被广泛引用的小东西要能单独取用**。
 */
struct FXWGodTag {};

/**
 * ⭐⭐ 道具的 tag（M7.6 全局道具系统）。
 *
 * ⚠️ 道具会被人、城、地块引用，⭐ 而它们的类型头彼此已经很紧 ——
 *    ⚠️ 句柄放这儿才不会把整个道具类型拖进去长出循环。
 */
struct FXWItemTag {};

/** 人的稳定句柄。人会死会生，必须用世代号句柄，不能用裸索引 */
using FPersonHandle = TXWHandle<FXWPersonTag>;

/** 文明的稳定句柄。文明也会灭亡与重生（设计文档 L1-0） */
using FCivilizationHandle = TXWHandle<FXWCivilizationTag>;

/**
 * 城市的稳定句柄。城市会被摧毁、会易主（信仰坚定度归零后叛离）。
 *
 * ⭐ 城市是**实体**，用世代号句柄引用。地块与城市的归属关系不存在 FTile 上，
 *    而是 FCity::OwnedTiles（正向）+ FCityRegistry::GetTileOwner（反向）。
 */
using FCityHandle = TXWHandle<FXWCityTag2>;

/** 区域的稳定句柄。区域会被摧毁、会随城市易主 */
using FDistrictHandle = TXWHandle<FXWDistrictTag>;

/**
 * ⭐ 神的稳定句柄。
 * ⚠️ 神会陨落 —— **但神性不灭**（L1-0 的神格更替循环）。
 */
using FGodHandle = TXWHandle<FXWGodTag>;

/**
 * ⭐⭐ 道具的稳定句柄（M7.6）。
 *
 * ⚠️⚠️ **不再用数组下标引用道具** —— ⭐ 下标随增删漂移，
 *    而「抢夺 / 指派 / UI 选中 / 存档」都不敢依赖那种东西。
 */
using FItemHandle = TXWHandle<FXWItemTag>;
