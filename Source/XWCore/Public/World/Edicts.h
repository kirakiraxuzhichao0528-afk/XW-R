// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"
#include "Core/XWArchive.h"
#include "World/Network.h"
#include "World/Commands.h"
#include "World/Tarot.h"

class FXWWorld;

/**
 * 敕令（第一版落地 L3b，卡 `DevDocs/2-Systems/COURT/敕令.md`）：玩家（主角，犹格文明的王）对自己国家下的命令。
 *
 * - 敕令表 `Edicts.csv`：一道一行。包旧指令的（`Verb` 不空，如宣战、任免）玩家照旧下原指令，指令层的关卡先过一遍敕令的检查；
 *   新敕令走动词 `IssueEdict`（Id = 敕令）
 * - 检查：解锁（星）→ 冷却 → 金币 → 精力（`XWAuthority`）→ 过审 → 承办人听令（`XWObedience`）→ 结算
 * - 结算：立刻（当场）或差事（`XWErrands`，差事结束时按评价结算）；博弈在 L7a
 * - 只管玩家（来源玩家或场景）；基础敕令挂的星对所有文明都卡对应的动词（`GateAll`，用户定 N1 乙）
 * - 过审按政体的审议（`Regimes.csv` 的 `Review`）：议事 / 投票 / 教会否决；被驳可以强行颁布（伤名分）
 * - 年号、谋划、过审许诺也记在这里（存档一段）
 */

enum class EEdictClass : uint8 { Policy = 0, Appoint, Dispatch, Rescript, Reward, Rite, Foreign, Num };   // 差遣与密谕 L9c 合成「派遣」Dispatch，暗中的看 bSecret
XWCORE_API const TCHAR* GetEdictClassId(EEdictClass Class);

enum class EEdictSettle : uint8 { Instant = 0, Errand, Play, Num };
XWCORE_API const TCHAR* GetEdictSettleId(EEdictSettle Settle);

/** 下令时要填的对象 */
enum class EEdictTarget : uint8 { None = 0, Person, City, Civ, PersonOrCiv, Num };
XWCORE_API const TCHAR* GetEdictTargetId(EEdictTarget Target);

/** 要不要过审：No 不过 · Yes 过 · HighOffice 对象有二级以上职位才过（处死，用户定乙） */
enum class EEdictReview : uint8 { No = 0, Yes, HighOffice, Num };
XWCORE_API const TCHAR* GetEdictReviewId(EEdictReview Review);

/** 政体的审议（`Regimes.csv` 的 `Review` 列，政体维度「审议」） */
enum class ERegimeReview : uint8 { None = 0, Council, Vote, ChurchVeto, Num };
XWCORE_API const TCHAR* GetRegimeReviewId(ERegimeReview Review);

/** 过审时玩家选的做法（`FXWCommand::Review`） */
enum class EEdictReviewMode : uint8 { Normal = 0, Pressure, Force, Num };

