// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 传教（ER-6-11e，规格 04「传教」，旧 H-127）。
 *
 * 不做文明6 的压力池：城里每个人有 `MainGod`，传教直接判定「把谁转过来」。
 * 两个数：**守信**（被转的人，随序列涨，城主 ×2；没信仰的人也这么算）与**布道**（传教的人，吃有效智力）。
 */

/** 传教参数（`Params.csv` 的 Faith 段，数值占位） */
struct FFaithParams
{
	/** 守信的序列曲线：凡人 | 初阶 | 中阶 | 高阶 | 圣徒 | 天使 | 准神（神按准神） */
	float KeepByRank[6];   // 凡人 · 信徒 · 司祭 · 主教 · 天使 · 准神（神按准神）；守信待教体重做时删（用户 2026-10-19）

	/** 城主的守信在序列之上再乘几 */
	float GovernorKeepMultiplier;

	/** 守信以信仰度为底（重做落地 1h）：序列曲线 × 对主信那位神的信仰度 ÷ 这个数（= 改信时给的信仰度，刚改信的人守信就是序列曲线） */
	float KeepFaithPivot;
	/** 没信仰的人守信按这个信仰度算（用户定甲：比刚改信的人好转一倍） */
	float KeepFaithlessFaith;

	/** 布道 = 有效智力 × 这个倍率（社会树加成以后再接） */
	float PreachMultiplier;

	/** 传教要几回合（e-b） */
	int32 MissionTurns;

	// --- 被动传播（e-c）---

	/** 几格内（市中心之间）的别文明的城受压 */
	int32 PassiveRadius;
	/** 施压城的权重（三档取最高、不叠加）：有主流 / 有圣地 / 圣城（首都） */
	float PassiveWeightMajority;
	float PassiveWeightHolySite;
	float PassiveWeightHolyCity;
	/** 两城之间每条商路再加多少 */
	float PassiveWeightPerTradeRoute;
	/** 几率 = 权重和 × 这个百分数，封顶 `PassiveChanceCap` 百分数 */
	float PassiveChancePerWeight;
	float PassiveChanceCap;
	/** 被动传播转谁（1h）：守信 ×（1 − 这个 × 对那位神所在文明的认同 ÷ 100），挑最低的 */
	float PassiveIdentityPull;

	/** 皈依神启（1h）：没信仰的圣地专家每回合对本国主神的信仰度加多少（有巨石阵见 `FWonderParams::StonehengeConversionFaithPerTurn`） */
	float ConversionFaithPerTurn;

	/** 信仰动荡几回合没下令就按迁徙（e-d）；犹格文明的城不设到期（玩家介入 B-b） */
	int32 UnrestTurns;

	/** 犹格文明的城信仰动荡期间：全部产出乘这个数（B-b，占位） */
	float YogUnrestYieldMultiplier;
	/** 同上，本城的人对本国认同每年再扣多少（B-b；重做落地 1e-2b 由每回合忠诚度改来） */
	float YogUnrestIdentityPerYear;
};

/** 对信仰动荡下令的结果（e-d） */
enum class EUnrestOrderResult : uint8 { Ok = 0, NoCity, NotInUnrest, Num };

XWCORE_API const TCHAR* GetUnrestOrderResultName(EUnrestOrderResult Result);

/** 开始传教失败的原因（e-b） */
enum class EPreachResult : uint8
{
	Ok = 0,
	NoPerson,
	NotOnMap,        // 要站在地图上
	Incapacitated,   // 倒下了
	NotEligible,     // 怪物、失控者、没文明或没信仰
	NotUnlocked,     // 文明还没解开「秘传」（规则 Missionary）
	NoCity,
	OwnCity,         // 只能对别的文明的城
	NotAdjacent,     // 要站在城周围一格
	AlreadyActed,    // 这回合已经行动过（攻击次数不满）

	Num
};

XWCORE_API const TCHAR* GetPreachResultName(EPreachResult Result);

/** 传教的预估（玩家介入 E-6c1，确认卡用）：照现在的布道和城里的人，按判定的同一套算 */
struct FPreachPreview
{
	float Preach = 0.0f;
	/** 城里不信传教者那位神的人（没信仰的也算；门之钥不改信，不算在内） */
	int32 Unbelievers = 0;
	/** 照现在判定能转几个 */
	int32 Converted = 0;
	/** 再多转一个，布道还差多少（要严格大于守信之和）；没有下一个人 = -1 */
	float NextGap = -1.0f;
};

namespace XWMissionary
{
	/** 这个人的守信（e-a）：序列曲线，是某座城的城主再 ×`GovernorKeepMultiplier`；怪物返回 0 */
	XWCORE_API float GetKeep(const FXWWorld& World, FPersonHandle Person);

	/** 这个人的布道（e-a）：有效智力（含装备与被动术式）× `PreachMultiplier`；怪物返回 0 */
	XWCORE_API float GetPreach(const FXWWorld& World, FPersonHandle Person);

