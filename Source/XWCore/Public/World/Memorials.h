// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"
#include "Core/XWArchive.h"
#include "World/Authority.h"
#include "World/Commands.h"

class FXWWorld;

/**
 * 奏章（第一版落地 L3c，卡 `DevDocs/2-Systems/COURT/玩家事件.md`）：犹格文明里的人递给王的文书。
 *
 * - 一本奏章 = 一份文书（`XWDocs`，种类 `Memorial`）+ 一条奏章记录（形态、事由、上奏的人、在谁手里、急不急、期限、附带的提议、状态）
 * - 事由表 `MemorialCauses.csv`：哪种事由什么形态、急不急、期限、坏消息有多坏、读批花哪类精力、代批归哪一组；听世界事件与年头当场生成
 * - 层层上递：三级职位 → 他侍奉的二级 → 王；城里的人 → 城主 → 王；中间一层照递 / 压下 / 改写（「一切如常」）；王特许的「耳目」走密折直达
 * - 上奏的人自己瞒：瞒意 = 坏处 + 恨 − 恩 + 5 × 见王赏好话（最多 4）− 20 × 王握他把柄；≥ 30 就瞒（说出口的值往好里改一半）
 * - 朱批：准（附带的提议照办）/ 驳 / 改 / 留中 / 阅；读批一本 1 点精力；急奏挡回合
 * - 代批：一组奏章交给一个人按他的心思批（规则兜底那边执行），他借机揽权
 * - 每一国的王都收（第一版落地 L8c5，AI 复用玩家这边的系统）：犹格文明全收；别国只收事由表 `AI` 栏为 Yes 的（要王拍板的，用户定 4 乙），
 *   由规则兜底的王批（`King.Rescript`）；外交来书、学者献策别国的王当场自己定，不走奏章
 */

enum class EMemorialForm : uint8 { Report = 0, Request, Proposal, Impeach, Petition, Memo, Confession, Num };
XWCORE_API const TCHAR* GetMemorialFormId(EMemorialForm Form);
XWCORE_API const TCHAR* GetMemorialFormName(EMemorialForm Form);

enum class EMemorialStatus : uint8 { Pending = 0, Held, Done, Suppressed, Expired, Num };
XWCORE_API const TCHAR* GetMemorialStatusId(EMemorialStatus Status);

/** 朱批：准 / 驳 / 改 / 留中 / 阅（只看不批的表、例行禀报） */
enum class EMemorialVerdict : uint8 { Approve = 0, Reject, Amend, Hold, Read, Num };
XWCORE_API const TCHAR* GetMemorialVerdictId(EMemorialVerdict Verdict);

/** 案的主题是什么（事由表 `Subject`，并卷用；2.0 落地 C1-2） */
enum class ECaseSubject : uint8 { None = 0, Person, City, Civ, Errand, Scheme, Institution, Clique, Num };
XWCORE_API const TCHAR* GetCaseSubjectId(ECaseSubject Subject);

/** 事由表的一行 */
struct FMemorialCauseDef
{
	FName Id;
	EMemorialForm Form = EMemorialForm::Report;
	bool bUrgent = false;
	/** 期限（回合；0 = 没有），到期就过期 */
	int32 Turns = 0;
	/** 坏消息有多坏（0 ~ 60，瞒意用） */
	float Badness = 0.0f;
	/** 代批时归哪一组 */
	FName Group;
	/** 只阅不批（表、例行禀报、谢恩） */
	bool bReadOnly = false;
	/** 别国的王也收（L8c5，用户定 4 乙：只递要王拍板的） */
	bool bAI = false;
	/** 进哪类案（`CaseKinds.csv`；`FromErrand` = 随差事归回原案）、诉求（`CaseAsks.csv`）、主题（2.0 落地 C1-2） */
	FName CaseKind;
	TArray<FName> Asks;
	ECaseSubject Subject = ECaseSubject::None;
	/** 突发：两次临世之间就能处理（用户 11-08 定 12 种） */
	bool bSudden = false;
};

