// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPerson;

/**
 * ============================================================================
 * 人际：情感与身份怎么来、怎么变（重做落地 1b，2026-10-17 用户定）
 * ============================================================================
 *
 * 关系网络（`World/Network.h`）只存、只查；改关系的规则在这里，写入一律走 `XWNetwork` 的入口。
 * 设计与数值见 `DevDocs/2-Systems/BASE/人际.md`。
 *
 * 【五条来源】
 *   ① 事件（照 OCC：一件事对我是好是坏、是谁造成的）：`RelationEvents.csv`。听世界事件（`XWEvents::Note`）和死亡通知（`NoteDeath`）。
 *   ② 相处：同城住一年，按型间关系的合拍度（`TypeRelations.csv`，用户定 2 乙：互补的更合得来）涨好感或厌恶，最高到 60。
 *   ③ 社会规则：前提 + 修正，不存进关系，读的时候现算（`SocialRules.csv`，`GetEffective`；借 TDRS / Neighborly）。
 *   ④ 传递：我的挚友、恋人因为一件事怨恨或感恩某人，我对那人跟着厌恶或有好感（只传一层）。
 *   ⑤ 淡忘：每年往 0 回落 —— 在关系网络（`XWNetwork::TickFade`，所有种类通用）。
 *   身份：每年按 `BondRules.csv` 的线设上、撤掉（撤销线更低，有惯性）；血仇由事件当场设上。
 *
 * 【性格】系数在性格模块（`XWPersonality::GetTrait`）；淡忘在关系网络（`XWNetwork::TickFade`）。
 * 【性向】（第一版落地 L6）成年那一刻定，存在关系网络（人 → 兴趣「男性 / 女性」的吸引）；爱慕只朝被吸引的性别涨，无性的人不涨。
 *   性向按句柄散列掷（不动随机流），读档前后一样。别的情爱规则（情欲、结义、仰慕、殉情……）在 `World/Romance`。
 * 【确定性】不掷随机；每年结算按排好序的主体走，读档前后一样。
 * ============================================================================
 */

/** 人际的数值（`Params.csv` 的 Bonds 段） */
struct FBondsParams
{
	/** 在乎度（重做落地 1e-4）：好感 + 恋人 / 挚友加这么多… */
	float CareCloseBonus = 30.0f;
	/** …朋友 / 同伴加这么多；× 念旧情 */
	float CareFriendBonus = 15.0f;
	/** 仇恨度：恨他多少 + 宿敌 / 血仇加这么多；× 记仇 */
	float GrudgeFeudBonus = 40.0f;
	/** 宿敌不另存（2.0 落地 B4-3）：恨到这条线就按宿敌算（记仇加 GrudgeFeudBonus、复仇优先） */
	float NemesisHatred = 70.0f;
	float TogetherPerYear = 6.0f;
	/** 合拍度为正时，相处每年再加的信任（× 合拍度 × 合群系数） */
	float TogetherTrustPerYear = 2.0f;
	/** 合拍度为负时，同城住一年信任降多少：涨的这么多倍（2.0 落地 B4-9，占位） */
	float TogetherDistrustShare = 0.5f;
	/** 隔代恩怨（2.0 落地 B4-10）：人死时对活人的恨到这条线，打折传给子女 */
	float InheritHateLine = 60.0f;
	/** 传给子女的恨 = 他的恨 × 这个（子女再死时同样传，每代自然减半；占位） */
	float InheritHateShare = 0.5f;
	float TogetherCap = 60.0f;
	/** 相处按场合叠加（2026-10-19 用户定，借 Talk of the Town）：同一个区域当专家、同一个家（配偶、父母子女、兄弟姐妹同城）各再加这么多倍；有其一时封顶 TogetherCloseCap */
	float TogetherWorkBonus = 1.0f;
	float TogetherHomeBonus = 1.0f;
	float TogetherCloseCap = 75.0f;
	float LoveNeedAffection = 60.0f;
	float LoveNeedAffinity = 0.3f;
	float LovePerYear = 5.0f;
	float SpreadShare = 0.3f;
	float MournAffection = 50.0f;
	/** 「并肩作战」「在场的人」认几格以内 */
	int32 ComradeRadius = 3;
	/** 性向（第一版落地 L6，用户定 1 乙 + N5 甲）：底数（百分比）异性 · 双性 · 同性 · 无性，成年那一刻按八维与出身调 */
	float OrientHetero = 60.0f;
	float OrientBi = 20.0f;
	float OrientHomo = 15.0f;
	float OrientAce = 5.0f;
	/** 功能分到这个算「高」 */
	float OrientHighLine = 65.0f;
	/** 外倾感知、外倾直觉高：双性、同性 × 它（从异性里挪） */
	float OrientExtravertPerceiving = 1.5f;
	/** 内倾感觉高：异性 × 它 */
	float OrientIntrovertSensing = 1.2f;
	/** 长大的国允许 / 禁止同性婚姻：双性、同性 × 它 */
	float OrientAllowed = 1.3f;
	float OrientForbidden = 0.7f;
	/** 父母是同性伴侣（养父母）：双性、同性再 × 它 */
	float OrientSameSexParents = 1.2f;
	/** 挚友反目（L6）：互相怨恨 +；竞争补到这个（成对头） */
	float FallOutResentment = 20.0f;
	float FallOutRivalry = 60.0f;
};

