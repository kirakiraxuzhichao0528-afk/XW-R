// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"
#include "Core/XWArchive.h"
#include "World/Network.h"
#include "World/Commands.h"

class FXWWorld;

/**
 * 敕令（卡 `DevDocs/2-Systems/COURT/敕令.md`）：玩家（主角，犹格文明的王）对自己国家下的命令。
 *
 * - 敕令表 `Edicts.csv`：一道一行。包旧指令的（`Verb` 不空，如宣战、任免）玩家照旧下原指令，指令层的关卡先过一遍敕令的检查；
 *   新敕令走动词 `IssueEdict`（Id = 敕令）
 * - 检查：解锁 → 冷却 → 金币 → 过审 → 承办人听令（`XWObedience`）→ 结算
 * - 结算：立刻（当场）或差事（`XWErrands`，差事结束时按评价结算） 
 * - 只管玩家（来源玩家或场景）；基础敕令挂的星对所有文明都卡对应的动词（`GateAll`）
 * - 过审：立了掌玺大臣府的，掌玺大臣看分量与他对王的不满，过线就封还；王可以强行颁布（本国人对王尊敬 −）
 * - 年号、谋划、过审许诺也记在这里（存档一段）
 */

enum class EEdictClass : uint8 { Policy = 0, Appoint, Dispatch, Rescript, Reward, Rite, Foreign, Num };   // 派遣 Dispatch 含差遣与密谕，暗中的看 bSecret
XWCORE_API const TCHAR* GetEdictClassId(EEdictClass Class);

enum class EEdictSettle : uint8 { Instant = 0, Errand, Play, Num };
XWCORE_API const TCHAR* GetEdictSettleId(EEdictSettle Settle);

/** 下令时要填的对象 */
enum class EEdictTarget : uint8 { None = 0, Person, City, Civ, PersonOrCiv, Num };
XWCORE_API const TCHAR* GetEdictTargetId(EEdictTarget Target);

/** 要不要过审：No 不过 · Yes 过 · HighOffice 对象有二级以上职位才过（处死） */
enum class EEdictReview : uint8 { No = 0, Yes, HighOffice, Num };
XWCORE_API const TCHAR* GetEdictReviewId(EEdictReview Review);

/** 过审的种类：None 没人审 · Council 掌玺大臣封还（没有过审投票） */
enum class ERegimeReview : uint8 { None = 0, Council, Num };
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
	/** 没点星时对所有文明都卡 `Verb`（基础敕令） */
	bool bGateAll = false;
	/** 暗中（密谕一类）：使馆按它认 */
	bool bSecret = false;
	/** 对对象是坏事（处死、贬斥、离间、谣言、监视……）：承办人在乎那个人就更不肯；违了「保他」的承诺 */
	bool bHarms = false;
	/** 派遣树的小类（只有 Dispatch 填）：Post 城里的岗位 · Build 城外营建 · Explore 探索与神迹 · People 人事 · Faith 信仰 · Military 军务 · Plot 密谋 */
	FName Group;
	/** 派遣下去挑做法用哪种差事的规划网（差事结算的照 ErrandKind；派出城的传教、出征填这里） */
	FName PlanKind;
	/** 一个人去做的事：下给神授的人时不判听令 */
	bool bSolo = false;
	/** 敕令的种（`EdictKinds.csv`，22 种）与路（Edict 敕令 · Free 不占次数 · Rescript 只在案里准 · Delegated 下放 · Entry 入口 · Delete 待删） */
	FName Kind;
	FName Route;
	/** 这一道自己要立哪个机构才能下（`Edicts.csv` 的 Unlock，只写按手法的例外：大赦、巡察一事）；空 = 看种 */
	FName Unlock;
	/** 除了对象与承办人还要填的栏（`Edicts.csv` 的 Fields，`|` 隔开；取值见 `XWEdicts::GetFieldIds`） */
	TArray<FName> Fields;
	FString DisplayName;
};

/** 谕令单上一个能挑的选项（对象或一栏）：只填用得上的几样 */
struct FEdictChoice
{
	FPersonHandle Person;
	FCityHandle City;
	FCivilizationHandle Civ;
	FName Id;
	int32 Slot = INDEX_NONE;
	/** 营建的新区域、神迹落在哪一格（别的栏不用） */
	int32 Tile = INDEX_NONE;
	FItemHandle Item;
	FText Name;
	FText Sub;
	/** 照草稿里已挑的对象现判挑不了的原因（空 = 能挑）：栏的选项和下达时的检查一致 */
	FText Blocked;
};

