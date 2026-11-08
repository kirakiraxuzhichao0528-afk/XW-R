// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 情爱与羁绊（第一版落地 L6，卡片 BASE.Bonds 的「情爱与羁绊」；方案 `Plans/方案草稿/L6-情爱与羁绊.md`）
 * ============================================================================
 *
 * 人际（`World/Bonds.h`）管情感与身份的通用规则（事件、相处、爱慕、身份线、性向）；这里是感情怎么催动选择：
 *   情欲与露水情缘、结义与背誓、仰慕高位者与被冷落、嫉妒、殉情、血仇未报不听令、婚俗与禁忌之恋、收养、
 *   美人计弄假成真、战场上的感情。状态全在关系网络（情感、身份、计数，`C0-13`），自己不存东西。
 *
 * 【每年】由 `FXWWorld` 在淡忘之后、身份线之前调 `TickYear`：恋人 / 同伴的年数 → 仰慕 → 情欲与露水情缘 → 结义 →
 *   仰慕者嫉妒与被冷落 → 情敌嫉妒 → 殉情 → 禁忌之恋败露 → 收养。
 * 【每回合】`TickTurn`：美人计派去的人弄假成真。
 * 【确定】掷几率用句柄 + 回合散列（同 `XWAging`），不动随机流。
 * ============================================================================
 */

/** 情爱的数值（`Params.csv` 的 Romance 段） */
struct FRomanceParams
{
	/** 情欲：同城、被吸引、合拍度到 LustNeedAffinity 的人之间每年涨 LustPerYear × 性格「贪」；到 FlingLine 有一次露水情缘 */
	float LustPerYear = 15.0f;
	/** 生孩子：父亲除了配偶、恋人，也可以是彼此情欲都到这里的人（2.0 落地 B1-12） */
	float ChildLustLine = 30.0f;
	float LustNeedAffinity = 0.2f;
	float FlingLine = 60.0f;
	/** 露水情缘：两人好感 + */
	float FlingAffection = 5.0f;
	/** 暗恋：我对他爱慕到这个、他对我不到（现算） */
	float CrushLine = 40.0f;
	/** 仰慕高位者：对本国的王、自己城的城主尊敬到 AdmireRespect 且被吸引，爱慕每年 + */
	float AdmireRespect = 60.0f;
	float AdmireLovePerYear = 5.0f;
	/** 仰慕者：对王爱慕到这个；对王的宠臣、近臣竞争每年 + */
	float AdmirerLine = 60.0f;
	float AdmirerEnvyPerYear = 10.0f;
	/** 被冷落：连着几年没被召见、赏赐、恩宠，爱慕 −、对王怨恨 + */
	int32 NeglectYears = 2;
	float NeglectLove = 10.0f;
	float NeglectResentment = 10.0f;
	/** 结义：同伴满几年、彼此信任到多少；背誓对方怨恨 + */
	int32 SwornComradeYears = 3;
	/** 同伴（战友不另存，2.0 落地 B4-5）：一起打过几仗算同伴（关系计数 Battles） */
	int32 SwornBattles = 2;
	float SwornTrust = 70.0f;
	float OathBrokenResentment = 30.0f;
	/** 殉情：挚爱、结义的人死了，下一个年头跟着去的几率（× 念旧情） */
	float GriefDeathChance = 0.1f;
	/** 血仇未报：凶手是别国的人，几年内不听令 */
	int32 VengeanceYears = 4;
	/** 嫉妒：爱慕同一个人（都到 JealousyLoveLine）的人之间竞争每年 +；到 JealousyImpeachLine 递奏章弹劾 */
	float JealousyPerYear = 15.0f;
	float JealousyLoveLine = 40.0f;
	float JealousyImpeachLine = 60.0f;
	/** 宠臣清算：规则兜底的新王贬斥前朝宠臣的几率 */
	float PurgeFavoriteChance = 0.5f;
	/** 禁忌之恋败露：信禁止的神的人对他们轻蔑 +；准婚时对王轻蔑 + */
	float ForbiddenContempt = 10.0f;
	float PermitContempt = 5.0f;
	/** 信的神禁止同性婚姻、信仰度到这个的人自己不肯（用户定 3 甲） */
	float ForbiddenFaithLine = 80.0f;
	/** 收养：同性夫妻、不能生的夫妻每年收养本城一个孤儿的几率；养父母对孩子好感 + */
	float AdoptChance = 0.2f;
	float AdoptAffection = 40.0f;
	/** 争产：继承时成年子女之间好感低于这个，互相怨恨 + */
	float QuarrelAffectionBelow = 30.0f;
	float QuarrelResentment = 10.0f;
	/** 美人计：办成时对象对派去的人爱慕 +；每回合几率派去的人爱慕对象 +，爱到 SeducedDefectLine 倒向对方（不再听令） */
	float HoneytrapLove = 40.0f;
	float SeducedChance = 0.05f;
	float SeducedLove = 10.0f;
	float SeducedDefectLine = 60.0f;
	/** 以情为质：被扣住在乎的人，他对王畏惧 +（放了退回去；事件表 EdictHostageFear 是同一个数） */
	float HostageFear = 20.0f;
	/** 战场：打了他爱的人的敌人，伤害 +%（恋人 / 挚爱）；朋友 / 结义相邻挡伤 −%；爱的人在面前倒下，这一回合伤害 +% */
	float BattleLoverPct = 10.0f;
	float BattleSoulmatePct = 20.0f;
	float BattleFriendGuardPct = 5.0f;
	float BattleSwornGuardPct = 10.0f;
	float BattleFuryPct = 30.0f;
};

