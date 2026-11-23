// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/AppeasementTypes.h"
#include "World/ItemTypes.h"
#include "Core/XWParams.h"

struct FRandomStream;

/**
 * 掷一件安抚物。
 *
 * 安抚物每一件都是获得时现掷品级的实例，不是内容表里的一行。
 *
 * ⚠️ 掷出来的东西必须可复现：同一个种子、同一串操作掷出同一件东西，否则重放存档会分叉。
 *    所以挑档只吃调用方给的 0 ~ 1 的数（调用方从自己的随机流取），不碰全局随机。
 *
 * ⚠️ 掷出来的理性要从犹格池里划走：`StoredReason` 由调用方从池子扣（`FReasonPool::Withdraw`），
 *    否则守恒审计报错。这里只算这件东西长什么样，不扣账。
 */

// 品级按难度那一行投（`AppeasementTiers.csv`，难度 1 ~ 4）：落叶之地查「难度 + 类型的修正」那一行，
// 神谕送的查「时代 + 1」那一行；越界取两头

class FXWWorld;

namespace XWAppeasement
{
	/**
	 * 按指定品级造一件（品级已经掷好了）。
	 * ⚠️ `StoredReason` 还没有从犹格池里扣，调用方必须扣。
	 */
	XWCORE_API FItemInstance MakeAtTier(FName SourceId, EAppeasementTier Tier);

	/** 这一档的安抚物凝固多少理性（同 `MakeAtTier` 的表；交易给装备按料估价等用） */
	XWCORE_API float GetTierStoredReason(EAppeasementTier Tier);


	/** 按 `AppeasementTiers.csv` 第 Row 行（难度 1 起）用给定的 0 ~ 1 的数挑档（场景能固定那一掷：走 `DebugExploreRoll`） */
	XWCORE_API EAppeasementTier PickTier(int32 Row, float Fraction);
}
