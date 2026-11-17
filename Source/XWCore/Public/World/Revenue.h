// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"
#include "World/YieldTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 上交、俸禄与截留（第一版落地 L4，2026-10-25 用户定；系统卡 LAND.Yields 产出「三级持有」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 三级 | 人、城、国库；首都的城持有就是国库（`XWHoldings::OfCity`）。城的产出、维护、本城的花销走城库 |
 * | 俸禄 | 有职位的人与城主每回合从他住的城的库领（首都的从国库）；城库发不出就欠饷：计数「欠饷」、对城主（首都是王）怨恨、意愿降 |
 * | 上交 | 首都以外的城结完账以后，金币、信仰、神性按比例 × 本回合产出交国库（用户定问题 1 乙：正税）；比例看国策（轻 / 中 / 重，没立按中），请示准了降一档；被围、和首都之间的路断了不交 |
 * | 截留与贪 | 上交的那一刻：城主意愿 < 0 截留一份（留在城里）；贪心按性格「贪」、恩、监察、把柄、他要养的人、集权，贪一份进他的个人持有（暗中） |
 * | 年账 | 每座城今年该交、交了、截留、贪多少；年头翻页，发「年账」（奏章听它，贪的人一定瞒） |
 * | 战利品 | 攻下一座城：城库 70% 进攻方国库、30% 进第一个进城的人；首都被攻下，国库的一半照这样分 |
 * | 继承 | 人死了个人持有的金币、信仰：配偶一半、其余成年子女平分，都没有归他住的城 |
 */

/** 一座城的上交账：今年与去年（L4-2、L4-4） */
struct FCityRevenue
{
	FYields Due;
	FYields Paid;
	FYields Withheld;
	FYields Graft;
	/** 今年贪了的城主（最后一个） */
	FPersonHandle Grafter;
	FYields LastDue;
	FYields LastPaid;
	FYields LastWithheld;
	FYields LastGraft;
	FPersonHandle LastGrafter;
	/** 城库连着几个回合是负的（请示少交看它） */
	int32 NegativeTurns = 0;
	/** 上一次拨款的回合（讨价还价档的城主这一年拨过款才照建城规划，L4-8） */
	int32 LastSubsidyTurn = INDEX_NONE;
	/** 赈灾到哪回合（内容审核第 1 批）：之前这座城安宁加一些（敕令那边按它给效果） */
	int32 ReliefUntil = INDEX_NONE;
	/** 大赦到哪回合（内容审核第 1 批，用户 11-12 加）：之前这座城安宁加一些（民心回暖，敕令那边按它给效果） */
	int32 AmnestyUntil = INDEX_NONE;
	/** 多抽（内容审核第 2 批，用户 11-12 定甲）：封君今年从这座城多拿的金币（也算进「贪」）、是谁；去年的那一份巡察查 */
	float FiefSkim = 0.0f;
	FPersonHandle FiefSkimmer;
	float LastFiefSkim = 0.0f;
	FPersonHandle LastFiefSkimmer;

	friend FArchive& operator<<(FArchive& Ar, FCityRevenue& R)
	{
		Ar << R.Due << R.Paid << R.Withheld << R.Graft << R.Grafter;
		Ar << R.LastDue << R.LastPaid << R.LastWithheld << R.LastGraft << R.LastGrafter << R.NegativeTurns << R.LastSubsidyTurn;
		Ar << R.ReliefUntil;   // 内容审核第 1 批
		Ar << R.AmnestyUntil;   // 存档 201
		Ar << R.FiefSkim << R.FiefSkimmer << R.LastFiefSkim << R.LastFiefSkimmer;   // 存档 201
		return Ar;
	}
};

/** 全世界的上交、俸禄状态（存档一段） */
struct FWorldRevenue
{
	TMap<FCityHandle, FCityRevenue> Cities;
	/** 罚俸到哪回合 */
	TMap<FPersonHandle, int32> DockedUntil;
	/** 巡查查出、还能追缴的金币 */
	TMap<FPersonHandle, float> Exposed;

