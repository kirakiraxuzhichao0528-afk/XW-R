// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 传教（ER-6-11e，规格 04「传教」，旧 H-127；第 5 步 5c 改成加信仰度）。
 *
 * 守信删掉（5c 用户定）：主动传教、被动传播都只给信仰度加点（`XWStances::AddFaith`），
 * 改不改信交给立场的现成规则——某位神的信仰度到 50 而且最高就改信。难不难转，看他对现主神的信仰度领先多少（借 Unciv 的压力差）。
 * 加的点数除以这个人的「抵御」：城主 ×2、心防（心气低的人加得多）、外神再按本国的「抵御外神」（教义）。
 */

/** 传教参数（`Params.csv` 的 Faith 段，数值占位） */
struct FFaithParams
{
	/** 城主的抵御（别的神加给他的信仰度除以这个数；原守信的城主 ×2 照搬，5c） */
	float GovernorResist;

	/** 布道 = 有效智力 × 这个倍率（社会树加成以后再接）；一次传教给城里每个不信这位神的人加这么多信仰度（再除以各自的抵御，5c） */
	float PreachMultiplier;

	/** 传教要几年（换成回合按 `Aging.TurnsPerYear`，向上取整；第一版落地 L2a-7 由「3 回合」改成按年写，用户定） */
	float MissionYears;

	// --- 第一版落地 L5c：四条路的分量 ---

	/** 人传人（每年年头）：信仰度 + Σ（他在乎的人里主信这位神的：在乎度 ÷ 100 × 这个）；爱人、配偶再 × `KinLoverMultiplier`；只算同城 */
	float KinFaithPerYear = 8.0f;
	float KinLoverMultiplier = 2.0f;
	/** 自己的神挡一挡：推别的神的那份 × (1 − 对主信的神的信仰度 ÷ 这个) */
	float OwnFaithShield = 200.0f;
	/** 传教的做法（L9c 派遣树 P6，用户定）：公开布道布道 +%、信别的神的人对传教的人厌恶 +；结交熟人只劝对他喜爱或信任到线的人、布道 +%；施舍布道 +%，城里过得苦（心气不安及以下）再 +% */
	float PreachOpenPct = 30.0f;
	float PreachOpenDislike = 3.0f;
	float PreachFriendsPct = 60.0f;
	float PreachFriendsLine = 20.0f;
	float PreachAlmsPct = 20.0f;
	float PreachAlmsPoorPct = 50.0f;
	/** 神谕牌办成（第 119 问，用户 126 问甲）：犹格之国各城里主信犹格的人对犹格信仰度 +、畏惧 + */
	float OracleDoneFaith = 3.0f;
	float OracleDoneDread = 5.0f;
	/** 神谕反噬落下（用户 125、126 问甲）：犹格之国各城里主信犹格的人对犹格恐惧 +（惩罚不加） */
	float BacklashDread = 10.0f;
	/** 目睹献上：同城的人对受献的神恐惧 + */
	float OfferDread = 5.0f;
};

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
	NotAdjacent,     // 要站在城周围一格
	AlreadyActed,    // 这回合已经行动过（攻击次数不满）

	Num
};

XWCORE_API const TCHAR* GetPreachResultName(EPreachResult Result);

/** 传教的预估（玩家介入 E-6c1，确认卡用）：照现在的布道和城里的人，按判定的同一套算 */
struct FPreachPreview
{
	float Preach = 0.0f;
	/** 城里不信传教者那位神的人（没信仰的也算；主角不改信，不算在内） */
	int32 Unbelievers = 0;
	/** 这一次传完会改信的有几个 */
	int32 Converted = 0;
	/** 再多转一个，布道还差多少（5c：按加信仰度算）；没有下一个人 = -1 */
	float NextGap = -1.0f;
};

namespace XWMissionary
{
	/**
	 * 这个人对这位神的抵御（5c）：别人传教、被动传播加给他的信仰度除以这个数。
	 * 城主 × `GovernorResist`；心防（心气低的人更容易被改信）；这位神不是本国主神时再 ×（1 + 效果骨架「抵御外神」% ÷ 100）。怪物返回 0
	 */
	XWCORE_API float GetFaithResist(const FXWWorld& World, FPersonHandle Person, FGodHandle God);

	/** 这个人的布道（e-a）：有效智力（含装备与被动术式）× `PreachMultiplier` ×（1 + 效果骨架「布道」%）；怪物返回 0 */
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
	 * 判定一次（e-b；5c 改）：城里每个不信传教者那位神的人（没信仰的也算），对这位神的信仰度 + 布道 ÷ 抵御；
	 * 到 50 而且最高的就改信（立场 `AddFaith`）。@return 转了几个人
	 */
	XWCORE_API int32 Resolve(FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/** 照现在算一次判定会转几个人（玩家介入 E-6c1）：不改世界，与 `Resolve` 同一套挑人 */
	XWCORE_API FPreachPreview Preview(const FXWWorld& World, FPersonHandle Person, FCityHandle City);

	/** 每回合结算（战斗之后）：还在传的人检查打断条件、进度 +1、满了判定 */
	XWCORE_API void TickPreaching(FXWWorld& World);

	/** 城的主流信仰（e-c；1h 起按信仰度）：每位神的分 = 主信它的人对它的信仰度之和，最高的那位；并列第一或没人信 → 空 */
	XWCORE_API FGodHandle GetMajorityGod(const FXWWorld& World, FCityHandle City);

	/**
	 * 人传人（第一版落地 L5c，每年年头、立场的年度结算之前）：每个人对每位神，信仰度 + Σ（同城里他在乎的、主信这位神的人（族群 B1-11 删，2.0 落地 B6-4 核过）：
	 * 在乎度 ÷ 100 × `KinFaithPerYear`；爱人、配偶 × `KinLoverMultiplier`）；
	 * 推的是别的神时 ×（1 − 他对主信的神的信仰度 ÷ `OwnFaithShield`）。先算完再一起加（不受先后影响），到 50 而且最高由立场改信。返回转了几个人
	 */
	XWCORE_API int32 TickKinFaith(FXWWorld& World);

	/** 这个人传教要几回合：`MissionYears` 换成回合（向上取整）+ 效果骨架「传教回合」（教义 · 火种），至少 1 */
	XWCORE_API int32 GetMissionTurns(const FXWWorld& World, FPersonHandle Person);

}
