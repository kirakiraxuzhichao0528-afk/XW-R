// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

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