struct FEdictDef
{
	FName Id;
	EEdictClass Class = EEdictClass::Reward;
	/** 形态：Code 法典 · Intent 意图 · Quick 快速 */
	FName Form;
	EEdictSettle Settle = EEdictSettle::Instant;
	/** 包的旧指令（`ECommandVerb::Num` = 新敕令，走 `IssueEdict`） */
	ECommandVerb Verb = ECommandVerb::Num;
	EEdictTarget Target = EEdictTarget::None;
	EEdictReview Review = EEdictReview::No;
	/** 利害：审的人的反对分（全体） */
	float Stake = 0.0f;
	/** 危险度（承办人听令时减） */
	float Danger = 0.0f;
	/** 国库花多少金币 */
	float Gold = 0.0f;
	/** 冷却（年；0 = 没有） */
	float CooldownYears = 0.0f;
	/** 差事种类（`ErrandKinds.csv`；差事结算的才填） */
	FName ErrandKind;
	/** 没点星时对所有文明都卡 `Verb`（基础敕令，用户定 N1 乙） */
	bool bGateAll = false;
	/** 暗中（L9c 派遣树：原来的密谕一类）：使馆、花色按它认 */
	bool bSecret = false;
	/** 对对象是坏事（处死、贬斥、离间、谣言、监视……，L3d-4）：承办人在乎那个人就更不肯；违了「保他」的承诺 */
	bool bHarms = false;
	/** 还没做：去向的步号（L7a……）；空 = 这一步做了 */
	FName Status;
	/** 是哪张小阿卡纳的点数（第一版落地 L8c5t）：王牌 ~ 十 = 力度，骑士 = 差事，王后 = 近臣与宠臣，国王 = 王亲自的大事；花色按精力推（`GetSuit`） */
	ETarotRank Rank = ETarotRank::Num;
	/** 派遣树的小类（L9c 第 11 行界面；只有 Dispatch 填）：Post 城里的岗位 · Build 城外营建 · Explore 探索与神迹 · People 人事 · Faith 信仰 · Military 军务 · Plot 密谋 */
	FName Group;
	/** 派遣下去挑做法用哪种差事的规划网（差事结算的照 ErrandKind；派出城的传教、出征填这里） */
	FName PlanKind;
	/** 一个人去做的事（L9c 神授）：下给神授的人时不花精力、不判听令 */
	bool bSolo = false;
	/** 敕令的种（`EdictKinds.csv`，22 种）与路（Edict 敕令 · Free 不占次数 · Rescript 只在案里准 · Delegated 下放 · Entry 入口 · Delete 待删；2.0 落地 C1-6） */
	FName Kind;
	FName Route;
	/** 这一道自己要立哪个机构才能下（`Edicts.csv` 的 Unlock，只写按手法的例外：大赦、巡察一事）；空 = 看种（内容审核第 8 批） */
	FName Unlock;
	FString DisplayName;
};

/** 敕令的种（`EdictKinds.csv`，2.0 落地 C1-6） */
struct FEdictKindDef
{
	FName Id;
	/** 敕令页的分页（八门） */
	FName Gate;
	/** 立了哪个机构才能下（内容审核第 8 批起真按它开放：立过这个机构就能下；空 = 开局） */
	FName Unlock;
	FString DisplayName;
};

/** 一国的敕令状态 */
struct FCivEdictState
{
	/** 每道敕令上一次下的回合（冷却） */
	TMap<FName, int32> LastIssued;
	/** 年号：文字表 `ReignNames.<Key>` 的键、起始回合 */
	FName Reign;
	int32 ReignStartTurn = 0;
	/** 这一国用过几个年号（挑下一个） */
	int32 ReignCount = 0;
	/** 年号是给哪位王起的（王换人自动改元） */
	FPersonHandle ReignKing;

	friend FArchive& operator<<(FArchive& Ar, FCivEdictState& S)
	{
		XWArchive::SerializeSorted(Ar, S.LastIssued);
		Ar << S.Reign << S.ReignStartTurn << S.ReignCount << S.ReignKing;
		return Ar;
	}
};

/**
 * 王许下的承诺：
 * - 过审许诺（L3b-5，`Spared` 空）：期限内赏了他就兑现，过期没赏就违约
 * - 保他（L3d-4，讨价还价）：期限内不对 `Spared` 下坏事敕令；下了就违约，到期算兑现
 */
struct FEdictPromise
{
	FCivilizationHandle Civ;
	FPersonHandle Person;
	float Amount = 0.0f;
	int32 Deadline = 0;
	int32 Document = INDEX_NONE;
	FPersonHandle Spared;

	friend FArchive& operator<<(FArchive& Ar, FEdictPromise& P)
	{
		Ar << P.Civ << P.Person << P.Amount << P.Deadline << P.Document << P.Spared;
		return Ar;
	}
};

/** 抗旨还没受罚（L3d-4）：到期王没罚他，本国二级职位对王畏惧降 */
struct FEdictDefiance
{
	FCivilizationHandle Civ;
	FPersonHandle Person;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FEdictDefiance& D)
	{
		Ar << D.Civ << D.Person << D.Turn;
		return Ar;
	}
};

