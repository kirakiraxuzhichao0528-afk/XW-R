// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 倒戈（重做落地 1e-2，2026-10-18 就地改写原忠诚度；卡片 LAND.Loyalty「倒戈」）
 * ============================================================================
 *
 * 城归谁，由城里的人对国家、对王的立场推出（立场存在关系网络里）：
 *
 *   一个人倒向外国 X：对 X 的认同 > 对本国的认同，且对王的忠诚 < `LeanLoyaltyBelow`（没有王时不看忠诚）
 *   忠于本国：对本国的认同不低于对任何外国的认同，且对王的忠诚够（没有王时不看）；其余算中立
 *
 *   每年投票：城主占 `GovernorShare`（城主不在任时归市民），市民平分其余；
 *   倒向同一国的票 > `DefectThreshold` 就倒向它 —— 忠于本国的人出城（出不了城的算中立，跟城走），
 *   其余的人跟城换国。政体第 5 步落地后票数按政体（`Policies.json` 的 `defection`），见倒戈卡。
 *
 *   没倒戈、城里过半的人对本国认同 < `DisbandIdentityBelow`：散伙 —— 城脱离本国，成了无信仰之城（与文明覆灭同一种城），
 *   忠于本国的人出城，其余的人留在城里变成无归属的人。
 *
 *   每年还把城对人心的拉扯写进认同：邻国吸引（外国公民压力大过本国时）、本国的照料（建筑、政令、信条、
 *   厌战、犹格信仰动荡，数据里都是每年的值）。
 * ============================================================================
 */

/** 倒戈的可调参数（数值全在 `Params.csv` 的 Loyalty 段） */
struct FLoyaltyParams
{
	/** 公民压力：每个邻近城市贡献 人口 ÷ 距离 × 这个系数（本城自己的人口算本国一份） */
	float CitizenPressureScale;

	/** 超过这个距离的城市不再施压（文明6 原值 9 格） */
	int32 CitizenPressureRange;

	/** 邻国吸引：城里每人对一个外国的认同每年最多 + 这么多 */
	float PullMaxPerYear;

	/** 城主占全城票的比例（政体没写时的默认值，用户定 0.4） */
	float GovernorShare;

	/** 倒向同一国的票超过这个比例就倒戈（用户定过半） */
	float DefectThreshold;

	/** 对王的忠诚低于这个才可能倒向外国；达到才算忠于本国 */
	float LeanLoyaltyBelow;

	/** 散伙：对本国认同低于这个的人… */
	float DisbandIdentityBelow;

	/** …超过城里本国的人的这个比例（按人头），又没有倒戈，城就散伙 */
	float DisbandShare;
};

/** 本国对一座城的照料：本城的人对本国的认同每年 + 几（负数是扣） */
struct FCityCare
{
	float Buildings = 0.0f;      // 建筑（`Buildings.csv` 的 IdentityPerYear）
	float Governance = 0.0f;     // 政体与政令（CityIdentity、GarrisonIdentity，按城主缩放）
	float Creeds = 0.0f;         // 万神殿信条（CityIdentity）
	float WarWeariness = 0.0f;   // 厌战
	float FaithUnrest = 0.0f;    // 犹格的城信仰动荡

	float GetTotal() const { return Buildings + Governance + Creeds + WarWeariness + FaithUnrest; }
};

/** 一座城现在的投票：票最多的那个外国、它拿到的票占比（没人倒向别国时为空、0） */
struct FDefectionPoll
{
	FCivilizationHandle LeaningTo;
	float Share = 0.0f;
};

namespace XWLoyalty
{
	/** 本国对这座城的照料（每年） */
	XWCORE_API FCityCare GetCityCare(FCityHandle City, const FXWWorld& World);

	/** 这座城现在投票的话倒向谁、多少票（观察层、读数、建筑的「全城没人倒向别国」都用它） */
	XWCORE_API FDefectionPoll Poll(FCityHandle City, const FXWWorld& World);

	/**
	 * 每年（年头由 `FXWWorld` 判断，民心之后）：先把邻国吸引、本国照料写进认同，再给每座城投票，
	 * 过线的城倒戈（编年史「城倒戈」），没倒戈但人心散了的城散伙（编年史「城散伙」）
	 */
	XWCORE_API void TickYear(FXWWorld& World);
}
