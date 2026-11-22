// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FAppearance;

/** 人的外观旁表的读取（实现在 `WorldAppearance.cpp`）。与 `Entity/AppearanceTypes.h` 同一个命名空间，这里是要读写 `FXWWorld` 的那一半 */
namespace XWAppearance
{
	/**
	 * ⭐⭐ 取一个人的外观，**没有就当场滚一张并记下来**。
	 *
	 * ⚠️⚠️ 为什么是懒滚而不是在四个出生点各滚一遍：
	 *   ⭐ 出生点有四处（城市增长 / 文明诞生 / 直开局 / 亚当），
	 *      ⚠️ 而其中 `CityGrowth` 根本拿不到 `FXWWorld` —— 要接就得给它
	 *      多传一个参数，⭐ 而那又是一个模拟层根本不关心的东西。
	 *   ⭐⭐ 更要紧的：四处各接一遍，**漏一处就是一批没脸的人**，
	 *      ⚠️ 而那不报错，只会在画面上表现为"有些人是透明的"。
	 *
	 * ⭐ 随机流用（世界种子 + 人的句柄）播种 ——
	 *    ⚠️ 所以**什么时候滚都一样**，不依赖调用顺序，
	 *    ⭐ 也不会把主模拟流的位置拨乱（那会让整局结果跟着变）。
	 *
	 * ⚠️ 玩家在工坊里捏过的人，直接往 `Appearances` 里写就行 ⭐ 这里不会覆盖它。
	 */
	XWCORE_API const FAppearance& GetOrRollAppearance(FXWWorld& World, FPersonHandle Person);
}