	/** 能不能对这座城开始传教（e-b） */
	XWCORE_API EPreachResult CanStart(const FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/**
	 * 开始传教（e-b）：记下目标城、进度清零，这一回合的行动用完（攻击次数、移动力清零）。
	 * 之后每回合结算 +1，满 `MissionTurns` 判定；期间移动、出手、进入战斗都打断（进度清零）。不花信仰（用户定）。
	 */
	XWCORE_API EPreachResult Start(FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/** 打断（清零）；没在传返回 false */
	XWCORE_API bool Interrupt(FXWWorld& World, FPersonHandle Person, const TCHAR* Why);   // Why = 原因代码（Attacked / SelfStopped / Moved / CityLost / Gone / LeftArea / EnteredBattle），记进编年史的 Id，显示名在文字表

	/**
	 * 判定一次（e-b）：城里不信传教者那位神的人（没信仰的也算），按守信从低到高逐个累加，
	 * 累加和小于布道就转过来（改信传教者的神）。@return 转了几个人
	 */
	XWCORE_API int32 Resolve(FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/** 照现在算一次判定会转几个人（玩家介入 E-6c1）：不改世界，与 `Resolve` 同一套挑人 */
	XWCORE_API FPreachPreview Preview(const FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/** 每回合结算（战斗之后）：还在传的人检查打断条件、进度 +1、满了判定 */
	XWCORE_API void TickPreaching(FXWWorld& World);

	/** 城的主流信仰（e-c；1h 起按信仰度）：每位神的分 = 主信它的人对它的信仰度之和，最高的那位；并列第一或没人信 → 空 */
	XWCORE_API FGodHandle GetMajorityGod(const FXWWorld& World, FCityHandle City);

	/** 一座城向别的城施压的权重（e-c）：主流 1 / 有圣地 2 / 圣城 4 取最高，再加两城之间每条商路 0.5；没有主流 → 0 */
	XWCORE_API float GetPassiveWeight(const FXWWorld& World, FCityHandle From, FCityHandle To);

	/**
	 * 被动传播（e-c，每回合结算、接在传教之后）：每座城把 `PassiveRadius` 格内其他城（本国的也算）的压力按主流神合计，
	 * 取压力最大的那位（并列按句柄序），按 权重和 × `PassiveChancePerWeight`%（封顶 `PassiveChanceCap`%）掷一次，
	 * 中了就转城里不信这位神的一个人：守信 ×（1 − `PassiveIdentityPull` × 对那位神所在文明的认同 ÷ 100）最低的（1h）。
	 * 主流信仰先对所有城取好快照再转。@return 这回合转了几个人
	 */
	XWCORE_API int32 TickPassiveSpread(FXWWorld& World);

	/**
	 * 皈依神启（2026-09-26；1h 从区域项目挪来、改成信仰度累积）：研出「ConvertFaithless」的文明，城里**没有信仰**的人在圣地当专家，
	 * 每回合对本国主神的信仰度 + `ConversionFaithPerTurn`（有巨石阵 + `FWonderParams::StonehengeConversionFaithPerTurn`），
	 * 到 50 且是最高的那位就改信（立场 `XWStances::AddFaith`）。@return 这一回合皈依了几个人
	 */
	XWCORE_API int32 TickConversion(FXWWorld& World);

	/** 这座城被动传播的半径：`PassiveRadius` + 信条 · 捎信（ER-6-11f b3） */
	XWCORE_API int32 GetPassiveRadius(const FXWWorld& World, FCityHandle From);

	/** 受压城按某位神、某个权重和掷的几率（0~1）：权重 × `PassiveChancePerWeight`%，本国神且有信条 · 蜕再乘，封顶 `PassiveChanceCap`%（ER-6-11f b3） */
	XWCORE_API float GetPassiveChance(const FXWWorld& World, FCityHandle Target, FGodHandle God, float Weight);

	/** 这个人传教要几回合：`MissionTurns` + 信条 · 火种，至少 1（ER-6-11f b3） */
	XWCORE_API int32 GetMissionTurns(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 信仰动荡（e-d，每回合结算、接在被动传播之后）：主流变成别的神、且那位神有文明 → 进入动荡（记神与回合）；
	 * 动荡中主流变回本国神 → 结束；主流又换成第三位神 → 改记那位、重新计时；满 `UnrestTurns` 没下令 → 按迁徙（犹格文明的城不到期，拖着受罚，B-b）。
	 */
	XWCORE_API void TickUnrest(FXWWorld& World);

	/** 杀光（e-d）：城里信动荡那位神的人全部处死，动荡结束，城不易主 */
	XWCORE_API EUnrestOrderResult Purge(FXWWorld& World, FCityHandle City);

	/**
	 * 迁徙（e-d）：城里没被转化的非凡者迁到本文明最近的、主流仍是本国神的城；没有这样的城就出城变成无文明的人
	 * （站到附近空格，往外最多 5 圈，找不到算死亡）。然后城易主给动荡那位神的文明（同占城，但不能摧毁）。
	 */
	XWCORE_API EUnrestOrderResult Migrate(FXWWorld& World, FCityHandle City);
}