enum class ESchemeStatus : uint8 { Active = 0, Succeeded, Failed, Void, Abandoned, Num };

/** 谋划（L3b-7）：玩家定一个大目标，敕令挂在它下面只做归类与记账 */
struct FScheme
{
	int32 Id = INDEX_NONE;
	FCivilizationHandle Civ;
	/** 目标种类（`SchemeGoals.csv`） */
	FName Goal;
	/** 目标（人或国） */
	FNetNode Target;
	int32 StartTurn = 0;
	int32 Deadline = 0;
	ESchemeStatus Status = ESchemeStatus::Active;
	int32 EndTurn = 0;
	/** 开谋划时的快照：削弱比城数、栽培比序列（`ESequenceRank` 的下标）；换王比 StartKing */
	int32 StartValue = 0;
	FPersonHandle StartKing;
	/** 挂在它下面下过几道敕令 */
	int32 EdictCount = 0;

	friend FArchive& operator<<(FArchive& Ar, FScheme& S)
	{
		uint8 Status = (uint8)S.Status;
		Ar << S.Id << S.Civ << S.Goal << S.Target << S.StartTurn << S.Deadline << Status << S.EndTurn << S.StartValue << S.StartKing << S.EdictCount;
		S.Status = (ESchemeStatus)Status;
		return Ar;
	}
};

/** 全部敕令状态（进存档） */
struct FWorldEdicts
{
	TMap<FCivilizationHandle, FCivEdictState> Civs;
	TArray<FEdictPromise> Promises;
	TArray<FScheme> Schemes;
	int32 NextScheme = 0;
	TArray<FEdictDefiance> Defiances;

	friend FArchive& operator<<(FArchive& Ar, FWorldEdicts& E)
	{
		XWArchive::SerializeSorted(Ar, E.Civs);
		Ar << E.Promises << E.Schemes << E.NextScheme << E.Defiances;
		return Ar;
	}
};

/** 一个审的人怎么投 */
struct FEdictVote
{
	FPersonHandle Person;
	float Will = 0.0f;
	bool bYes = false;
};

/** 过审的结果 */
struct FEdictReviewResult
{
	ERegimeReview Kind = ERegimeReview::None;
	TArray<FEdictVote> Votes;
	int32 Yes = 0;
	int32 No = 0;
	/** 过了（王独断、没人审、过半赞成；教会否决 = 反对没过半） */
	bool bPassed = true;
	/** 强行颁布要掉几点名分 */
	float ForcePenalty = 0.0f;
};

/** 参数（`Params.csv` 的 Edicts 段） */
struct FEdictParams
{
	/** 一次临世能下几道敕令（汇总第 41 条：三种三次不变；2.0 落地 C1-6） */
	int32 CourtUses = 3;
	// --- 过审（L3b-2；意愿的各项 L3d-4 起在 Obedience 段，和听令同一套）---
	/** 他自己是对象且吃亏（被撤、被罚）的反对分；得利的人减这么多 */
	float SelfStake = 30.0f;
	/** 许诺换票：这一票意愿 +；默认许多少金币；期限（回合） */
	float WillPromise = 20.0f;
	float PromiseGold = 30.0f;
	int32 PromiseTurns = 4;
	/** 施压：全体意愿 +；代价：审的人对王尊敬 −、怨恨 + */
	float WillPressure = 10.0f;
	float PressureRespect = 3.0f;
	float PressureResentment = 2.0f;
	/** 掌玺大臣府封还（2.0 落地 C1-6）：分量 + 掌玺大臣对王的不满过了这条线就封还；王强行签发本国人对王尊敬 −（名分现算后就是这个） */
	float SealStakeLine = 20.0f;
	float ForceRespect = 5.0f;
	/** 强行颁布：投反对的人怨恨 + */
	float ForceResentment = 5.0f;
	/** 违约：信任 −、怨恨 +、名分 − */
	float BrokenTrust = 10.0f;
	float BrokenResentment = 10.0f;
	float BrokenLegitimacy = 1.0f;
	/** 兑现：感恩 + */
	float KeptGratitude = 5.0f;
	/** 讨价还价许诺「事后回城休养」（2026-10-26 用户定）：差事办完后休养几回合；这期间又派他办差事算违约（信任 −、怨恨 +，同上；不扣名分），休满算兑现（感恩 +） */
	int32 BargainRestTurns = 4;

