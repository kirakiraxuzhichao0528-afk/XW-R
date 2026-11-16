// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 外交的盟约（第一版落地 L7a，卡片 LAND.Diplomacy；方案 `Plans/方案草稿/L7a-外交.md`，用户定 1 乙 · 2 甲 · 3 丙 · 4 甲 · 5 甲）
 * ============================================================================
 *
 * 三档关系、代表团、交易在 `World/Diplomacy`；这里是 L7a 加的：结盟与召集、册封与朝贡、联姻与血脉继位、
 * 互市、禁运、借贷、援助、传授、战争目标与按战果议和（2.0 落地 B8-7、B8-8，取代施压三段与议和条款），和规则兜底答这些的估价。
 *
 * 数据：同盟 `Ally`（对称）、藩属 `VassalOf`、禁运 `Embargo` 是关系网络的国际关系身份；
 *   互市、借贷是计数（`PactMarket`、`LoanPrincipal`、`LoanOwed`、`LoanArrears`）；联姻的人记「嫁自」`MarriedFrom`（宣称、血脉 B8-7 删了）。
 *   打着的仗（战争目标、战果）与待答复的召集放在这里自己的状态（存档一段）。
 * 敕令：对外一类的新敕令由敕令检查、结算时转来（`Handles` / `Check` / `Execute`），对方的王当场按估价答（不肯就下不成）。
 * ============================================================================
 */

/** 外交盟约的数值（`Params.csv` 的 Pacts 段，数都是占位） */
struct FPactParams
{
	/** 联姻的一方死了，两国彼此的恩减多少（2.0 落地 B8-1，占位；原来联姻那笔账减半） */
	float MarriageDeathGoodwillLoss = 10.0f;
	/** 结盟：对方对我关系值要到；估价 = 关系值 − 线 + 共同的敌人 × CommonEnemy + (我实力 ÷ 它 − 1) × PowerWeight，≥ 0 答应 */
	float AllianceOpinion = 40.0f;
	float AllianceCommonEnemy = 20.0f;
	float AlliancePowerWeight = 20.0f;
	/** 召集：被召集的 AI 对盟友关系值到这个就参战，不然背盟；背盟、解盟各记多少；玩家几回合内不答算背盟 */
	float AllyCallOpinion = 30.0f;
	/** 宗主宣战时附庸跟着打（2.0 落地 B8-13） */
	bool VassalFollowWar = true;
	float BetrayalOpinion = -30.0f;
	float BreakAllianceOpinion = -10.0f;
	int32 AllyCallTurns = 3;
	/** 别国向玩家提结盟（L8c7-2）：来书摆几回合 */
	int32 AllianceOfferTurns = 5;
	/** 册封：对方实力 < 我方 × 这个、关系值 ≥ VassalOpinion；估价 = 关系值 − 线 + (1 − 2 × 实力比) × PowerWeight */
	float VassalPowerShare = 0.5f;
	float VassalOpinion = 20.0f;
	float VassalPowerWeight = 40.0f;
	/** 朝贡：藩属每年年头把上一年国库金币收入的这个比例交宗主（用户定 4 甲） */
	float TributeShare = 0.15f;
	/** 独立：藩属实力到宗主的这个比例以上、或对宗主关系值 < 0，年头求独立 */
	float IndependencePowerShare = 0.8f;
	/** 藩属的人对宗主国认同每年 +、对本国 − */
	float VassalIdentification = 1.0f;
	/** 放归：藩属对宗主关系值 + */
	float ReleaseOpinion = 10.0f;
	/** 联姻：对方的王答应要关系值到；两国关系值各 +；一方死了减半；嫁过去的人心里另有恋人，怨恨王 + */
	float MarriageOpinionLine = 0.0f;
	float MarriageOpinion = 20.0f;
	float MarriageLoverResentment = 30.0f;
	/** 互市：对方答应要关系值到；两国之间的商路每条金币 +；期限 */
	float MarketOpinionLine = -10.0f;
	float MarketRouteGold = 2.0f;
	int32 MarketTurns = 20;
	/** 禁运：对方关系值 −；和对方同盟的国 − */
	float EmbargoOpinion = -20.0f;
	float EmbargoAllyOpinion = -10.0f;
	/** 借贷：对方答应要关系值到；每年还本金的这个比例 + 利息；欠一年借方对它关系值 − */
	float LoanOpinionLine = -30.0f;
	float LoanRepayShare = 0.25f;
	float LoanInterest = 0.1f;
	float LoanUnpaidOpinion = -10.0f;
	/** 援助：关系值 + 估价 ÷ 这个，封顶 */
	float AidDivisor = 10.0f;
	float AidMax = 20.0f;
	/** 传授：关系值 + */
	float TeachOpinion = 15.0f;
	/** 被宣战的一方（规则兜底）实力不到宣战方的这么多：看到目标就照给、不打（2.0 落地 B8-7，施压的「照办」并进来） */
	float GoalYieldRatio = 0.5f;
	/** 实力：每个人的神性上限 × 1 + 每座城这么多 */
	float PowerPerCity = 30.0f;
};