/** 附带的提议：准了就下的那道令（指令的几栏；下的人是主角，由指令层补上） */
struct FMemorialProposal
{
	ECommandVerb Verb = ECommandVerb::Num;
	FName Id;
	FPersonHandle Target;
	FPersonHandle Actor;
	TArray<FPersonHandle> People;
	FCivilizationHandle TargetCiv;
	/** 对象城（请示少交的减免，第一版落地 L4-2） */
	FCityHandle TargetCity;
	bool bFlag = false;
	float Amount = 0.0f;
	int32 Slot = INDEX_NONE;
	/** 几个 Id（请战的战争目标，内容审核第 2 批） */
	TArray<FName> Ids;

	bool IsSet() const { return Verb != ECommandVerb::Num; }

	friend FArchive& operator<<(FArchive& Ar, FMemorialProposal& P)
	{
		uint8 Verb = (uint8)P.Verb;
		Ar << Verb << P.Id << P.Target << P.Actor << P.People << P.TargetCiv << P.TargetCity << P.bFlag << P.Amount << P.Slot;
		Ar << P.Ids;   // 存档 201
		P.Verb = (ECommandVerb)Verb;
		return Ar;
	}
};

/** 一本奏章 */
struct FMemorial
{
	int32 Id = INDEX_NONE;
	FName Cause;
	EMemorialForm Form = EMemorialForm::Report;
	FCivilizationHandle Civ;
	FPersonHandle Author;
	/** 这件事说的是谁（被弹劾的、出事那座城的城主、办差事的人……）：中间层看它牵不牵连自己 */
	FPersonHandle Subject;
	/** 现在在谁手里：王 = 到了；中间层压下了 = 那个人 */
	FPersonHandle Holder;
	/** 递到王手里的那一份文书（被改写了就是改写后的那份） */
	int32 Document = INDEX_NONE;
	/** 原件（作者写的那份） */
	int32 Original = INDEX_NONE;
	bool bUrgent = false;
	/** 密折：耳目直达 */
	bool bSecret = false;
	int32 Turn = 0;
	int32 Deadline = 0;
	/** 附带的提议（准 = 照办）与驳了要下的（外交来书：拒绝交易 / 议和）；没设 = 没有 */
	FMemorialProposal Proposal;
	FMemorialProposal OnReject;
	EMemorialStatus Status = EMemorialStatus::Pending;
	/** 留中从哪回合起（留满 4 回合上奏的人失望） */
	int32 HeldSince = INDEX_NONE;
	/** 王读过心声 */
	bool bInnerRead = false;
	/** 谁批的（王或代批的人）、批了什么 */
	FPersonHandle DecidedBy;
	EMemorialVerdict Verdict = EMemorialVerdict::Num;
	int32 DecidedTurn = INDEX_NONE;
	/** 谋划的献策（2026-11-01 用户定）：为哪一桩谋划献的（谋划 Id）；献的那一组敕令，每道一条完整的指令（`XWCommand::ToJson`），准了逐道照常下 */
	int32 Scheme = INDEX_NONE;
	TArray<FString> Bundle;
	/** 归进了哪卷案（线号；没进案为 INDEX_NONE，2.0 落地 C1-2） */
	int32 Case = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FMemorial& M)
	{
		uint8 Form = (uint8)M.Form, Status = (uint8)M.Status, Verdict = (uint8)M.Verdict;
		Ar << M.Id << M.Cause << Form << M.Civ << M.Author << M.Subject << M.Holder << M.Document << M.Original;
		Ar << M.bUrgent << M.bSecret << M.Turn << M.Deadline << M.Proposal << M.OnReject;   // 学者献策的星 2.0 落地 B6-14 删
		Ar << Status << M.HeldSince << M.bInnerRead << M.DecidedBy << Verdict << M.DecidedTurn;
		Ar << M.Scheme << M.Bundle;   // 存档 175（谋划的献策）
		Ar << M.Case;   // 存档 195（2.0 落地 C1-2）
		M.Form = (EMemorialForm)Form;
		M.Status = (EMemorialStatus)Status;
		M.Verdict = (EMemorialVerdict)Verdict;
		return Ar;
	}
};

