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
 * 互市、禁运、借贷、援助、传授、施压（博弈升级三段）、议和条款，和规则兜底答这些的估价、被威胁时找盟友。
 *
 * 数据：同盟 `Ally`（对称）、藩属 `VassalOf`、禁运 `Embargo`、宣称 `Claim` 是关系网络的国际关系身份；
 *   互市、借贷是计数（`PactMarket`、`LoanPrincipal`、`LoanOwed`、`LoanArrears`）；联姻的人记「嫁自」`MarriedFrom`、孩子记「血脉」`BloodOf`。
 *   施压（带计时的流程）与待答复的召集放在这里自己的状态（存档一段，三档关系那样的流程状态，用户定 1 乙）。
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
	/** 联姻血脉继位：继位的那国对母国关系值 +（用户定 3 丙） */
	float BloodlineOpinion = 30.0f;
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
	/** 施压三段（用户定 5 甲）：提出 · 拉拢 · 倒计时各几回合；我方退让名分 −；对方欠我的债、握着把柄时它更肯退让 */
	int32 PressureProposeTurns = 2;
	int32 PressureGatherTurns = 4;
	int32 PressureCountdownTurns = 2;
	float PressureBackDownLegitimacy = 3.0f;
	/** 规则兜底的对方退让：它那一边的实力 < 我这边 × 这个就照办 */
	float PressureYieldRatio = 0.8f;
	/** 第三国站队：对一边的关系值 − 对另一边的 ≥ 这个才站过去 */
	float PressureSideMargin = 10.0f;
	/** 实力：每个人的神性上限 × 1 + 每座城这么多 */
	float PowerPerCity = 30.0f;
	/** 反要求（2026-10-26 用户定补上）：规则兜底的对象在提出那一段不照办时，要发起方国库金币的这么多（至少 PressureCounterMinGold） */
	float PressureCounterGoldShare = 0.2f;
	float PressureCounterMinGold = 10.0f;
	/** 施压：对方欠着我的债，让步的实力比再 + 这个（第一版落地 L9c-E1 从代码挪来） */
	float ArrearsYieldBonus = 0.2f;
};

/** 施压的要求（用户定 3 丙：多一种「王位」） */
enum class EPressureDemand : uint8
{
	City = 0,     // 割一座城（TargetCity）
	Gold,         // 给一笔金币（Amount）
	Policy,       // 撤一条国策（PolicyId）
	Vassal,       // 称臣
	OpenBorders,  // 开放边界（30 回合）
	NoPreach,     // 不再对我传教（30 回合）
	Throne,       // 王位：联姻血脉（在我国的那个人）去当它的王
	Num
};

XWCORE_API const TCHAR* GetPressureDemandId(EPressureDemand Demand);

/** 施压的段 */
enum class EPressureStage : uint8
{
	Proposed = 0,  // 提出（对方可以照办）
	Gathering,     // 拉拢（双方拉第三国，都能退让）
	Countdown,     // 倒计时（锁定，满了开战）
	War,           // 打起来了：要求是战争目标，议和时照它
	Done,          // 了结（照办、退让、议和、作废）
	Num
};

/** 一次施压（博弈升级） */
struct FPressurePlay
{
	int32 Id = INDEX_NONE;
	FCivilizationHandle Initiator;
	FCivilizationHandle Target;
	uint8 Demand = 0;
	FCityHandle City;
	float Amount = 0.0f;
	FName PolicyId;
	uint8 Stage = 0;
	int32 StageTurn = 0;
	TArray<FCivilizationHandle> InitiatorSide;
	TArray<FCivilizationHandle> TargetSide;
	/** 怎么了结的：Complied 照办 · Withdrew 我方退让 · Peace 议和 · Void 作废 */
	FName Outcome;
	/** 对方的反要求（提出那一段提，Num = 没有）：发起方退让、或打起来以后发起方求和时，发起方照付（2026-10-26 用户定补上） */
	uint8 CounterDemand = (uint8)EPressureDemand::Num;
	FCityHandle CounterCity;
	float CounterAmount = 0.0f;
	FName CounterPolicy;

