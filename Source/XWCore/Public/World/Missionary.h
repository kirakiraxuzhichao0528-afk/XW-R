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

	// --- 被动传播（e-c）---

	/** 几格内（市中心之间）的别文明的城受压 */
	int32 PassiveRadius;
	/** 施压城的权重（三档取最高、不叠加）：有主流 / 有圣地 / 圣城（首都） */
	float PassiveWeightMajority;
	float PassiveWeightHolySite;
	float PassiveWeightHolyCity;
	/** 两城之间每条商路再加多少 */
	float PassiveWeightPerTradeRoute;
	/** 每年每点压力给城里不信这位神的人加多少信仰度（每回合 = 这个 ÷ `Aging.TurnsPerYear`；L2a-7 由「每回合 1」改成按年写） */
	float PassiveFaithPerYear;
	/** 认同牵引（1h，5c 改成乘在加的点数上）：×（1 + 这个 × 对那位神所在文明的认同 ÷ 100） */
	float PassiveIdentityPull;

	/** 皈依神启（1h）：没信仰的圣地专家每年对本国主神的信仰度加多少（每回合 = 这个 ÷ `Aging.TurnsPerYear`；L2a-7 按年写） */
	float ConversionFaithPerYear;

	/** 信仰动荡几年没下令就按迁徙（e-d；换成回合向上取整，L2a-7 按年写）；犹格文明的城不设到期（玩家介入 B-b） */
	float UnrestYears;

	/** 犹格文明的城信仰动荡期间：全部产出乘这个数（B-b，占位） */
	float YogUnrestYieldMultiplier;
	/** 同上，本城的人对本国认同每年再扣多少（B-b；重做落地 1e-2b 由每回合忠诚度改来） */
	float YogUnrestIdentityPerYear;

	// --- 第一版落地 L5c：四条路的分量 ---

	/** 被动传播只推到这么多为止（背景压力推不过 50，改信要靠人传人或传教，第一版落地 L5c） */
	float PassiveFaithCap = 40.0f;
	/** 呓语：圈里无归属的凡人每回合对这位外神信仰度 +，封顶（不改信、不引人走） */
	float WhisperFaithPerTurn = 0.5f;
	float WhisperFaithCap = 30.0f;
	/** 人传人（每年年头）：信仰度 + Σ（他在乎的人里主信这位神的：在乎度 ÷ 100 × 这个）；爱人、配偶再 × `KinLoverMultiplier`；只算同城或同族群 */
	float KinFaithPerYear = 8.0f;
	float KinLoverMultiplier = 2.0f;
	/** 同一族群的人彼此没有更高的在乎度时，按这个算（族群 = 一个家） */
	float ClanCare = 60.0f;
	/** 自己的神挡一挡：推别的神的那份 × (1 − 对主信的神的信仰度 ÷ 这个) */
	float OwnFaithShield = 200.0f;
	/** 传教的做法（L9c 派遣树 P6，用户定）：公开布道布道 +%、信别的神的人对传教的人厌恶 +；结交熟人只劝对他喜爱或信任到线的人、布道 +%；施舍布道 +%，城里过得苦（心气不安及以下）再 +% */
	float PreachOpenPct = 30.0f;
	float PreachOpenDislike = 3.0f;
	float PreachFriendsPct = 60.0f;
	float PreachFriendsLine = 20.0f;
	float PreachAlmsPct = 20.0f;
	float PreachAlmsPoorPct = 50.0f;
	/** 神迹与神谕：本国有人办成这位神的神谕，那座城的人对它信仰度 +、畏惧 +（敬畏 L9c 并进畏惧） */
	float OracleDoneFaith = 3.0f;
	float OracleDoneDread = 5.0f;
	/** 神选在城里：每年同城的人对他的神信仰度 +、畏惧 + */
	float ChosenCityFaith = 2.0f;
	float ChosenCityDread = 2.0f;
	/** 对神的恐惧：神谕反噬落在那座城的人身上 +；目睹献上的同城的人对受献的神 + */
	float BacklashDread = 10.0f;
	float OfferDread = 5.0f;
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
	DoctrineForbids, // 所在教派的教义不许他传（守眠不传、不在派里的不传、只许一级二级传的派里他不是；5j）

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

	/** 一座城向别的城施压的权重（e-c）：主流 1 / 有圣地 2 / 圣城 4 取最高，再加效果骨架「被动传播权重」、两城之间每条商路 0.5；没有主流 → 0 */
	XWCORE_API float GetPassiveWeight(const FXWWorld& World, FCityHandle From, FCityHandle To);

	/**
	 * 被动传播（e-c，每回合结算、接在传教之后；5c 改成不掷骰、加信仰度）：每座城把 `PassiveRadius` 格内其他城（本国的也算）的压力按主流神合计；
	 * 每位有压力的神，给城里不信它的每个人加 `GetPassiveGain` ×（1 + `PassiveIdentityPull` × 对那位神所在文明的认同 ÷ 100）÷ 抵御 点信仰度，
	 * 到 50 而且最高的就改信（借 Unciv：压力累积，谁压力大谁涨得快）。主流信仰先对所有城取好快照。@return 这回合转了几个人
	 */
	XWCORE_API int32 TickPassiveSpread(FXWWorld& World);

	/**
	 * 人传人（第一版落地 L5c，每年年头、立场的年度结算之前）：每个人对每位神，信仰度 + Σ（同城或同族群里他在乎的、主信这位神的人：
	 * 在乎度 ÷ 100 × `KinFaithPerYear`；爱人、配偶 × `KinLoverMultiplier`；同族群的在乎度至少 `ClanCare`）；
	 * 推的是别的神时 ×（1 − 他对主信的神的信仰度 ÷ `OwnFaithShield`）。先算完再一起加（不受先后影响），到 50 而且最高由立场改信。返回转了几个人
	 */
	XWCORE_API int32 TickKinFaith(FXWWorld& World);

	/**
	 * 皈依神启（2026-09-26；1h 从区域项目挪来、改成信仰度累积）：研出「ConvertFaithless」的文明，城里**没有信仰**的人在圣地当专家，
	 * 每回合对本国主神的信仰度 + `ConversionFaithPerYear` ÷ 一年几回合，
	 * 到 50 且是最高的那位就改信（立场 `XWStances::AddFaith`）。@return 这一回合皈依了几个人
	 */
	XWCORE_API int32 TickConversion(FXWWorld& World);

	/** 这座城被动传播的半径：`PassiveRadius` + 效果骨架「被动传播半径」（教义 · 捎信、涨潮） */
	XWCORE_API int32 GetPassiveRadius(const FXWWorld& World, FCityHandle From);

	/** 受压城里一位神每回合给每人加的信仰度（还没乘认同牵引、除抵御）：权重 × `PassiveFaithPerYear` ÷ 一年几回合；本国神再 ×（1 + 效果骨架「本国神的被动传播」%）（5c） */
	XWCORE_API float GetPassiveGain(const FXWWorld& World, FCityHandle Target, FGodHandle God, float Weight);

	/** 这个人传教要几回合：`MissionYears` 换成回合（向上取整）+ 效果骨架「传教回合」（教义 · 火种），至少 1 */
	XWCORE_API int32 GetMissionTurns(const FXWWorld& World, FPersonHandle Person);

	/** 信仰动荡几回合没下令就按迁徙：`UnrestYears` 换成回合（向上取整），至少 1 */
	XWCORE_API int32 GetUnrestTurns(const FXWWorld& World);

	/**
	 * 信仰动荡（e-d，每回合结算、接在被动传播之后）：主流变成别的神、且那位神有文明 → 进入动荡（记神与回合）；
	 * 动荡中主流变回本国神 → 结束；主流又换成第三位神 → 改记那位、重新计时；满 `GetUnrestTurns` 回合没下令 → 按迁徙（犹格文明的城不到期，拖着受罚，B-b）。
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