/** 战果（`Params.csv` 的 War 段；2.0 落地 B8-8，数是占位） */
struct FWarScoreParams
{
	/** 每占对方一座城 +（首都 × 2） */
	float ScorePerCity = 25.0f;
	/** 对方开战时的成年人每死 1% + */
	float ScorePerDeathPct = 1.0f;
	/** 目标到手 + */
	float ScoreGoalTaken = 50.0f;
	/** 封顶 */
	float ScoreMax = 100.0f;
};

/** 战争目标的种类（`WarGoals.csv` 一行一种；2.0 落地 B8-7，世界构造第十二节 4） */
enum class EWarGoalKind : uint8
{
	City = 0,   // 交出一座城（不是首都）
	Gold,       // 交出国库的几成（Amount，宣战那一刻算好的金币数）
	Person,     // 交出一个人（成囚）
	Site,       // 让出一处：神迹那一格连同周围一圈划过来；落叶之地把宝图交过来
	Vassal,     // 称臣
	Num         // 没有目标（独立战争、盟友参战）
};

XWCORE_API const TCHAR* GetWarGoalKindId(EWarGoalKind Kind);

/** `WarGoals.csv` 的一行 */
struct FWarGoalDef
{
	EWarGoalKind Kind = EWarGoalKind::Num;
	/** Gold：对方国库的几成 */
	float Amount = 0.0f;
	/** 拿到这个目标要多少战果（0 ~ 100） */
	float Score = 50.0f;
	/** 规则兜底估这个目标值多少金币（没到线时按战果折价换成金币） */
	float AIValue = 0.0f;
};

/** 一场仗（By 对 Target 宣的；B8-7 目标、B8-8 战果） */
struct FWarRecord
{
	FCivilizationHandle By;
	FCivilizationHandle Target;
	uint8 Kind = (uint8)EWarGoalKind::Num;
	FCityHandle City;
	float Amount = 0.0f;
	FPersonHandle Person;
	/** Site：神迹（探索点）或落叶之地那一格 */
	int32 Tile = INDEX_NONE;
	int32 StartTurn = 0;
	/** 战果的底数：By 占了 Target 几座城、几座首都；Target 开战时几个成年人、之后死了几个 */
	int32 CitiesTaken = 0;
	int32 CapitalsTaken = 0;
	int32 TargetAdults = 0;
	int32 TargetDeaths = 0;

	friend FArchive& operator<<(FArchive& Ar, FWarRecord& W)
	{
		Ar << W.By << W.Target << W.Kind << W.City << W.Amount << W.Person << W.Tile << W.StartTurn << W.CitiesTaken << W.CapitalsTaken << W.TargetAdults << W.TargetDeaths;
		return Ar;
	}
};

/** 一次召集（盟友被宣战，玩家是被召集的一方）：几回合内不出兵就是背盟 */
struct FAllyCall
{
	FCivilizationHandle Called;
	FCivilizationHandle Ally;
	FCivilizationHandle Enemy;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FAllyCall& C)
	{
		Ar << C.Called << C.Ally << C.Enemy << C.Turn;
		return Ar;
	}
};

/** 全部盟约状态（`FXWWorld::Pacts`，进存档） */
struct FWorldPacts
{
	TArray<FAllyCall> Calls;
	/** 打着的仗（宣战时记，议和或一方没了时删；登记序） */
	TArray<FWarRecord> Wars;