	friend FArchive& operator<<(FArchive& Ar, FPressurePlay& P)
	{
		Ar << P.Id << P.Initiator << P.Target << P.Demand << P.City << P.Amount << P.PolicyId << P.Stage << P.StageTurn << P.InitiatorSide << P.TargetSide << P.Outcome;
		Ar << P.CounterDemand << P.CounterCity << P.CounterAmount << P.CounterPolicy;   // 反要求（L7a 待审 g14，2026-10-26）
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

/** 议和条款的一条（第一版落地 L7a-7）：提议方要答复方给的东西 */
struct FPeaceTerm
{
	uint8 Demand = 0;
	FCityHandle City;
	float Amount = 0.0f;
	FName PolicyId;

	friend FArchive& operator<<(FArchive& Ar, FPeaceTerm& T)
	{
		Ar << T.Demand << T.City << T.Amount << T.PolicyId;
		return Ar;
	}
};

/** 全部盟约状态（`FXWWorld::Pacts`，进存档） */
struct FWorldPacts
{
	TArray<FPressurePlay> Plays;
	int32 NextPlay = 0;
	TArray<FAllyCall> Calls;
	/** 挂着的议和条款：提议方 → 答复方 → 条款（三档关系的议和提议在外交里，条款跟着它，过期一起清） */
	TMap<FCivilizationHandle, TMap<FCivilizationHandle, TArray<FPeaceTerm>>> PeaceTerms;

	friend FArchive& operator<<(FArchive& Ar, FWorldPacts& P)
	{
		Ar << P.Plays << P.NextPlay << P.Calls;
		int32 Num = P.PeaceTerms.Num();
		Ar << Num;
		if (Ar.IsLoading())
		{
			P.PeaceTerms.Reset();
			for (int32 I = 0; I < Num; ++I)
			{
				FCivilizationHandle K;
				TMap<FCivilizationHandle, TArray<FPeaceTerm>> V;
				Ar << K;
				XWArchive::SerializeSorted(Ar, V);
				P.PeaceTerms.Add(K, MoveTemp(V));
			}
		}
		else
		{
			TArray<FCivilizationHandle> Keys;
			P.PeaceTerms.GetKeys(Keys);
			Keys.Sort();
			for (FCivilizationHandle K : Keys) { Ar << K; XWArchive::SerializeSorted(Ar, P.PeaceTerms[K]); }
		}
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
	/** 还在进行（没到「打起来」也没了结）的施压；Civ 是发起方或对象 */
	XWCORE_API const FPressurePlay* FindActivePlay(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Other);
	/** Civ 里能去 Of 当王的联姻血脉（成年、活着）；没有 → 空 */
	XWCORE_API FPersonHandle FindBloodHeir(const FXWWorld& World, FCivilizationHandle Of, FCivilizationHandle In);
	/** 议和条款对答复方值多少（城、金币、称臣……按交易估价；规则兜底答议和读） */
	XWCORE_API float GetPeaceTermsCost(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Accepter);

	// --- 敕令（敕令表 Foreign / Play 的新敕令转到这里）---
	XWCORE_API bool Handles(FName EdictId);
	/** 对象、条件与对方的王答不答应（只读）；不行返回失败 */
	XWCORE_API FCommandResult Check(const FXWWorld& World, FName EdictId, const FXWCommand& C, FCivilizationHandle Civ);
	/** 结算（Check 过了才调）；返回办成的档（世界事件 EdictDone 的 Count） */
	XWCORE_API int32 Execute(FXWWorld& World, FName EdictId, const FXWCommand& C, FCivilizationHandle Civ);

	/** 议和带条款（敕令「议和」与施压的战争目标）：By 提给 Target 的议和附上这些条款 */
	XWCORE_API void SetPeaceTerms(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<FPeaceTerm>& Terms);
	/** 从指令里读条款（`Ids` = 要求的英文 Id，`TargetCity` 割的城、`Amount` 赔款、`Ids` 里 Policy 后面跟国策 Id） */
	XWCORE_API void ReadPeaceTerms(const FXWCommand& C, TArray<FPeaceTerm>& Out);

	// --- 结算 ---
	XWCORE_API void TickTurn(FXWWorld& World);
	XWCORE_API void TickYear(FXWWorld& World);
}