/** 性向（第一版落地 L6）：存成关系网络里「人 → 兴趣 Attract.Male / Attract.Female」的吸引（100 被吸引、0 不被吸引），成年时定 */
enum class ESexualOrientation : uint8
{
	Undecided = 0,
	Hetero,
	Homo,
	Bi,
	Ace,
	Num
};

XWCORE_API const TCHAR* GetOrientationId(ESexualOrientation Orientation);

/** 别的系统登记「这个国允不允许同性婚姻」（婚俗在 `World/Romance`，人际不回头调它）：返回 1 允许、0 禁止、-1 不管 */
using FSameSexCustomLookup = int32 (*)(const FXWWorld& World, FCivilizationHandle Civ);

namespace XWBonds
{
	/** 我（MyType）对对方的型间关系 Id（`TypeRelations.csv`）；任一方还没定类型 = None */
	XWCORE_API FName GetTypeRelation(FName MyType, FName OtherType);
	/** 合拍度 -1 ~ 1（`TypeRelationKinds.csv`）；没有 = 0 */
	XWCORE_API float GetTypeAffinity(FName MyType, FName OtherType);

	/** 存下的值 + 社会规则的修正，夹在 0 ~ 100（1e 的读方都走它） */
	XWCORE_API float GetEffective(const FXWWorld& World, FPersonHandle Subject, FName Kind, FPersonHandle Target);

	/** 在乎度（1e-4，各系统共用）：他对那人的好感 + 恋人 / 挚友 / 朋友 / 同伴的加成，× 念旧情 */
	XWCORE_API float GetCare(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target);

	/**
	 * 恨他多少（L9c 关系网络 D 组，2026-10-31 用户定甲）：仇恨与 怨恨 × `HateResentment` 取大（都读 GetEffective）。
	 * 怨恨 = 受了亏、会淡；仇恨 = 深仇、几乎不淡。同时要看这两样的地方一律走它
	 */
	XWCORE_API float GetHate(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target);

	/** 仇恨度（1e-4，各系统共用）：恨他多少 + 宿敌 / 血仇的加成，× 记仇 */
	XWCORE_API float GetGrudge(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target);

	/** 两人之间：型间关系、合拍度、生效的社会规则（开发命令 `XW.Net.Rules`） */
	XWCORE_API void DescribePair(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target, TArray<FString>& OutLines);

	/**
	 * 每年结算的两段（年头由 `FXWWorld` 判断后按顺序调，见关系网络卡「模块分工」）：
	 * 先 `TickYearTogether`（相处、爱慕），立场漂移、关系网络淡忘之后再 `TickYearBonds`（身份线）
	 */
	XWCORE_API void TickYearTogether(FXWWorld& World);
	XWCORE_API void TickYearBonds(FXWWorld& World);

	// --- 性向（第一版落地 L6）---

	/** 他的性向：成年时定下的；还没定（未成年、刚造出来）按现在的情况现算一份（不写）；主角、怪物是无性 */
	XWCORE_API ESexualOrientation GetOrientation(const FXWWorld& World, FPersonHandle Person);
	/** 直接定性向（场景、开发命令用；规则走成年时定） */
	XWCORE_API void SetOrientation(FXWWorld& World, FPersonHandle Person, ESexualOrientation Orientation, FName Reason);
	/** From 被 To 吸引吗（看 From 的性向与 To 的性别）；主角、怪物、自己都不算 */
	XWCORE_API bool IsAttracted(const FXWWorld& World, FPersonHandle From, FPersonHandle To);
	XWCORE_API void SetSameSexCustomLookup(FSameSexCustomLookup Lookup);

	/** 全世界的关系概况（长跑诊断 `XW.Sim.NetworkProbe`；不进基线比对） */
	XWCORE_API void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines);
}