	friend FArchive& operator<<(FArchive& Ar, FWorldPacts& P)
	{
		Ar << P.Calls << P.Wars;
		return Ar;
	}
};

namespace XWPacts
{
	// --- 读 ---
	/** 实力：本国活着的人的神性上限之和 + 城数 × PowerPerCity */
	XWCORE_API float GetPower(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API bool AreAllies(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);
	/** 宗主（不是藩属 → 空） */
	XWCORE_API FCivilizationHandle GetSuzerain(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API bool IsEmbargoed(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);

	// --- 战争目标与战果（2.0 落地 B8-7、B8-8）---
	XWCORE_API const FWarGoalDef* FindGoalDef(EWarGoalKind Kind);
	/** By 对 Target 宣的那一场（没有 → 空） */
	XWCORE_API const FWarRecord* FindWar(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target);
	/** 从指令里读目标：`Ids[0]` 目标种类的英文 Id，City → `TargetCity`、Person → `Target`、Site → `Tile`；Gold 的数宣战时按对方国库算。没给 → false */
	XWCORE_API bool ReadGoal(const FXWWorld& World, const FXWCommand& C, FCivilizationHandle By, FWarRecord& Out);
	/** 目标现在提得出来吗（城是对方的、不是首都；人是对方的；那一处在对方领土里；都不是谁的附庸……） */
	XWCORE_API bool IsGoalValid(const FXWWorld& World, const FWarRecord& Goal);
	/** 规则兜底挑一个目标：Allowed 里能提的、估价最高的（称臣只在对方实力不到我的 GoalYieldRatio 时挑）；一个都没有 → false */
	XWCORE_API bool PickGoal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<EWarGoalKind>& Allowed, FWarRecord& Out);
	/** 规则兜底的 Target 看到目标就照给、不打：实力不到 By 的 GoalYieldRatio（玩家的国自己定，这里 false） */
	XWCORE_API bool YieldsToGoal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target);
	/** 照给：Giver 把目标交给 Receiver；Share < 1 时按战果折价（城、人、称臣、那一处折成估价 × Share 的金币） */
	XWCORE_API void GiveGoal(FXWWorld& World, const FWarRecord& Goal, float Share = 1.0f);
	/** 被施压照给（用户 11-16 第 86 问甲、第 88 问甲）：先 GiveGoal，再给照给方对施压方记一笔怨（`ForcedYield`，`Diplomacy.OpinionGoalYielded`），写编年史「被迫让步」；五种目标一样 */
	XWCORE_API void YieldGoal(FXWWorld& World, const FWarRecord& Goal);
	/** 宣战时记目标（开战那一下已经记了一场空的，这里把目标填进去） */
	XWCORE_API void SetWarGoal(FXWWorld& World, const FWarRecord& Goal);
	/** 目标已经在 By 手里（城占了、人关在 By 那里、神迹那一格是 By 的） */
	XWCORE_API bool IsGoalTaken(const FXWWorld& World, const FWarRecord& War);
	/** By 对 Target 那一场的战果（0 ~ ScoreMax） */
	XWCORE_API float GetWarScore(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target);

	// --- 敕令（敕令表 Foreign / Play 的新敕令转到这里）---
	XWCORE_API bool Handles(FName EdictId);
	/** 别国 From 向 To 求和亲的来书了结（准、驳、过期；内容审核第 2 批） */
	XWCORE_API void ClearMarriageOffer(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To);
	/** 对象、条件与对方的王答不答应（只读）；不行返回失败 */
	XWCORE_API FCommandResult Check(const FXWWorld& World, FName EdictId, const FXWCommand& C, FCivilizationHandle Civ);
	/** 结算（Check 过了才调）；返回办成的档（世界事件 EdictDone 的 Count） */
	XWCORE_API int32 Execute(FXWWorld& World, FName EdictId, const FXWCommand& C, FCivilizationHandle Civ);

	// --- 结算 ---
	XWCORE_API void TickTurn(FXWWorld& World);
	XWCORE_API void TickYear(FXWWorld& World);
}
