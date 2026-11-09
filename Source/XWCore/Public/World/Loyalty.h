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
 *   其余的人跟城换国。政体第 5 步落地后票数按政体（体制表 `Regimes.csv`，5f），见倒戈卡。
 *
 *   没倒戈、城里过半的人对本国认同 < `DisbandIdentityBelow`：散伙 —— 城脱离本国，成了无信仰之城（与文明覆灭同一种城），
 *   忠于本国的人出城，其余的人留在城里变成无归属的人。
 *
 *   驻军（1e-2c）：城里心向本国、站得起来的人按序列算强度，每年让心向别国的人畏惧本国王（进忠诚），
 *   没被压服的心向别国者是抵抗者：按几率变成反抗者（失控者），并让城的产出打折。没有固定期限，全看认同与畏惧。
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

	/** 民心低走倒戈（2.0 落地 B7-10，世界构造第十一节第 7 条）：倒戈门槛、散伙线各乘这一档的数（太平、平静、不安、骚动、疯乱） */
	float DefectLineByMorale[5];
	float DisbandLineByMorale[5];

	/** 对王的忠诚低于这个才可能倒向外国；达到才算忠于本国 */
	float LeanLoyaltyBelow;

	/** 散伙：对本国认同低于这个的人… */
	float DisbandIdentityBelow;

	/** …超过城里本国的人的这个比例（按人头），又没有倒戈，城就散伙 */
	float DisbandShare;

	/** 驻军压服（1e-2c）：心向别国的人对本国王的畏惧每年 + 这个 × 驻军强度 ÷ 心向别国的人数… */
	float GarrisonFearPerStrength;

	/** …每年最多 + 这么多 */
	float GarrisonFearMax;

	/** 被压的人恐惧（心境）每年 + 这么多 */
	float GarrisonTerrorPerYear;

	/** 对本国王的畏惧到这个就算被压服，不再是抵抗者 */
	float CowedFear;


	/** 攻下的城（第 5 步 5k，用户定）：攻下后几年内能下令怀柔 / 镇压 / 教化（三选一，一次）；怀柔、教化管几年 */
	int32 PacifyWindowYears;
	int32 PacifyYears;
	/** 怀柔：这几年城的各项产出 + 这么多 %（负数）；城里的人每年对新王好感、信任 + */
	float ConciliateYieldPct;
	float ConciliateAffection;
	float ConciliateTrust;
	/** 镇压：处死几个最心向别国的人；其余人对新王恐惧 +、恐惧心境 +；死者的亲属与好友对城主、新王仇恨 + */
	int32 SuppressCount;
	float SuppressFear;
	float SuppressTerror;
	float SuppressHatred;
	/** 教化：这几年城里的人每年对本国主神信仰度 + */
	float EdifyFaith;

	/** 城的全部产出 ×（1 − 这个 × 抵抗者占比） */
	float ResistYieldPenalty;
	/** 城主平乱挑「教化」的权 = 这个 + EdifyPickFaith × 信仰度 ÷ 100（第一版落地 L9c-E1 从代码挪来） */
	float EdifyPickBase = 0.8f;
	/** 城主平乱「教化」：信仰度的权（第一版落地 L9c-E1 从代码挪来） */
	float EdifyPickFaith = 0.45f;
};

/** 本国对一座城的照料：本城的人对本国的认同每年 + 几（负数是扣） */
struct FCityCare
{
	float Buildings = 0.0f;      // 建筑（`Buildings.csv` 的 IdentityPerYear）
	float Governance = 0.0f;     // 政体与政令（CityIdentity、GarrisonIdentity，按城主缩放）

	float GetTotal() const { return Buildings + Governance; }
};

