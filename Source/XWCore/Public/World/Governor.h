// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Progress/PolicyTypes.h"

class FXWWorld;
struct FCity;

/**
 * ============================================================================
 * 王与城主（Q-064；2026-09-26 随政体新逻辑重写，ER-6-4）
 * ============================================================================
 *
 * 【城主是真人】每座城一个，会死、会被俘，占人口。规格 09、附表「王与城主」。
 *
 * 【什么时候有城主】**律令之前没有**（开局没有政体）。建城的人记在 `FCity::Founder`，
 *    研出律令、有了政体之后：开国者还活着就由他当城主，否则按政体的继承规则选。
 *
 * 【政体给什么】首都城主与其他城城主各有称谓、各有加成（`FGovernmentDef`），
 *    加成 = 政体基础值 × `XWCombatStats::GetAttributeScale(城主四维)`。
 *
 * 【政令】王令全国生效、按首都城主缩放；城令每座城各自生效、按那座城自己的城主缩放。
 *    城主空缺的城拿不到城令与城主加成；首都城主空缺时王令全部无效（用户 2026-09-26 定）。
 *
 * 【⭐ 效果只有一个出口】所有消费点都走 `SumCityEffect` / `SumCivEffect` ——
 *    「某张政令到底生不生效」只有一个答案。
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

	/** 这个文明当前的政体。律令之前为 nullptr */
	XWCORE_API const FGovernmentDef* GetGovernmentOf(FCivilizationHandle Civ, const FXWWorld& World);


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
	 * 这座城吃到多少这种效果：城主加成（首都 / 其他）+ 王令（按首都城主）+ 城令（按本城城主）。
	 * ⚠️ `CapitalYield` 只对首都有意义，调用方自己判是不是首都。
	 * @param Yield 只对 `CapitalYield` / `CityYield` / `ImprovementYield` 有意义；其余传 `Num`
	 */
	XWCORE_API float SumCityEffect(FCityHandle City, EPolicyEffectType Type,
		const FXWWorld& World, EYieldType Yield = EYieldType::Num);

	/** 文明级的效果：只看王令，按首都城主缩放（征兵制、扶持新城） */
	XWCORE_API float SumCivEffect(FCivilizationHandle Civ, EPolicyEffectType Type,
		const FXWWorld& World);

	/** 按当前政体的继承规则给这座城挑城主。挑不出来（城里没人）返回无效句柄 */
	XWCORE_API FPersonHandle PickSuccessor(FCityHandle City, const FXWWorld& World);

	/**
	 * 每回合补城主。⚠️ 没有政体的文明跳过（律令之前没有城主）。
	 * 空缺的城：开国者（`FCity::Founder`）还活着就先由他当，然后清掉这个标记；否则按继承规则。
	 * @return 这一回合补上了几座城
	 */
	XWCORE_API int32 TickSuccession(FXWWorld& World);
}