/** 一座城去年年头的样子（年终奏报比它） */
struct FCityYearSnapshot
{
	int32 Population = 0;
	uint8 Morale = 0;
	FPersonHandle Governor;
	/** 主信不是本国的神的人占几成（百分数，外神教门滋事比它；内容审核第 2 批） */
	uint8 CultPct = 0;

	friend FArchive& operator<<(FArchive& Ar, FCityYearSnapshot& S)
	{
		Ar << S.Population << S.Morale << S.Governor;
		Ar << S.CultPct;   // 存档 201
		return Ar;
	}
};

/** 全部奏章（进存档） */
struct FWorldMemorials
{
	TArray<FMemorial> List;
	int32 NextId = 0;
	/** 代批：哪一组交给谁 */
	TMap<FName, FPersonHandle> Delegates;
	/** 年终奏报比的去年 */
	TMap<FCityHandle, FCityYearSnapshot> LastYear;
	/** 已经递过的外交来书（别重复递）：「交易 / 议和 + 对方」 */
	TSet<FString> Letters;
	/** 代批揽权：今年上奏的人对代批的人尊敬已经涨了几次（同一人一年最多 3 次，年头清） */
	TMap<FPersonHandle, int32> SwayThisYear;
	/** 来使求见：各国去年对本国的态度（内容审核第 2 批，比它变了多少） */
	TMap<FCivilizationHandle, float> EnvoyOpinion;

	friend FArchive& operator<<(FArchive& Ar, FWorldMemorials& W)
	{
		Ar << W.List << W.NextId;
		XWArchive::SerializeSorted(Ar, W.Delegates);
		XWArchive::SerializeSorted(Ar, W.LastYear);
		XWArchive::SerializeSorted(Ar, W.Letters);
		XWArchive::SerializeSorted(Ar, W.SwayThisYear);
		XWArchive::SerializeSorted(Ar, W.EnvoyOpinion);   // 存档 201
		return Ar;
	}
};

