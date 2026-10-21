// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/RegimeTypes.h"

class FXWWorld;
struct FCity;

/**
 * ============================================================================
 * 王与城主（Q-064；2026-09-26 随政体新逻辑重写，ER-6-4；第 5 步 5a 进关系网络、5b 换成体制）
 * ============================================================================
 *
 * 【城主是真人】每座城一个，会死、会被俘，占人口。
 *
 * 【什么时候有城主】**没有政体时没有**。建城的人记在 `FCity::Founder`，
 *    研出律令、有了政体之后：开国者还活着就由他当城主，否则按政体的继承规则选。
 *
 * 【君主】坐镇首都：首都城主就是君主，记在关系网络的职守「君主」（人 → 文明）；
 *    首都城主换人、首都换城时由这里同步（`SyncMonarch`），读君主走 `GetMonarch`。
 *
 * 【政体给什么】君主在首都、其他城城主在本城各有加成（体制表的 MonarchEffects / GovernorEffects），
 *    加成 = 表里的数 × `XWCombatStats::GetAttributeScale(城主四维)`；换政体的冷却里加成停掉（5b 用户定乙）。
 *
 * 【⭐ 效果只有一个出口】所有消费点都走 `SumCityEffect`。
 * ============================================================================
 */

namespace XWGovernor
{
	/** 这座城的城主（第 5 步 5a 起存在关系网络的职守「城主」里，一城一位）；空缺返回空 */
	XWCORE_API FPersonHandle GetGovernor(const FXWWorld& World, FCityHandle City);
	/** 同上，手里只有城本身时用（按城找句柄，城很少） */
	XWCORE_API FPersonHandle GetGovernor(const FXWWorld& World, const FCity& City);
	/** 设城主（空 = 空缺）；前任的职守自动撤掉，事由记进关系网络。城主只许从这里写 */
	XWCORE_API void SetGovernor(FXWWorld& World, FCityHandle City, FPersonHandle Person, FName Reason);

	/** 这个文明的君主（关系网络的职守「君主」）；没有返回空 */
	XWCORE_API FPersonHandle GetMonarch(const FXWWorld& World, FCivilizationHandle Civ);
	/** 君主跟上首都城主（首都城主换人、首都换城之后调；没有首都就撤掉） */
	XWCORE_API void SyncMonarch(FXWWorld& World, FCivilizationHandle Civ);


	/**
	 * 这座城城主在某一维上的缩放倍率。
	 * 城主空缺 → **0**（拿不到）；`ScaleBy == None` 且有城主 → 1。
	 */
	XWCORE_API float GetLordScale(FCityHandle City, EScalingAttribute ScaleBy, const FXWWorld& World);

	/**
	 * 城主在任：有城主、人还在，而且人在城里（出城期间不算在任：没有城主加值、忠诚度没有「城主」那一项、城的指令由王代下；玩家介入 C-1b）。
	 * 主角例外（门·全在之身·无所不至）：出城照样在任。城主出城不算空缺，不触发继承
	 */
	XWCORE_API bool IsGovernorPresent(FCityHandle City, const FXWWorld& World);

	/**
	 * 这座城吃到多少这种加成：首都吃君主那一份、其他城吃城主那一份，按本城城主缩放。
	 * 没有政体、政体在换体制的冷却里、城主空缺或不在任 → 0。
	 * @param Yield 只对 `CityYield` 有意义；其余传 `Num`
	 */
	XWCORE_API float SumCityEffect(FCityHandle City, ELordEffectType Type,
		const FXWWorld& World, EYieldType Yield = EYieldType::Num);

	/** 按当前政体的继承规则给这座城挑城主。挑不出来（城里没人）返回无效句柄 */
	XWCORE_API FPersonHandle PickSuccessor(FCityHandle City, const FXWWorld& World);

	/**
	 * 每回合补城主。⚠️ 没有政体的文明跳过（律令之前没有城主）。
	 * 空缺的城：开国者（`FCity::Founder`）还活着就先由他当，然后清掉这个标记；否则按继承规则。
	 * @return 这一回合补上了几座城
	 */
	XWCORE_API int32 TickSuccession(FXWWorld& World);
}