	// --- 走样（L3b-1）---
	/** 承办人卖不卖力：1 + (恩 − 恨) ÷ 它，夹在 Min ~ Max */
	float EagerDivisor = 100.0f;
	float EagerMin = 0.7f;
	float EagerMax = 1.3f;

	// --- 赏罚（L3b-3）---
	float RewardSmall = 20.0f;
	float RewardLarge = 60.0f;
	/** 一国同时几个宠臣 */
	int32 FavoriteMax = 1;
	/** 宠臣办差事进度 +% */
	float FavoriteProgressPct = 20.0f;
	/** 监察办巡查、监视进度 +%（L3d-3） */
	float CensorProgressPct = 25.0f;
	/** 同僚（本国二级职位的人）看在眼里：重赏、恩宠招嫉妒（对他怨恨 +）；贬斥、处死让他们怕王（畏惧 +） */
	float RewardEnvy = 2.0f;
	float FavorEnvy = 5.0f;
	float DemoteFear = 3.0f;
	/** 召见（2.0 落地 C1-7，用户 11-08）：一次临世几次；两次临世之间每年为突发的事召见几位（只能召见那几卷突发案有关的人），不花神性 */
	int32 SummonsPerCourt = 2;
	int32 SummonsPerYear = 3;
	/** 庆功：本国人对王尊敬 +（2.0 落地 C1-6；占位） */
	float CelebrateRespect = 2.0f;
	/** 失宠（撤恩宠、贬斥）：同僚对他轻蔑 +（L3d-7） */
	float DisgraceContempt = 10.0f;
	/** 巡查查出故意瞒报：本国人对上奏的人轻蔑 +（贪污被揭发那一类，L3d-6） */
	float ExposedLieContempt = 10.0f;
	float ExecuteFear = 10.0f;

	// --- 年号（L3b-4）---
	float ChangeEraLegitimacy = 5.0f;

	// --- 谋划（L3b-7）---
	/** 同时能开几个：没有政体或远古政体、古典政体；主角主教以上再 + */
	int32 SchemesBishopBonus = 1;

	// --- 密谕（L3b-6）---
	/** 败露失败：目标对王仇恨 +、目标国关系值 −、本国二级职位的人对王尊敬 − */
	float ExposedHatred = 20.0f;
	float ExposedRelation = 20.0f;
	float ExposedRespect = 3.0f;
	/** 收买要授权多少金币 */
	float BribeMinGold = 30.0f;
	/** 历练：授权每这么多神性进度 +10% */
	float TrainingDivinityStep = 10.0f;
	// --- 小阿卡纳（L8c5t）---
	/** 宫廷牌记几点（王牌 ~ 十就是 1 ~ 10）：侍从、骑士、王后、国王 */
	float PagePips = 2.0f;
	float KnightPips = 6.0f;
	float QueenPips = 7.0f;
	float KingPips = 9.0f;
	// --- 调解（L8c5t）---
	/** 两人之间有一边的仇恨或怨恨到这么多才能调解；双方对对方仇恨、怨恨各 − 它；对王感恩 + */
	float MediateFeud = 40.0f;
	float MediateRelief = 15.0f;
	float MediateGratitude = 3.0f;
	/** 派队的敕令：同伴对领队的怨恨或仇恨到这么多就不肯同队（规则兜底挑同伴读同一条）（第一版落地 L9c-E1 从代码挪来） */
	float TeamRefuseLine = 40.0f;
	/** 谋划「交好」：目标国对本国的关系值到这么多算成（第一版落地 L9c-E1 从代码挪来） */
	float BefriendOpinionLine = 60.0f;

