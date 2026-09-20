// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/AppeasementTypes.h"
#include "World/DivinityTypes.h"

class FCityRegistry;
class FXWWorld;
class FEntityRegistry;

/**
 * ============================================================================
 * 安抚物的分配与生效（系统 B 的最后一块）
 * ============================================================================
 *
 * 【⭐ 安抚物不是恢复的必要条件，只是加速】（2026-08-31 修订）
 *   恢复的条件只有「当前理性 >= 体内神性」一条，任何失控者最终都能自己爬出来。
 *   安抚物做的是三件事：**吸掉一部分外泄 / 加快理性恢复 / 抬高理性上限**。
 *
 *   ⚠️ 早先的方案把"被压制"写成恢复的必要条件，那会造出死锁 ——
 *      压制若阻止外泄，体内神性永不下降，永远达不到恢复条件。
 *
 * 【⭐ 两条并行的持有路径】
 *
 *       随身携带（道具位置 = 某个人）  →  跟着人走，出城照样生效
 *       城市库存（道具位置 = 某座城）  →  服务于**领土内**的失控者
 *
 *   所以"带上安抚物再离开城区以免连锁"是成立的操作，
 *   而不是只能把人锁在城里。
 *
 * 【城市库存怎么分】
 *   领土内的失控者按**体内神性从多到少**排队，一人一件，先到先得。
 *   同量按句柄槽位打破平局，保证可复现。
 *   ⏳ 玩家手动指定优先级是 M7 的介入手段之一。
 * ============================================================================
 */

/** 一回合安抚物生效情况的账。给面板与测试看 */
struct FSuppressionReport
{
	/** 本回合有多少失控者 */
	int32 RogueCount = 0;

	/** 其中有多少人享受到了安抚物（携带的或分到的） */
	int32 AppeasedCount = 0;

	/** 本回合恢复的人 */
	TArray<FPersonHandle> Recovered;

	/**
	 * ⭐ 站在城市领土内、却因为库存不够而没分到安抚物的人数。
	 * 这一项非零 = 安抚物不够用了，是给玩家的直接警报。
	 */
	int32 UnappeasedInTerritory = 0;
};


namespace XWSuppression
{
	/**
	 * 算出每个失控者这一回合实际享受到的安抚效果。
	 *
	 * 只读，不改任何状态 —— 调用方拿到结果后自己决定怎么用。
	 * 这样"分配安抚物"与"结算外泄"的顺序由上层显式安排，不会藏在函数内部。
	 *
	 * ⚠️ 输出是**每回合重算的派生数据**，不要存档。
	 *    存了就会出现"物品已经给别人了、效果还挂在原主身上"这种不一致。
	 */
	XWCORE_API void ResolveAppeasement(const FXWWorld& World,
		TMap<FPersonHandle, FAppeasementEffect>& OutEffects,
		FSuppressionReport& OutReport);

}
