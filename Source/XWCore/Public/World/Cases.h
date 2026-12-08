// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FMemorial;
struct FDocCase;

/**
 * ============================================================================
 * 案（卡 COURT/呈报，骨架「文书与案」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 一卷案 | 一件事一卷：案类（`CaseKinds.csv` 十四类）、主题、诉求（`CaseAsks.csv` 八种）、负责人；存在文书骨架（`FDocCase`，一卷案是一条线） |
 * | 进案 | 递到王手里的奏章按事由表的 `CaseKind`、`Asks`、`Subject` 归卷；只有知悉一种诉求的不进案（并进年报）；压下的不进；只有犹格之国有案 |
 * | 并卷 | 同国、同案类、同主题、开着的案，开案在最近 `Memorials.CaseMergeCourts` 朝以内的，并成一卷（诉求合起来） |
 * | 负责人 | 案类那一行的 `Owners` 从左往右第一个找得到的人；不能是王，检举的案不能是被告 |
 * | 突发 | 事由表 `Sudden` 为 Yes 的奏章进的案是突发的案 |
 * | 处理 | 指令「处理案」`HandleCase`（`CaseActions.csv`）：准、驳、搁置照这卷里还没批的奏章一本本朱批；交办由负责人照代批的心思一本本定；一并批准照呈册的建议一次办一叠；不理留到临世结束。临世之外只能对突发的案准、驳、交办 |
 * | 默认走向 | 临世结束（`OnCourtClosed`）还开着的案按诉求走：请求定夺由负责人办（同交办）；求情递的人感恩 −；请拨钱粮、邀功递的人恨 +；其余几种（被告灭证、找替罪羊、得出结论）先只记走向；还没批的奏章作罢 |
 * | 呈册 | 临世一开：每卷开着的案重定负责人、负责人给建议去向（奏章带着提议的「准」，有负责人的「交办」，都没有「不理」）；宫务大臣一卷写一段（文书 `CaseBrief`）；牵连他自己、他又不向着王的压下不进册；册的次序：突发在前，再按诉求的急缓、递进来的本数 |
 */

struct FCaseKindDef
{
	FName Id;
	TArray<FName> Owners;
	FName Gate;
	FString DisplayName;
};

struct FCaseActionDef
{
	FName Id;
	/** 立了哪个机构才有（NAME_None = 开局就有） */
	FName Requires;
	/** 两次临世之间也能对突发的案用 */
	bool bBetweenCourts = false;
	/** Edict = 这种处理是下一道敕令（改、令查：界面开谕令单、带案号），不走「处理案」指令 */
	FName Via;
	FString DisplayName;
};

struct FCaseAskDef
{
	FName Id;
	bool bToReport = false;
	FName Default;
	FString DisplayName;
};

namespace XWCases
{
	XWCORE_API const TArray<FCaseKindDef>& GetKinds();
	XWCORE_API const FCaseKindDef* FindKind(FName Id);
	XWCORE_API const TArray<FCaseAskDef>& GetAsks();
	XWCORE_API const FCaseAskDef* FindAsk(FName Id);

	/** 这卷案现在的负责人（案类的 Owners 从左往右；找不到返回空） */
	XWCORE_API FPersonHandle ResolveOwner(const FXWWorld& World, const FDocCase& Case);

	/** 一本递到王手里的奏章归卷（Ref：主题是差事、谋划时的 Id）；不进案返回 INDEX_NONE，否则返回线号并记在奏章上 */
	XWCORE_API int32 File(FXWWorld& World, FMemorial& M, int32 Ref);
	/** 递进指定的一卷（令拟案拟回来的、差事禀报归回原案）；那卷不开着返回 INDEX_NONE */
	XWCORE_API int32 Append(FXWWorld& World, FMemorial& M, int32 Thread);
	/** 这卷里没有待批、留中的奏章了就结案（改了一本之后） */
	XWCORE_API void CloseIfDone(FXWWorld& World, int32 Thread, FName Outcome);
	/** 令拟案：律典庭办事的人当场拟一组敕令，作一本奏章递进这一卷；拟不出来返回 INDEX_NONE */
	XWCORE_API int32 Draft(FXWWorld& World, int32 Thread);
	/** 拟的办法由规则兜底那一层注册（挑敕令要用朝廷 AI 的候选，案在下层，不往上调） */
	using FCaseDrafter = int32 (*)(FXWWorld& World, int32 Thread, FPersonHandle Drafter);
	XWCORE_API void SetDrafter(FCaseDrafter Drafter);
	/** 交办了一卷：代批的人是案类 Owners 里哪个机构办事的人，那个机构的权势 +1（机构揽权读；挑了别人不加） */
	XWCORE_API void NoteDelegated(FXWWorld& World, int32 Thread, FPersonHandle Delegate);
	/** 委派神官的候选：本国有圣职或管城的成年人，不含王与检举的被告；次序 负责人 → 案类 Owners 里找得到的 → 递这卷奏章的人 → 其余按位阶高低、同位阶没在办差事的在前 */
	XWCORE_API void GetDelegates(const FXWWorld& World, const FDocCase& Case, TArray<FPersonHandle>& Out);
	/** 人选之争：卷里还等着批的本子有两本以上提议任同一个官（荐人与别党另荐），列出各本荐的人（本子先后序）；不是就空。准这一卷时王挑一位，其余驳回 */
	XWCORE_API void GetNominees(const FXWWorld& World, const FDocCase& Case, TArray<FPersonHandle>& Out, FName* OutOffice = nullptr);
	/** 戏码：这卷案上的戏码让这个人的立场偏多少（正 = 向着负责人，负 = 反着） */
	XWCORE_API float DramaLean(const FXWWorld& World, const FDocCase& Case, FPersonHandle Person);
	XWCORE_API const TArray<FName>& GetDramas();

