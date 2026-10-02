// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
class FEntityRegistry;
struct FPerson;

/**
 * 外交关系（外交 · 远古部分 w1，2026-10-02，计划 `docs/基地/3-计划/外交.md`）。
 *
 * 每两个文明之间一档关系，记在双方的 `FCivilization::Relations` 里（没记 = 和平）。开局全部和平。
 *   和平：不能互相攻击，控制区不挡人。
 *   戒备：不能互相攻击，但控制区照样挡人（w5 的「领土不让进」也挂在这一档）。
 *   交战：敌对——能打、能占城、控制区挡人。
 * 怪物和谁都敌对（怪物之间除外）；失控者和谁都敌对；没有文明的人和文明之间照旧敌对（用户定甲）；
 * 都没文明的两个人：信同一位神才是友方。
 */
enum class EDiplomaticState : uint8
{
	Peace = 0,   // 和平
	Guarded,     // 戒备
	War,         // 交战

	Num
};

XWCORE_API const TCHAR* GetDiplomaticStateName(EDiplomaticState State);

namespace XWDiplomacy
{
	/** 两个文明之间的关系；同一个文明或有一方无效 → 和平 */
	XWCORE_API EDiplomaticState GetState(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);
	XWCORE_API EDiplomaticState GetState(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);

	/** 改关系（双方一起改）。只是底层开关——宣战、议和的规则在 w2 */
	XWCORE_API bool SetState(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State);

	XWCORE_API bool IsAtWar(const FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B);

	/** 两个人是不是敌对（能不能打、能不能处决、术式算不算敌方） */
	XWCORE_API bool AreHostile(const FEntityRegistry& Entities, const FPerson& A, const FPerson& B);
	XWCORE_API bool AreHostile(const FXWWorld& World, const FPerson& A, const FPerson& B);

	/** Other 的控制区挡不挡 Viewer：敌对的挡，戒备的也挡 */
	XWCORE_API bool BlocksZoneOfControl(const FEntityRegistry& Entities, const FPerson& Viewer, const FPerson& Other);
}
