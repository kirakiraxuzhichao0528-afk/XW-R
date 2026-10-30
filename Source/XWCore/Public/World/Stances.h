// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 立场：对国家的认同、对君主与城主的忠诚、对神的信仰度（重做落地 1c，2026-10-17 用户定）
 * ============================================================================
 *
 * 存在关系网络里（`World/Network.h`），这里只放立场自己的规则。分工见关系网络卡「模块分工」：
 * 事件引起的立场变化在人际的事件表（`RelationEvents.csv`，比如城被占后对新文明的认同从 10 起），
 * 淡忘在关系网络，这里管信仰入口和每年的漂移。
 *
 * 【信仰入口】改信一律走 `SetBelief`：新神的信仰升到至少 60，别的神里不低于它的压到它减 10，
 *   保证「信仰度最高且 ≥ 50 的那位」就是他信的神；它记在 `FPerson::MainGod`（缓存，只有 SetBelief 写，1c-b 用户定乙）。
 * 【每年】信仰：正信的那位 +2 到 100，别的神回落 5%；认同：本文明 +2 到 80（没有就从 50 起），
 *   主信的神是别国主神时对那国 +2、不是本国主神时对本国 −2，对别国的认同一年没有新来源就回落 5；
 *   忠诚：对本文明的王和本城城主，往目标靠近 20%（新君主直接取目标值）。
 * ============================================================================
 */

/** 立场的数值（`Params.csv` 的 Stances 段） */
struct FStancesParams
{
	float FaithOnConvert = 60.0f;
	float FaithDevotionPerYear = 2.0f;
	float FaithMax = 100.0f;
	/** 不信的神每年回落的比例（百分数） */
	float FaithCoolingPercent = 5.0f;
	float IdentityStart = 50.0f;
	float IdentityPerYear = 2.0f;
	float IdentityMax = 80.0f;
	/** 主信的神是别国的主神：对那国的认同每年 + 这么多（1e-2a） */
	float IdentitySharedFaithPerYear = 2.0f;
	/** 主信的神不是本国主神：对本国的认同每年 − 这么多（1e-2a） */
	float IdentityOtherFaithPerYear = 2.0f;
	/** 对不是本国的文明的认同：过去一年里没有新来源就每年回落这么多（1e-2a） */
	float IdentityCoolingPerYear = 5.0f;
	float LoyaltyBase = 30.0f;
	float LoyaltyRespect = 0.3f;
	float LoyaltyAffection = 0.2f;
	float LoyaltyTrust = 0.2f;
	float LoyaltyFear = 0.2f;
	float LoyaltyResentment = -0.4f;
	float LoyaltyHatred = -0.6f;
	/** 每年往目标靠近多少（0~1） */
	float LoyaltyApproach = 0.2f;
	/** 信仰：对一位神到这么多（且最高）才算信它（第一版落地 L9c-E1 从代码挪来） */
	float FaithLine = 50.0f;
	/** 信仰：不再信任何神时，过线的压到这么多（第一版落地 L9c-E1 从代码挪来） */
	float FaithDropTo = 40.0f;
};

namespace XWStances
{
	/** 改信（唯一能写 `FPerson::MainGod` 的地方）；God 为空 = 不再信任何神。Reason 记进信仰的来源 */
	XWCORE_API void SetBelief(FXWWorld& World, FPersonHandle Person, FGodHandle God, FName Reason);

	/** 他对这位神的信仰度（没有 = 0） */
	XWCORE_API float GetFaith(const FXWWorld& World, FPersonHandle Person, FGodHandle God);

	/** 他对这个文明的认同（没有 = 0） */
	XWCORE_API float GetIdentity(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ);

	/**
	 * 加减对一位神的信仰度（累积型来源，如皈依神启，重做落地 1h）；夹在 0 ~ FaithMax，同一事由并成一条来源。
	 * 加完若「信仰度最高且 ≥ 50 的那位」变了，由这里调 SetBelief 改信。返回加完的信仰度
	 */
	XWCORE_API float AddFaith(FXWWorld& World, FPersonHandle Person, FGodHandle God, float Delta, FName Reason, FPersonHandle By = FPersonHandle());   // By：谁造成的（传教的人；神注视读，L9c）

	/** 他主信哪位：读缓存 `FPerson::MainGod`（= 信仰度最高且 ≥ 50 的那位，由 SetBelief 维持） */
	XWCORE_API FGodHandle GetMainGod(const FXWWorld& World, FPersonHandle Person);
	/** 这座城的主流信仰：城里主信各位神的人按信仰度加总，最多的那位；平了返回空（2026-10-26 拆环，从传教挪来，传教的 `GetMajorityGod` 转调它） */
	XWCORE_API FGodHandle GetCityMajorityGod(const FXWWorld& World, FCityHandle City);

	/** 按信仰度现算的主信：信仰度最高且 ≥ 50 的那位（与缓存 MainGod 应当永远一致） */
	XWCORE_API FGodHandle GetMainGodByFaith(const FXWWorld& World, FPersonHandle Person);

	/** 诊断：活人里「按信仰度算的主信」和缓存 `MainGod` 对不上的有几个（应当永远是 0）；OutLines 写前几个 */
	XWCORE_API int32 CountBeliefMismatches(const FXWWorld& World, TArray<FString>& OutLines);

	/** 对君主（王或城主）忠诚的目标值：基础 + 尊敬、好感、信任、畏惧 − 怨恨、仇恨（读人际的 `GetEffective`） */
	XWCORE_API float GetLoyaltyTarget(const FXWWorld& World, FPersonHandle Person, FPersonHandle Ruler);

	/** 每年的漂移（年头由 `FXWWorld` 判断，见关系网络卡「模块分工」）：信仰、认同、忠诚 */
	XWCORE_API void TickYear(FXWWorld& World);

	/**
	 * 入籍（重做落地 1e-2c-2）：给他对这个文明的身份「国民」（排他，旧国的自动撤掉），对它的认同提到至少 MinIdentity。
	 * 每年补身份（至少 50）、收留（至少 30）都走这里；被攻占的人由人际事件表给身份，认同照旧从 10 起
	 */
	XWCORE_API void Naturalize(FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ, float MinIdentity, FName Reason);
}