	friend FArchive& operator<<(FArchive& Ar, FWorldRevenue& R)
	{
		XWArchive::SerializeSorted(Ar, R.Cities);
		XWArchive::SerializeSorted(Ar, R.DockedUntil);
		XWArchive::SerializeSorted(Ar, R.Exposed);
		return Ar;
	}
};

/** 参数（`Params.csv` 的 Revenue 段） */
struct FRevenueParams
{
	/** 上交比例：轻 · 中（没立国策）· 重 */
	float TaxLight = 0.15f;
	float TaxMedium = 0.2f;
	float TaxHeavy = 0.3f;
	/** 年头按档：重 → 城主、城里的人对王好感 −；轻 → + */
	float HeavyGovernorAffection = 5.0f;
	float HeavyPeopleAffection = 1.0f;
	float LightGovernorAffection = 3.0f;
	float LightPeopleAffection = 1.0f;
	/** 请示少交：城库连着几回合是负的就请示；准了降一档几年 */
	int32 RemissionNegativeTurns = 4;
	float RemissionYears = 2.0f;
	/** 截留率 = min(上限, −意愿 ÷ 它) */
	float WithholdDivisor = 60.0f;
	/** 个人目标「敛财」（L8c6-7）：截留时意愿 −、贪心 ×（1 + ） */
	float GoalWealthWill = 10.0f;
	float GoalWealthGreed = 0.5f;
	float WithholdMax = 0.5f;
	/** 贪率 = 底 × 贪心 ×（1.5 − 集权），夹在 0 ~ 上限；监察、把柄各 ×(1 − 它)，每养一个人 ×(1 + 它) */
	float GraftBase = 0.2f;
	float GraftMax = 0.3f;
	float GraftCensor = 0.3f;
	float GraftLeverage = 0.3f;
	float GraftDependents = 0.1f;
	/** 俸禄（每回合）：二级职位、城主、近臣、监察 · 三级 */
	float SalaryOfficial = 0.25f;
	float SalaryRetainer = 0.2f;
	/** 市民工钱（L9c 交易第二轮，用户定 5）：城里每个成年市民每回合拿这么多金币，凭空进他的个人持有（新钱，不从城库扣） */
	float CitizenWage = 0.07f;
	/** 差事工钱（L9c 货物流通收拢 G10，用户定：各种让人去做的事都发工资）：在外办差事、外派工作的人每回合拿这么多（新钱，事由 ErrandWage） */
	float ErrandWage = 1.05f;
	/** 城的金币产出（地块、建筑、专家……合计）× 这个（L9c 交易第二轮：个人收入分走一部分，补回国库） */
	float GoldYieldScale = 1.12f;
	/** 欠饷：每回合对城主（首都是王）怨恨 +，连着欠满这么多回合以后不再加（意愿那一项在 Authority 段）；维护费至少这么多的人城库负了也算欠饷 */
	float ArrearsResentment = 1.0f;
	int32 ArrearsResentmentTurns = 4;
	float ArrearsUpkeepMin = 0.5f;
	/** 战利品：攻方国库拿几成（其余给第一个进城的人）；首都被攻下国库分出去几成 */
	float LootTreasuryShare = 0.7f;
	float CapitalLootShare = 0.5f;
	/** 战利品先归他（第一版落地 L7b，用户定 6 甲）：第一个进城的人意愿 ≥ 0 就把他那一份的这么多献给王（王的个人持有），意愿 < 0 全留、记成他的贪 */
	float LootGiftShare = 0.5f;
	/** 欠饷让心气下降（L7b）：每欠一回合愤怒 +，补发了把这些退回去 */
	float ArrearsAnger = 5.0f;
	/** 继承：配偶拿几成 */
	float InheritSpouseShare = 0.5f;
	/** 罚俸几年、怨恨 +；追缴怨恨 +；巡查查出贪污的轻蔑 + */
	float DockPayYears = 2.0f;
	float DockPayResentment = 5.0f;
	float RecoverResentment = 10.0f;
	float GraftContempt = 15.0f;
	/** 贪污：比例 × (这个 − 中央集权度)（第一版落地 L9c-E1 从代码挪来） */
	float GraftCentralizationBase = 1.5f;
};