/** 参数（`Params.csv` 的 Memorials 段） */
struct FMemorialParams
{
	/** 瞒：线、见王赏好话每次、最多算几次、王握把柄 */
	float ConcealLine = 30.0f;
	float FlatteryStep = 5.0f;
	int32 FlatteryMax = 4;
	float ConcealLeverage = 20.0f;
	/** 瞒的时候说出口的值往好里改的比例 */
	float ConcealShare = 0.5f;
	/** 见王赏好话：表递上来后几回合内赏了递表的人算 */
	int32 FlatteryTurns = 4;
	/** 朱批：准了上奏的人感恩 +；驳得没理好感 −、尊敬 −；改了好感 −；阅了好感 + */
	float ApproveGratitude = 3.0f;
	float RejectAffection = 5.0f;
	float RejectRespect = 2.0f;
	float AmendAffection = 2.0f;
	float ReadAffection = 1.0f;
	/** 留中：留满几回合上奏的人好感 −，之后每年再 − */
	int32 HoldTurns = 4;
	float HoldAffection = 3.0f;
	/** 耳目（密折）：同时最多几个；每多一位，他上级知道的几率 +%，知道了上级对他怨恨 + */
	int32 EyesMax = 3;
	float EyesLeakPct = 10.0f;
	float EyesLeakResentment = 5.0f;
	/** 代批揽权：上奏的人对代批的人尊敬 +（同一人一年最多几次） */
	float SwayRespect = 1.0f;
	int32 SwayPerYear = 3;
	/** 年终奏报：变化不到这个比例的不写 */
	float YearChangeShare = 0.1f;
	/** 弹劾：对同僚怨恨或仇恨到这么多 */
	float ImpeachGrudge = 40.0f;
	/** 个人目标「复仇」对着他（L8c6-7）：弹劾线降这么多 */
	float GoalRevengeImpeach = 20.0f;
	/** 请安：心里的王「恩」低于这个的官员年头递表 */
	float GreetingGraceBelow = 30.0f;
	/** 他心里的王（意愿，同过审）= 恩 + 这个 × 威 − 恨 + WillLegitimacyWeight × (名分 − WillLegitimacyMid)（第一版落地 L9c-E1 从代码挪来） */
	float WillDreadWeight = 0.5f;
	/** 他心里的王：名分的权（第一版落地 L9c-E1 从代码挪来） */
	float WillLegitimacyWeight = 0.3f;
	/** 他心里的王：名分以这个为中（第一版落地 L9c-E1 从代码挪来） */
	float WillLegitimacyMid = 50.0f;
	/** 代批：近臣对上奏的人喜爱到这么多（或恋人、配偶、结义）算亲近（第一版落地 L9c-E1 从代码挪来） */
	float DelegateCloseAffection = 40.0f;
	/** 案：同国、同案类、同主题在几次临世之内并一卷（2.0 落地 C1-2） */
	int32 CaseMergeCourts = 1;
	/** 案：临世结束没理的求情，递的人感恩 −；没理的要钱要人、邀功，递的人恨 +（2.0 落地 C1-5） */
	float CaseIgnoreGraceDown = 5.0f;
	float CaseIgnoreResent = 5.0f;
	/** 令拟案与量刑（内容审核第 2 批）：一组至多几道；拟的人在乎对象的线、恨对象的线；在乎的人赏的权 ×、罚的权 ÷（恨的反过来） */
	int32 DraftMax = 2;
	float DraftCareLine = 50.0f;
	float DraftHateLine = 50.0f;
	float DraftFriendScale = 1.5f;
	float DraftFoeScale = 0.5f;
	/** 量刑：瞒的比例（|真 − 说| ÷ 真）低于前一条罚俸、低于后一条降职、再高下狱 */
	float SentenceDockRatio = 0.2f;
	float SentenceDemoteRatio = 0.5f;
	/** 第二批新事由的线（内容审核第 2 批；都是占位） */
	float PromoteRivalLine = 40.0f;
	float InnocenceLine = 50.0f;
	float WarPleaGrievance = 60.0f;
	float WarPleaHate = 40.0f;
	float TreasuryLowYears = 1.0f;
	float EnvoyShift = 20.0f;
	float EnvoySnub = 5.0f;
	int32 HeirPleaAge = 60;
	float CultShare = 0.3f;
	int32 SwayLine = 10;
	float UnrestReliefPerPop = 2.0f;
	float AdmirerLine = 60.0f;
	int32 AdmirerYears = 5;
	float MarriageSnub = 5.0f;
	/** 戏码（内容审核第 2 批）：袭爵之争的四维差、欠俸成怨的恨、尾大不掉的城主（人口排前几、恩低于线）、在场的人立场加减 */
	float HeirGapLine = 20.0f;
	float ArrearsGrudgeLine = 30.0f;
	int32 SitBigTop = 3;
	float SitBigGraceLine = 0.0f;
	float DramaLean = 20.0f;
};

namespace XWMemorials
{
	XWCORE_API const FMemorialCauseDef* FindCause(FName Id);

	/** 王的奏章匣：递到王手里、还没批的（待批、留中），按递上的先后 */
	XWCORE_API void GetPending(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FMemorial*>& Out);
	XWCORE_API const FMemorial* Find(const FXWWorld& World, int32 Id);
	/** 有没有挡回合的（急奏待批、没留中） */
	XWCORE_API int32 CountBlocking(const FXWWorld& World, FCivilizationHandle Civ);

	/** 说出口的话、心声（渲染文书） */
	XWCORE_API FString RenderSaid(const FXWWorld& World, const FMemorial& M);
	XWCORE_API FString RenderInner(const FXWWorld& World, const FMemorial& M);
	/** 这本说的是不是实话（有一条事实不是「真」就不是） */
	XWCORE_API bool IsTruthful(const FXWWorld& World, const FMemorial& M);