	// --- 内容审核第 1 批（2026-11-12，数都是占位，交数值统一调）---
	/** 优先晋升：一国同时点名几人 */
	int32 PromoteFirstMax = 3;
	/** 改封：两座城一年产出合计之差 × 这个 = 封君感恩（换好了）或记恨（换差了）的量，封顶 MoveFiefCap */
	float MoveFiefScale = 0.2f;
	float MoveFiefCap = 20.0f;
	/** 考绩：看最近几年的差事；办成一桩按评价 1 ~ 4 分、办砸一桩扣 FailPenalty；分 ≥ UpScore 升一品，< 0 或查出过贪污罢官，其余留任 */
	float EvaluateYears = 10.0f;
	float EvaluateUpScore = 6.0f;
	float EvaluateFailPenalty = 2.0f;
	/** 一族连罪制（内容审核第 5 批）：有人被判罪时家里的成年人对王怕、恨各加多少（占位） */
	float GuiltFear = 5.0f;
	float GuiltHatred = 5.0f;
	/** 教区署每年考绩（内容审核第 4 批）：被降一品的人对主事恨加多少（占位） */
	float EvaluateDemoteHatred = 5.0f;
	/** 戒律署审案：主事对他的恨到这么多就判重一档（续关一年，占位） */
	float TrialGrudgeLine = 40.0f;
	/** 赈灾：钱到了那座城几年里安宁加多少 */
	float ReliefYears = 5.0f;
	float ReliefSerenity = 15.0f;
	float AmnestyYears = 3.0f;
	float AmnestySerenity = 10.0f;
};

namespace XWEdicts
{
	XWCORE_API const TArray<FEdictDef>& GetAll();
	XWCORE_API const TArray<FEdictKindDef>& GetKinds();
	/** 改（内容审核第 2 批）：敕令在 L3、奏章在 L5，奏章那边注册「查这一本」「记改了」两个办法，敕令不往上调 */
	struct FAmendTarget
	{
		/** 这本在哪卷案（INDEX_NONE = 没有这本、不是这一国的、批完了或不在案里） */
		int32 Case = INDEX_NONE;
		FName Cause;
		/** 它带的提议是哪道敕令（不是敕令、或是拟回来的一组 = 空） */
		FName ProposalEdict;
	};
	using FAmendLookup = FAmendTarget (*)(const FXWWorld& World, int32 Memorial, FCivilizationHandle Civ);
	using FAmendDone = void (*)(FXWWorld& World, int32 Memorial, FPersonHandle By);
	XWCORE_API void SetAmendHooks(FAmendLookup Lookup, FAmendDone Done);
	XWCORE_API const FEdictKindDef* FindKind(FName Id);
	/** 犹格之国王自己定内容的敕令（路是 Edict、不是准了的提议）：只在临世里下、占这次临世的次数（2.0 落地 C1-6） */
	XWCORE_API bool UsesCourt(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command);
	XWCORE_API const FEdictDef* Find(FName Id);
	/** 包这条旧指令的敕令（没有返回空） */
	XWCORE_API const FEdictDef* FindByVerb(ECommandVerb Verb);
	/** 这道敕令的花色（第一版落地 L8c5t，用户定 A）：它花的那类精力——内政星币、外交宝剑、军事权杖、神事圣杯；不花精力的按类（国策、赏罚、任免、差遣星币，对外、密谕宝剑，礼仪圣杯） */
	XWCORE_API ETarotSuit GetSuit(const FXWWorld& World, const FEdictDef& Def);
	/** 这道敕令记几点（王牌 ~ 十 = 1 ~ 10，宫廷牌看参数） */
	XWCORE_API float GetPips(const FEdictDef& Def);
	/** 承办人听令时这道敕令的危险度（不是敕令返回 −1） */
	XWCORE_API float GetDanger(FName Id);