/** 敕令的种（`EdictKinds.csv`） */
struct FEdictKindDef
{
	FName Id;
	/** 敕令页的分页（八门） */
	FName Gate;
	/** 立了哪个机构才能下（立过这个机构就能下；空 = 开局） */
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
 * - 过审许诺（`Spared` 空）：期限内赏了他就兑现，过期没赏就违约
 * - 保他（讨价还价）：期限内不对 `Spared` 下坏事敕令；下了就违约，到期算兑现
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

/** 抗旨还没受罚：到期王没罚他，本国二级职位对王畏惧降 */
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

/** 谋划：玩家定一个大目标，敕令挂在它下面只做归类与记账 */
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
		uint8 Status = static_cast<uint8>(S.Status);
		Ar << S.Id << S.Civ << S.Goal << S.Target << S.StartTurn << S.Deadline << Status << S.EndTurn << S.StartValue << S.StartKing << S.EdictCount;
		S.Status = static_cast<ESchemeStatus>(Status);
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
	/** 过了（没人审，或掌玺大臣没封还） */
	bool bPassed = true;
	/** 强行颁布要掉几点名分 */
	float ForcePenalty = 0.0f;
};

/** 参数（`Params.csv` 的 Edicts 段） */
struct FEdictParams
{
	/** 一次临世能下几道敕令 */
	int32 CourtUses = 3;
	// --- 过审（意愿的各项在 Obedience 段，和听令同一套） ---
	/** 他自己是对象且吃亏（被撤、被罚）的反对分；得利的人减这么多 */
	float SelfStake = 30.0f;
	/** 许诺换票：这一票意愿 +；默认许多少金币；期限（回合） */
	float WillPromise = 20.0f;
	float PromiseGold = 30.0f;
	int32 PromiseTurns = 4;
	/** 施压：全体意愿 +；代价：审的人对王尊敬 −、怨恨 + */
	float WillPressure = 10.0f;
	float PressureRespect = 3.0f;
	float PressureHatred = 2.0f;
	/** 掌玺大臣府封还：分量 + 掌玺大臣对王的不满过了这条线就封还；王强行签发本国人对王尊敬 −（名分现算后就是这个） */
	float SealStakeLine = 20.0f;
	float ForceRespect = 5.0f;
	/** 强行颁布：投反对的人怨恨 + */
	float ForceHatred = 5.0f;
	/** 违约：信任 −、怨恨 +、名分 − */
	float BrokenTrust = 10.0f;
	float BrokenHatred = 10.0f;
	float BrokenLegitimacy = 1.0f;
	/** 兑现：感恩 + */
	float KeptGratitude = 5.0f;
	/** 讨价还价许诺「事后回城休养」：差事办完后休养几回合；这期间又派他办差事算违约（信任 −、怨恨 +，同上；不扣名分），休满算兑现（感恩 +） */
	int32 BargainRestTurns = 4;

	// --- 走样 ---
	/** 承办人卖不卖力：1 + (恩 − 恨) ÷ 它，夹在 Min ~ Max */
	float EagerDivisor = 100.0f;
	float EagerMin = 0.7f;
	float EagerMax = 1.3f;

	// --- 赏罚 ---
	float RewardSmall = 20.0f;
	float RewardLarge = 60.0f;
	/** 一国同时几个宠臣 */
	int32 FavoriteMax = 1;
	/** 宠臣办差事进度 +% */
	float FavoriteProgressPct = 20.0f;
	/** 监察办巡查、监视进度 +% */
	float CensorProgressPct = 25.0f;
	/** 同僚（本国二级职位的人）看在眼里：重赏、恩宠招嫉妒（对他怨恨 +）；贬斥、处死让他们怕王（畏惧 +） */
	float RewardEnvy = 2.0f;
	float FavorEnvy = 5.0f;
	float DemoteFear = 3.0f;
	/** 召见：一次临世几次；两次临世之间每年为突发的事召见几位（只能召见那几卷突发案有关的人），不花神性 */
	int32 SummonsPerCourt = 2;
	int32 SummonsPerYear = 3;
	/** 庆功：本国人对王尊敬 +（占位） */
	float CelebrateRespect = 2.0f;
	/** 失宠（撤恩宠、贬斥）：同僚对他轻蔑 + */
	float DisgraceContempt = 10.0f;
	/** 巡查查出故意瞒报：本国人对上奏的人轻蔑 +（贪污被揭发那一类） */
	float ExposedLieContempt = 10.0f;
	float ExecuteFear = 10.0f;

	// --- 年号 ---
	float ChangeEraLegitimacy = 5.0f;

	// --- 谋划 ---
	/** 同时能开几个：没有政体或远古政体、古典政体；主角主教以上再 + */
	int32 SchemesBishopBonus = 1;