	/** 朱批的检查与执行（指令层调；准的提议由指令层另下，提议过不过得了检查也由指令层判好传进来） */
	XWCORE_API bool CanRescript(const FXWWorld& World, FCivilizationHandle Civ, int32 Id, EMemorialVerdict Verdict, FString* OutWhy = nullptr);
	/** 准（或驳）了要下的那道令（没有返回 false）：下的人是那一国的王（犹格文明是主角、来源玩家；别国来源规则兜底，L8c5）、`bRescripted`（精力只算批这一本的） */
	XWCORE_API bool GetProposal(const FXWWorld& World, int32 Id, EMemorialVerdict Verdict, FXWCommand& Out);
	/** bProposalWorks：附带的提议过得了检查（驳得没理才失恩） */
	XWCORE_API void Rescript(FXWWorld& World, int32 Id, EMemorialVerdict Verdict, FPersonHandle By, bool bProposalWorks);
	/** 读心声（L3c 不花精力，L5f 再定）：读到不实的发「看穿」 */
	XWCORE_API bool ReadInner(FXWWorld& World, int32 Id);

	/** 代批：一组交给一个人（空 = 收回）；能交的人 */
	XWCORE_API bool CanDelegate(const FXWWorld& World, FCivilizationHandle Civ, FName Group, FPersonHandle Person, FString* OutWhy = nullptr);
	XWCORE_API void SetDelegate(FXWWorld& World, FName Group, FPersonHandle Person);
	/** 代批的人会怎么批这一本（规则兜底执行；bProposalWorks 同上）：Hold = 压下 */
	XWCORE_API EMemorialVerdict DecideDelegated(const FXWWorld& World, const FMemorial& M, FPersonHandle Delegate, bool bProposalWorks);
	/** 这一本归哪个代批的人管（没有返回空） */
	XWCORE_API FPersonHandle GetDelegateFor(const FXWWorld& World, const FMemorial& M);

	/** 谋划的献策（2026-11-01 用户定）：一位臣子为这桩谋划递一本献策，带一组敕令（Edicts 每道照常下：花精力、过审、听令）；递成了返回奏章 Id */
	XWCORE_API int32 SubmitSchemeAdvice(FXWWorld& World, int32 Scheme, FPersonHandle Author, const TArray<FXWCommand>& Edicts);
	/** 这桩谋划还有一本献策没批完 */
	XWCORE_API bool HasOpenAdvice(const FXWWorld& World, int32 Scheme);
	/** 献策准了要下的那一组敕令（以王的名义；不是献策的返回 false） */
	XWCORE_API bool GetBundle(const FXWWorld& World, int32 Id, TArray<FXWCommand>& Out);
	/** 令拟案拟回来的一组（内容审核第 2 批）：拟的人递一本，事由 `DraftOrder`，直接进这一卷；准了逐道下、只占一道，不能改 */
	XWCORE_API int32 SubmitCaseDraft(FXWWorld& World, int32 Thread, FPersonHandle Author, const TArray<FXWCommand>& Edicts);
	/** 改（内容审核第 2 批）：王照这本的提议改了下成了，这本记「改了」（上奏的人好感照旧朱批的改减），这卷批完就结案 */
	XWCORE_API void NoteAmended(FXWWorld& World, int32 Id, FPersonHandle By);

	/** 案按默认走向结了：还没批的奏章就此作罢（不另算失望，失望在案的默认走向里算；2.0 落地 C1-5） */
	XWCORE_API void Lapse(FXWWorld& World, int32 Id);

	/** 回合结束：外交来书、留中失望、过期、学者献策 */
	XWCORE_API void TickTurn(FXWWorld& World);
	/** 年头：年终奏报、请安、弹劾、请愿、情爱 */
	XWCORE_API void TickYear(FXWWorld& World);
}