	/** 这一国开着的案（按开案先后） */
	XWCORE_API void GetOpen(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FDocCase*>& Out);

	XWCORE_API const TArray<FCaseActionDef>& GetActions();
	XWCORE_API const FCaseActionDef* FindAction(FName Id);

	/** 负责人建议的去向：奏章带着提议的「准」，有负责人的「交办」，都没有「不理」 */
	XWCORE_API FName SuggestFor(const FXWWorld& World, const FDocCase& Case);
	/** 准这卷案时奏章的提议下不下得成：下不成返回原因（空 = 下得成）。规则层登记（`XWCommand` 的朱批检查），没登记就不试 */
	using FProposalChecker = FString (*)(const FXWWorld& World, int32 Thread);
	XWCORE_API void SetProposalChecker(FProposalChecker Checker);
	/** 能不能这样处理这卷案（一并批准不看 Thread）：案开着、是这一国的、没被压下；机构立了；临世之外只能对突发的案用两次临世之间能用的 */
	XWCORE_API bool CanHandle(const FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FName Action, FString* OutWhy = nullptr, FPersonHandle Delegate = FPersonHandle());
	/** 结案（走向记下来；bDefault = 按默认走向结的） */
	XWCORE_API void Close(FXWWorld& World, int32 Thread, FName Outcome, bool bDefault);
	/** 这一国开着、没被压下的突发的案有几卷（处理完才能结束这一年） */
	XWCORE_API int32 CountOpenSudden(const FXWWorld& World, FCivilizationHandle Civ);
	/** 负责人照自己的心思办这一卷（指令层登记：要下提议里的那道令） */
	using FOwnerDecider = void (*)(FXWWorld& World, int32 Thread);
	XWCORE_API void SetOwnerDecider(FOwnerDecider Decider);
	/** 临世结束：还开着的案按诉求走默认走向 */
	XWCORE_API void OnCourtClosed(FXWWorld& World, FCivilizationHandle Civ);

	/** 呈册（临世开时调）：重定负责人、给建议去向、宫务大臣写一段、压下的标出来 */
	XWCORE_API void PrepareBook(FXWWorld& World, FCivilizationHandle Civ);
	/** 案卷册：这一国开着、没被压下的案，按呈册的次序 */
	XWCORE_API void GetBook(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FDocCase*>& Out);
	/** 这卷不处理会怎样（结束临世的确认里写）：取诉求里默认走向最坏的那一个；bBad = 对吾神不好（不算坏的：没事、负责人办、得出结论） */
	struct FIgnoreOutcome { FName Ask; FName Default; bool bBad = false; };
	XWCORE_API FIgnoreOutcome GetIgnoreOutcome(const FDocCase& Case);

	/** 这一卷这样处理会怎样（界面上的「会怎样」，只读、照现有规则推，不改结算）：执行 · 人物 · 当地三句（空 = 这一项没有）；委派时逐本预演 */
	struct FCasePreview
	{
		FString Exec;
		FString People;
		FString Local;
		int32 Approves = 0;
		int32 Rejects = 0;
		int32 Holds = 0;
		/** 会完成手上的神谕牌 */
		bool bOracle = false;
	};
	XWCORE_API FCasePreview Preview(const FXWWorld& World, int32 Thread, FName Action, FPersonHandle Delegate = FPersonHandle());
}