	// --- 密谕 ---
	/** 败露失败：目标对王仇恨 +、目标国关系值 −、本国二级职位的人对王尊敬 − */
	float ExposedHatred = 20.0f;
	float ExposedRelation = 20.0f;
	float ExposedRespect = 3.0f;
	/** 收买要授权多少金币 */
	float BribeMinGold = 30.0f;
	/** 历练：授权每这么多神性进度 +10% */
	float TrainingDivinityStep = 10.0f;
	// --- 调解 ---
	/** 两人之间有一边的仇恨或怨恨到这么多才能调解；双方对对方仇恨、怨恨各 − 它；对王感恩 + */
	float MediateFeud = 40.0f;
	float MediateRelief = 15.0f;
	float MediateGratitude = 3.0f;
	/** 派队的敕令：同伴对领队的怨恨或仇恨到这么多就不肯同队（规则兜底挑同伴读同一条） */
	float TeamRefuseLine = 40.0f;
	/** 谋划「交好」：目标国对本国的关系值到这么多算成 */
	float BefriendOpinionLine = 60.0f;

	// --- 数都是占位，交数值统一调 ---
	/** 优先晋升：一国同时点名几人 */
	int32 PromoteFirstMax = 3;
	/** 改封：两座城一年产出合计之差 × 这个 = 封君感恩（换好了）或记恨（换差了）的量，封顶 MoveFiefCap */
	float MoveFiefScale = 0.2f;
	float MoveFiefCap = 20.0f;
	/** 考绩：看最近几年的差事；办成一桩按评价 1 ~ 4 分、办砸一桩扣 FailPenalty；分 ≥ UpScore 升一品，< 0 或查出过贪污罢官，其余留任 */
	float EvaluateYears = 10.0f;
	float EvaluateUpScore = 6.0f;
	float EvaluateFailPenalty = 2.0f;
	/** 一族连罪制：有人被判罪时家里的成年人对王怕、恨各加多少（占位） */
	float GuiltFear = 5.0f;
	float GuiltHatred = 5.0f;
	/** 教区署每年考绩：被降一品的人对主事恨加多少（占位） */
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
	/** 改：敕令在 L3、奏章在 L5，奏章那边注册「查这一本」「记改了」两个办法，敕令不往上调 */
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
	/** 犹格之国王自己定内容的敕令（路是 Edict、不是准了的提议）：只在临世里下、占这次临世的次数 */
	XWCORE_API bool UsesCourt(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Command);
	XWCORE_API const FEdictDef* Find(FName Id);
	/** 包这条旧指令的敕令（没有返回空） */
	XWCORE_API const FEdictDef* FindByVerb(ECommandVerb Verb);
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

	// --- 给谕令单读的（只读，不改规则） ---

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

	// --- 谕令单的对象与栏（EdictFields.cpp；玩家、神谕、开发命令共用，只读） ---

	/** Fields 一列认的栏：Office 官职 · Duty 职守 · Policy 国策 · Luxury 奇珍 · Item 库里的物品 · Partner 另一个人 · Mode 做法（拆散） · Fief 封地 · Deceased 故人 · Rank 爵等 · Goods 采买的货 · Star 星 · Case 案 · Amount 金额 · Foreign 对象可以是别国的人 · Officials 全体官员 · Plan 营建项目 · Officer 被换下的官 · OtherCiv 对方那一国 */
	XWCORE_API const TArray<FName>& GetFieldIds();

	/** 承办人要不要挑：结算是差事，或派人出门的（不是一个人的事） */
	XWCORE_API bool NeedsActor(const FEdictDef& Def);

	/** 对象候选（人：本国站得住的成年人、有官的在前，`Foreign` 加上见过的别国的人；城：本国的在前；国：别的文明） */
	XWCORE_API void ListTargets(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictChoice>& Out);
	/** 对象候选里逐个试一遍（同 FindLegalDraft 试栏与承办人），这一位下不成的把原因写进 Blocked（谕令单灰着写原因）；整道卡在与对象无关的关上时不标 */
	XWCORE_API void MarkBlockedTargets(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictChoice>& Targets);
	/** 一栏的候选：照草稿里已经挑的对象（官职看对象能不能任、另一个人排除对象本人……） */
	XWCORE_API void ListFieldChoices(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, FName Field, const FXWCommand& Draft, TArray<FEdictChoice>& Out);
	/** 挑了对象、挑了一栏：写进草稿 */
	XWCORE_API void ApplyTarget(const FEdictDef& Def, const FEdictChoice& Choice, FXWCommand& Draft);
	XWCORE_API void ApplyField(const FEdictDef& Def, FName Field, const FEdictChoice& Choice, FXWCommand& Draft);
	/** 这一栏填了没有；这个选项是不是草稿里挑的那个 */
	XWCORE_API bool IsFieldSet(const FEdictDef& Def, FName Field, const FXWCommand& Draft);
	XWCORE_API bool IsPicked(const FEdictDef& Def, FName Field, const FEdictChoice& Choice, const FXWCommand& Draft);
	/** 照草稿拼要下的指令：包旧指令的下原指令（栏写进 Id 的照留），新敕令走 IssueEdict；全体官员一栏没挑就填上 */
	XWCORE_API FXWCommand MakeCommand(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Draft);