	/** 这国点亮了解锁这道敕令的星没有 */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def);
	/** 冷却还剩几回合（0 = 能下） */
	XWCORE_API int32 GetCooldownLeft(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def);

	/** 过审：谁审、每人怎么投、过没过（Command 带施压、许诺；Target 是对象） */
	XWCORE_API FEdictReviewResult Review(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, const FXWCommand& Command);
	/** 这道令要不要过审（处死看对象的职位） */
	XWCORE_API bool NeedsReview(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command);

	// --- 给谕令单读的（C3 第 6 步，只读，不改规则）---

	/** 敕令的细目（任官是被换下的人那个官职、宣战是战争目标；神谕「@细目」照它比） */
	XWCORE_API FName GetDetail(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command);

	/** 承办人候选一位：按（对王的恩 + 这类差事看的几维平均）排；Busy = 手上在办几件 */
	struct FEdictCandidate
	{
		FPersonHandle Person;
		float Score = 0.0f;
		float Attr = 0.0f;
		float Grace = 0.0f;
		int32 Busy = 0;
	};
	/** 一道敕令的承办人候选（本国成年、站得住、不是主角也没神授的人），没差事的在前、各自按分数高到低；原网页 SuggestLeader 那一套搬进来，返回全部 */
	XWCORE_API void GetCandidates(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictCandidate>& Out);

	/** 一道敕令的预计（不开差事、不改世界）：立即生效还是差事、差事大约几回合；带钱的预算够不够（Enough · Tight · Short）与国库前后；立即拨给城的落点 */
	struct FEdictEstimate
	{
		bool bInstant = true;
		int32 Turns = 0;
		FName Budget;
		float GoldBefore = 0.0f;
		float GoldAfter = 0.0f;
		FCityHandle City;
		float Amount = 0.0f;
	};
	XWCORE_API FEdictEstimate Estimate(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Command);

	/**
	 * 差遣外派（第一版落地 L8c6-1）：派人出城做外派工作的敕令（出征、建城、闯神迹、救人、探查、传教）。
	 * 外派工作在规则兜底那一层，敕令只管关卡（精力、听令）：检查与执行交给那边登记的派人。
	 * 命令：Actor 领头的人、People 同去的人、Tiles 每人的目标格（按 Actor、People 的顺序）、TargetCity、Ids[0] 工作的 Id、City 从哪座城派
	 */
	struct FEdictDispatch
	{
		bool (*Check)(const FXWWorld& World, const FXWCommand& Command, FCommandResult& OutFail) = nullptr;
		bool (*Run)(FXWWorld& World, const FXWCommand& Command) = nullptr;
	};
	XWCORE_API void SetDispatch(FName EdictId, const FEdictDispatch& Dispatch);
	/** 这道敕令执行完以后再叫（第一版落地 L8b-5：召见开对话）；敕令不回头调登记方 */
	XWCORE_API void SetAfterExecute(FName EdictId, void (*Fn)(FXWWorld& World, const FXWCommand& Command));

	/** `IssueEdict` 的检查与执行（指令层调） */
	XWCORE_API FCommandResult Check(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API FCommandResult Execute(FXWWorld& World, const FXWCommand& Command);

	/** 年号：现在叫什么、第几年（N 从 1 起） */
	XWCORE_API FString GetReignText(const FXWWorld& World, FCivilizationHandle Civ);

	/** 谋划（L3b-7） */
	XWCORE_API int32 GetSchemeLimit(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API int32 CountActiveSchemes(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API FCommandResult CheckOpenScheme(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API int32 OpenScheme(FXWWorld& World, const FXWCommand& Command);
	XWCORE_API bool CloseScheme(FXWWorld& World, FCivilizationHandle Civ, int32 Id);

	/** 回合结束：许诺到期、谋划判定、年号（王换人自动改元） */
	XWCORE_API void TickTurn(FXWWorld& World);
}