/** 一座城的驻军与抵抗（1e-2c，全由关系网络推出） */
struct FCityGarrison
{
	/** 城里本国的人（不数怪物） */
	int32 People = 0;
	/** 心向别国的人：对某个外国的认同 > 对本国的认同 */
	int32 Leaning = 0;
	/** 抵抗者：心向别国、对本国王的畏惧还没到 `CowedFear` */
	int32 Resisters = 0;
	/** 驻军强度：心向本国、站得起来的人按序列的系数之和（序列表 `GarrisonWeight`） */
	float Strength = 0.0f;

	float GetResistShare() const { return People > 0 ? (float)Resisters / (float)People : 0.0f; }
};

/** 一座城现在的投票：票最多的那个外国、它拿到的票占比（没人倒向别国时为空、0） */
/** 攻下的城下的令（第 5 步 5k） */
enum class EPacifyResult : uint8
{
	Ok = 0,
	NoCity,
	NotCaptured,     // 不是攻下的城，或已过了能下令的年数
	AlreadyChosen,   // 这次攻下已经下过令了
	BadKind,         // 不是 Conciliate / Suppress / Edify
	EdifyForbidden,  // 本国没有主神
	Num
};

XWCORE_API const TCHAR* GetPacifyResultName(EPacifyResult Result);

struct FDefectionPoll
{
	FCivilizationHandle LeaningTo;
	float Share = 0.0f;
	/** 合起来投时有几座城（1 = 只有这座；5k 封建、贵族按领地） */
	int32 Cities = 1;
};

namespace XWLoyalty
{
	/**
	 * 攻下的城下令（第 5 步 5k，用户定）：攻下后 `PacifyWindowYears` 年内，三选一、一次。
	 * Conciliate 怀柔：`PacifyYears` 年内产出打折，城里的人每年对新王好感、信任 + ·
	 * Suppress 镇压：当场处死对外国认同最高的 `SuppressCount` 人（城主、王除外），其余人恐惧，死者的亲属好友记仇 ·
	 * Edify 教化：`PacifyYears` 年内城里的人每年对本国主神信仰度 +（改了信，旧主的同信回拉就断了）
	 */
	XWCORE_API EPacifyResult CanPacify(const FXWWorld& World, FCityHandle City, FName Kind);
	XWCORE_API EPacifyResult Pacify(FXWWorld& World, FCityHandle City, FName Kind);

	/** 还能下令的回合数（0 = 不能了） */
	XWCORE_API int32 GetPacifyTurnsLeft(const FXWWorld& World, FCityHandle City);

	/** 每回合：AI 的城按城主性格选（念旧情 → 怀柔、记仇 → 镇压、信仰度高 → 教化） */
	XWCORE_API void TickTurnPacify(FXWWorld& World);

	/** 每年：怀柔、教化在管的城结算 */
	XWCORE_API void TickYearPacify(FXWWorld& World);

	/** 本国对这座城的照料（每年） */
	XWCORE_API FCityCare GetCityCare(FCityHandle City, const FXWWorld& World);

	/** 这座城现在投票的话倒向谁、多少票（观察层、读数、建筑的「全城没人倒向别国」都用它） */
	XWCORE_API FDefectionPoll Poll(FCityHandle City, const FXWWorld& World);

	/** 这座城的驻军与抵抗（产出打折、观察层、读数用） */
	XWCORE_API FCityGarrison GetGarrison(FCityHandle City, const FXWWorld& World);

	/**
	 * 每年、立场之前（1e-2c）：驻军压服 —— 心向别国的人对本国王的畏惧 +、恐惧 +。
	 * 放在立场前，立场算忠诚时就看得到这份畏惧，刚打下的城第一个年头就能压住
	 */
	XWCORE_API void TickYearPressure(FXWWorld& World);

	/**
	 * 每年、民心之后：邻国吸引、本国照料写进认同（放在立场后，免得挡住入籍时的起始认同），
	 * 再抵抗（抵抗者按几率变反抗者）、投票，过线的城倒戈（编年史「城倒戈」），没倒戈但人心散了的城散伙（编年史「城散伙」）
	 */
	XWCORE_API void TickYearJudge(FXWWorld& World);
}
