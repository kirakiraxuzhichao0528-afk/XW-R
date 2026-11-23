// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/ItemTypes.h"

/**
 * 安抚物（玩家看到的名字是「理性之叶」）：理性的固态结晶，本身持有理性（`FItemInstance::StoredReason`）。
 *
 * 用法只有两个：晋升时吃掉（凝固的理性全额转进理性容量，`Sequence.cpp`），或打造装备（理性转进装备，
 * `Crafting.cpp`）；带在身上没有效果。也能交易、献给神。
 *
 * 守恒：凝固的理性是从犹格池里划走的，道具销毁时还回去（`Items.cpp`）；守恒审计把所有道具的
 * `StoredReason` 算在池外。品级越高凝固得越多（`Params.csv` 的 `Promotion.TierStoredReason`）。
 *
 * 每一件都是独立实例：获得时现掷品级（`AppeasementRoll.h`），种类看开出它的那一格（`AppeasementKinds.h`）。
 */


/**
 * 安抚物的品级。
 *
 * ⚠️ 顺序就是强度顺序，而且只能往后加 —— 存档里存的是数值。
 */
enum class EAppeasementTier : uint8
{
	Common = 0,     // 普通
	Fine,           // 优秀
	Flawless,       // 无暇
	Perfect,        // 完美
	Legendary,      // 传说
	Mythic,         // 神话

	Num
};

XWCORE_API const TCHAR* GetAppeasementTierName(EAppeasementTier Tier);
XWCORE_API const TCHAR* GetAppeasementTierId(EAppeasementTier Tier);   // 英文 Id：数据表、JSON 里认这个

// 安抚物不掷词条：`FItemInstance::Affixes` 只有装备用（打造时抽，`Crafting.cpp`）。

/** 安抚物的函数声明在 `AppeasementRoll.h` */
namespace XWAppeasement
{
}