namespace XWRevenue
{
	XWCORE_API const FCityRevenue* Find(const FXWWorld& World, FCityHandle City);

	/** 这座城现在的上交比例：国策（轻 / 重，没立按中），减免降一档（L4-2） */
	XWCORE_API float GetTaxRate(const FXWWorld& World, FCityHandle City);
	/** 这回合交不上：被围，或和首都之间的路断了（本国、盟国、无主的格能走，交战国的格和交战国的人站的格不能走，用户定问题 2 甲） */
	XWCORE_API bool IsCutOff(const FXWWorld& World, FCityHandle City);
	/** 城主的截留率、贪率（L4-4） */
	XWCORE_API float GetWithholdRate(const FXWWorld& World, FPersonHandle Governor);
	XWCORE_API float GetGraftRate(const FXWWorld& World, FPersonHandle Governor);
	/** 他每回合的俸禄（没有职位、不是城主、王、罚俸中：0） */
	XWCORE_API float GetSalary(const FXWWorld& World, FPersonHandle Person);
	/** 神性俸（每年）：各官职的品级神性之和（2.0 落地 B7-6）；没有金币俸的就没有 */
	XWCORE_API float GetSalaryDivinity(const FXWWorld& World, FPersonHandle Person);

	/** 城结完账以后（XWWorld 每座城调一次）：发俸、上交（截留、贪）、记城库负了几回合；Earned = 这回合这座城实际进账的产出 */
	XWCORE_API void SettleCity(FXWWorld& World, FCityHandle City, const FYields& Earned);
	/** 回合结束：规则兜底的王给负了的城拨款 */
	XWCORE_API void TickTurn(FXWWorld& World);
	/** 年头：上交档的人心、减免倒数、年账翻页并发「年账」 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 请示少交准了（动词 `GrantRemission`）：这座城降一档 `RemissionYears` 年 */
	XWCORE_API bool CanGrantRemission(const FXWWorld& World, FCivilizationHandle Civ, FCityHandle City);
	XWCORE_API bool GrantRemission(FXWWorld& World, FCivilizationHandle Civ, FCityHandle City);

	/** 巡查查出他贪了多少（奏章那边调）；追缴（敕令）最多追回这么多 */
	XWCORE_API void NoteExposed(FXWWorld& World, FPersonHandle Person, float Gold);
	XWCORE_API float GetExposed(const FXWWorld& World, FPersonHandle Person);
	/** 这个人在这座城被欠了几年俸（关系网络计数 `Arrears`；只读，C3 第 9 步警报、第 14 步教廷） */
	XWCORE_API int32 GetArrears(const FXWWorld& World, FPersonHandle Person, FCityHandle City);
	/** 追缴：他的个人持有 → 国库，最多查出的数；返回追回多少 */
	XWCORE_API float Recover(FXWWorld& World, FPersonHandle Person);
	/** 记一笔拨款（敕令「拨款」、规则兜底的王补平） */
	XWCORE_API void NoteSubsidy(FXWWorld& World, FCityHandle City);
	/** 经手人贪的（内容审核第 1 批：赈灾、采买）：这一笔记进那座城今年的年账「贪」，贪的人记成他；巡察照年账查 */
	XWCORE_API void NoteGraft(FXWWorld& World, FCityHandle City, FPersonHandle Person, float Gold);
	/** 赈灾的钱到了（内容审核第 1 批）：记到哪回合 */
	XWCORE_API void NoteRelief(FXWWorld& World, FCityHandle City, int32 UntilTurn);
	/** 大赦过的城（用户 11-12 加）：记到哪回合 */
	XWCORE_API void NoteAmnesty(FXWWorld& World, FCityHandle City, int32 UntilTurn);
	/** 罚俸：几年不领俸 */
	XWCORE_API void DockPay(FXWWorld& World, FPersonHandle Person);
	/** 他在罚俸吗 */
	XWCORE_API bool IsDocked(const FXWWorld& World, FPersonHandle Person);
	/** 特赦、大赦（内容审核第 1 批）：罚俸停；bClearExposed 时查出的贪污也不再追缴 */
	XWCORE_API void Pardon(FXWWorld& World, FPersonHandle Person, bool bClearExposed);
}