	/**
	 * 现在有没有能下的：挨个对象试几样栏与承办人，有一组过得了检查就返回 true（OutDraft 是那一组）；
	 * 都不过返回 false，OutWhy 是第一个对象被拦的原因。开拓类（候选清单）与神战、远征问登记的清单检查（没登记的只在单元里，算有）。
	 */
	/** 世上有没有这道敕令能下的那类对象（宠臣、恋人、盟友、囚犯、故人……）；没有 = 永远下不了，谕令单藏起来不列（12-08 用户定，照文明 6）。不看机构、冷却、次数、钱：那些是灰着写原因的。不在名单里的敕令一律 true；神战、献祭要读外神与神谕，由谕令单界面层自己判 */
	XWCORE_API bool HasObject(const FXWWorld& World, FCivilizationHandle Civ, FName EdictId);
	XWCORE_API bool FindLegalDraft(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, FXWCommand* OutDraft, FString* OutWhy);
	/** 指令层登记它的检查（敕令不回头调指令层）：FindLegalDraft 用它试 */
	using FCommandChecker = FCommandResult (*)(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API void SetCommandChecker(FCommandChecker Checker);
	/** 自带清单的敕令（开拓类、神战、远征）现在下不下得成：指令层登记（敕令不回头调规则层）；OutWhy 是一条候选都没有的原因 */
	using FListChecker = bool (*)(const FXWWorld& World, FCivilizationHandle Civ, FName EdictId, FString* OutWhy);
	XWCORE_API void SetListChecker(FListChecker Checker);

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
		/** 这一道对对象的效果写出数（罚薪扣多少、恨意加多少）；没有写的为空 */
		FString Effect;
	};
	XWCORE_API FEdictEstimate Estimate(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Command);

	/**
	 * 差遣外派：派人出城做外派工作的敕令（出征、建城、闯神迹、救人、探查、传教）。
	 * 外派工作在规则兜底那一层，敕令只管关卡（听令）：检查与执行交给那边登记的派人。
	 * 命令：Actor 领头的人、People 同去的人、Tiles 每人的目标格（按 Actor、People 的顺序）、TargetCity、Ids[0] 工作的 Id、City 从哪座城派
	 */
	struct FEdictDispatch
	{
		bool (*Check)(const FXWWorld& World, const FXWCommand& Command, FCommandResult& OutFail) = nullptr;
		bool (*Run)(FXWWorld& World, const FXWCommand& Command) = nullptr;
		/** 草稿没带格（祈愿的提议存不下各人的格）：照派人树当场挑一队填上（领头、同去的、各人的格、出发城）；挑不出返回 false */
		bool (*Fill)(const FXWWorld& World, FXWCommand& Command) = nullptr;
	};
	XWCORE_API void SetDispatch(FName EdictId, const FEdictDispatch& Dispatch);
	/** 这道敕令执行完以后再叫（召见开对话）；敕令不回头调登记方 */
	XWCORE_API void SetAfterExecute(FName EdictId, void (*Fn)(FXWWorld& World, const FXWCommand& Command));

	/** `IssueEdict` 的检查与执行（指令层调） */
	XWCORE_API FCommandResult Check(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API FCommandResult Execute(FXWWorld& World, const FXWCommand& Command);

	/** 年号：现在叫什么、第几年（N 从 1 起） */
	XWCORE_API FString GetReignText(const FXWWorld& World, FCivilizationHandle Civ);

	/** 谋划 */
	XWCORE_API int32 GetSchemeLimit(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API int32 CountActiveSchemes(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API FCommandResult CheckOpenScheme(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API int32 OpenScheme(FXWWorld& World, const FXWCommand& Command);
	XWCORE_API bool CloseScheme(FXWWorld& World, FCivilizationHandle Civ, int32 Id);

	/** 回合结束：许诺到期、谋划判定、年号（王换人自动改元） */
	XWCORE_API void TickTurn(FXWWorld& World);
}