namespace XWRomance
{
	// --- 婚俗（用户定 3 甲：国的为准，信得深的照自己的神；表 `MarriageCustoms.csv`）---

	/** 这一国允不允许同性婚姻（看现在的政体，没有政体看 Default 行） */
	XWCORE_API bool AllowsSameSex(const FXWWorld& World, FCivilizationHandle Civ);

	/** 这位神禁止同性婚姻吗（表里没写 = 不禁止；没有神 = 不禁止） */
	XWCORE_API bool GodForbidsSameSex(const FXWWorld& World, FGodHandle God);

	/** 婚俗挡不挡这两人结婚：同性、国不允许，或任一人信的神禁止且信仰度到线；王下了禁婚。不能时 OutWhy = Forbidden / Faith / Banned */
	XWCORE_API bool CustomAllows(const FXWWorld& World, FPersonHandle A, FPersonHandle B, FName* OutWhy = nullptr);

	// --- 现算 ---

	/** A 暗恋 B：A 对 B 爱慕到线、B 对 A 不到 */
	XWCORE_API bool HasCrush(const FXWWorld& World, FPersonHandle A, FPersonHandle B);
	/** A 嫉妒情敌 B 到要弹劾他了：两人爱慕同一个人（都到嫉妒线），A 对 B 竞争到弹劾线 */
	XWCORE_API bool IsJealousEnough(const FXWWorld& World, FPersonHandle A, FPersonHandle B);
	/** Who 是 King 的仰慕者：对他爱慕到线 */
	XWCORE_API bool IsAdmirer(const FXWWorld& World, FPersonHandle Who, FPersonHandle King);
	/** 王族：王、王的子女、王的兄弟姐妹（聘礼嫁妆、联姻读） */
	XWCORE_API bool IsRoyal(const FXWWorld& World, FPersonHandle Person);
	/** 这个人的身份配多少聘礼嫁妆（用户定 5 乙）：王族 `Family.DowryRoyal`、二级职位以上 `Family.DowryOfficial`、别人 0 */
	XWCORE_API float GetDowryOf(const FXWWorld& World, FPersonHandle Person);
	/** 他有藏着的私情吗（丑闻、监视读）：已婚又有恋人、有过露水情缘、禁忌之恋 */
	XWCORE_API bool HasSecretRomance(const FXWWorld& World, FPersonHandle Person);
	/** 揭发他的私情（丑闻「揭发」）：配偶知道；禁忌之恋败露。没东西可揭返回 false */
	XWCORE_API bool ExposeSecretRomance(FXWWorld& World, FPersonHandle Person);
	/** 他最在乎的人（以情为质挑人；没有返回空） */
	XWCORE_API FPersonHandle GetMostCherished(const FXWWorld& World, FPersonHandle Person);
	/** 两个人都还活着、背誓：Breaker 对结义兄弟 Other 下手（坏事敕令的承办人）—— 撤掉结义、对方怨恨 */
	XWCORE_API void BreakOath(FXWWorld& World, FPersonHandle Breaker, FPersonHandle Other);

	// --- 战场（L6-6）---

	/** A 打 B 的伤害倍数：B 打过 A 爱的人（恋人 / 挚爱）、A 刚看着爱的人倒下 */
	XWCORE_API float GetDamageDealtFactor(const FXWWorld& World, FPersonHandle A, FPersonHandle B);
	/** B 挨打的倍数：朋友 / 结义在身边挡着 */
	XWCORE_API float GetDamageTakenFactor(const FXWWorld& World, FPersonHandle B);

	// --- 结算 ---

	XWCORE_API void TickYear(FXWWorld& World);
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 两人关系里情爱的几行（开发命令 `XW.Net.Rules` 接着打） */
	XWCORE_API void DescribePair(const FXWWorld& World, FPersonHandle A, FPersonHandle B, TArray<FString>& OutLines);
}
