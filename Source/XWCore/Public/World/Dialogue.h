// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 群聊工作台（方案 Plans/方案草稿/虚无之前2.0-群聊工作台.md）
 * ============================================================================
 *
 * 只做规则和数据：谁说话、说什么立场、王的动作、群文件与出示、收尾。界面是 C3 群聊窗（`SXWTalkWindow`）；开发命令 `XW.Talk` 也能看和操作。
 * 大模型只写台词：规则定谁说、立场档；没接大模型时一律模板句。
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 场 | 种类（`TalkKinds.csv`）：议事会 · 密室小议 · 召见 · 小空间（两次临世之间）；一场一条文书线（文书的 Thread = 场的 Id）；议题是一卷案（线号，可空） |
 * | 怎么开 | 召见：敕令「召见」（次数照敕令）；临世之间下的召见开小空间（在宫里：每年至多 `SummonsPerYear` 位、一起召见的同在一场、只能见和突发案有关的人）；主角现身在外时，`Open` 小空间能把那一片里的人拉进来，不占名额；议事会、密室小议：临世里到了那一段，指令「群聊」的「开场」；议事会按议题拉人（负责人、主题里的人、递奏章的人、同一机构的官，再按品补），至多 `Seats` 人 |
 * | 立场 | 有议题、有负责人：他对负责人的 好感 + 信任 + 感恩 − 恨 − 厌恶 − 较劲，同一朋党加、对立朋党减，过 `StanceLine` 附和、不到 −`StanceLine` 反对，别的观望；负责人自己附和。没有议题：看他对王的 恩 − 恨 |
 * | 谁接着说 | 王每做一个动作，排至多 `FollowUps` 人：被点名 → 被引用 → 对立方（和上一个说话的人立场相反的）→ 爱出头的（外向 + 胆量最高、最近没说过的）；被禁言的不说 |
 * | 冷场 | 一个议题臣子说满 `TopicLines` 句：「众臣屏息，等王示下」，之后只有被点名、被引用的人开口 |
 * | 王的脸色 | `TalkFaces.csv`：赞赏、点头、皱眉、阴沉、冷笑。对一句话摆：风向往这句的立场（赞赏、点头）或反着（皱眉以下）吹，爱看风向的人（顺从 − 胆量 ≥ `FollowLine`）跟着改立场，硬骨头不动；这句的人自己照表里的反应（接着说 · 留余地 · 改口请罪） |
 * | 喜怒不形于色 | 开了以后脸色不显示也不起作用；爱看风向的人一律观望、说话含糊 |
 * | 禁言 · 逐出 · 传人上殿 · 公告 | 禁言的人这一场不再说；逐出的离场；传人上殿加进来（满了不行）；公告是王定的调子（存原话） |
 * | 群文件 | 开场时放进这卷案的奏章与呈册那一段；王看过的别的文书可以加；选一句存成「某人亲口说过」（查实）。可信程度：未查证 · 查实 · 查假 |
 * | 说法 | 臣子谈议题时，这句话带上奏章里的事实：递的人照奏章原样说；附和的照奏章说出口的数；反对的说真数；观望的不带 |
 * | 出示 | 引用他一句 + 出示一份群文件，规则判（`Judge`）：两边的事实对不上同一项 → 文件是假的且在场有知情、胆大（胆量 ≥ `ExposeLine`）的人 → 王被反打脸、文件改查假；文件是他自己说过的 → 铁证；文件是密报（`SecretKind`）→ 打脸成立、来源曝光；否则 → 矛盾成立、文件改查实。对得上或没有同一项 → 无关、全场沉默。矛盾成立时他按性格请罪、改口、狡辩或反咬 |
 * | 给方案 | 问大家怎么办时规则先排好提办法的句子（上一行）；开着大模型时每一句交模型以那个人的身份从候选（`GetProposalCandidates`）里挑一种、写理由和心声，回来下「群聊」的 `Repropose`（来源大模型，进指令日志）。只改玩家看到的提议，定不定仍由玩家「定下来」；模型失败照规则那一句 |
 * | 收尾 | 问大家怎么办：负责人提呈册的建议，反对的人里品最高的提另一种；定下来：照一种处理这卷案（指令层走「处理案」），能不能定看种类（`TalkKinds.csv` 的 `Decide`）；下一场：不定就关，这卷留着 |
 * | 写回（量是占位） | `TalkWritebacks.csv`：一行一种事，主体对另一方（多半是王）写 Self、在场别人对主体写 Peers、记一笔计数 Counter。脸色（一人一议题一次）；议事会这种全场听得到的场，阴沉、冷笑算当众斥责、赞赏算当众夸（`TalkFaces.csv` 的 `Public`）；被打脸、铁证、反打脸、密报曝光；反驳、附和（一对人一议题一次）；采纳了谁的办法；下一场搁置时上奏的人失望 |
 * | 人格偏移 | 这一步只记事件：关系网络计数 `TalkRebuked`（当众受辱、被打脸）、`TalkPraised`、`TalkAdopted`（主体 → 王）、`TalkRebutted`（主体 → 驳他的人）；偏移本身放进数值统一调 |
 * | 改旨 | 召见、小空间里 `Amend`：召回在场一个人手上的敕令差事（照敕令「召回」办，本来就不占次数） |
 * | 一问一答 | 指令「说」：对一个在场的人挑意图（`DialogueIntents.csv`），他照规则那一档回答并写进关系网络；开着大模型等「回答」；答完再排人接着说 |
 * | 结束 | 回合结束全部关掉；还在等回答的照规则那一档 |
 * ============================================================================
 */

struct FDialogueParams
{
	/** 恩 − 恨 + 倾向 × TendencyWeight 到这么多是好的一档、不到 BadLine 是坏的一档 */
	float GoodLine = 20.0f;
	/** 利用痴情：他暗恋的人在场，对王的厌恶 + */
	float ExploitCrushDislike = 5.0f;
	float BadLine = -20.0f;
	float TendencyWeight = 0.4f;
	/** 关了的对话留最近几场 */
	int32 KeepClosed = 20;
	/** 王一个动作之后至多几人接着说（方案「1 ~ 3 人」） */
	int32 FollowUps = 3;
	/** 一个议题臣子说满几句就冷场 */
	int32 TopicLines = 12;
	/** 立场：对负责人的账过这么多附和、不到负值反对 */
	float StanceLine = 15.0f;
	/** 同一朋党加、对立朋党减 */
	float FactionLean = 20.0f;
	/** 爱看风向：顺从 − 胆量 到这么多 */
	float FollowLine = 10.0f;
	/** 出示假文件时，知情的人胆量到这么多才敢当场拆穿 */
	float ExposeLine = 50.0f;
	/** 矛盾成立后怎么回应：胆量到这么多狡辩（恨王多于恩就反咬），顺从到这么多请罪，都不是就改口 */
	float QuibbleLine = 60.0f;
	float PleadLine = 55.0f;
	/** 密报的文书种类（出示它：打脸成立、来源曝光；密卫第 11 阶以后才有这种文书） */
	FName SecretKind = TEXT("SecretReport");
};

/** 立场（对负责人的建议；没有议题时对王） */
enum class ETalkStance : uint8 { Oppose = 0, Watch, Support, Num };
/** 群文件的可信程度（王知道的） */
enum class ETalkTrust : uint8 { Unverified = 0, Verified, False, Num };
/** 出示的判定 */
enum class ETalkVerdict : uint8 { Irrelevant = 0, Contradiction, OwnWords, Leak, Backfire, Num };

XWCORE_API const TCHAR* GetTalkStanceId(ETalkStance Stance);
XWCORE_API const TCHAR* GetTalkTrustId(ETalkTrust Trust);
XWCORE_API const TCHAR* GetTalkVerdictId(ETalkVerdict Verdict);

struct FDialogueLine
{
	FPersonHandle Speaker;
	int32 Document = INDEX_NONE;
	/** 引用的是这一场第几句；没有为 INDEX_NONE */
	int32 Quote = INDEX_NONE;
	/** 说这句时的立场 */
	ETalkStance Stance = ETalkStance::Watch;
	/** 这句是什么（`Say` 表态、`Rebut` 反驳、`Agree` 附和、`Answer` 回答、`King` 王说的、`Face.*` 对脸色的反应、`Show.*` 出示的结果、`Propose` 提办法、`Hush` 冷场、`Notice` 公告……） */
	FName Act;
	/** 王对这句摆的脸色（`TalkFaces.csv`；空 = 没有） */
	FName Face;
	/** 提的办法（`CaseActions.csv`；只有 `Propose`） */
	FName Proposal;

	friend FArchive& operator<<(FArchive& Ar, FDialogueLine& L)
	{
		uint8 Stance = static_cast<uint8>(L.Stance);
		Ar << L.Speaker << L.Document << L.Quote << Stance << L.Act << L.Face << L.Proposal;
		L.Stance = static_cast<ETalkStance>(Stance);
		return Ar;
	}
};

/** 一份群文件 */
struct FTalkFile
{
	int32 Document = INDEX_NONE;
	ETalkTrust Trust = ETalkTrust::Unverified;

	friend FArchive& operator<<(FArchive& Ar, FTalkFile& F)
	{
		uint8 Trust = static_cast<uint8>(F.Trust);
		Ar << F.Document << Trust;
		F.Trust = static_cast<ETalkTrust>(Trust);
		return Ar;
	}
};

/** 这一场已经写回过的事（脸色一人一次、反驳与附和一对人一次） */
struct FTalkMark
{
	FName Event;
	FPersonHandle A;
	FPersonHandle B;

	friend FArchive& operator<<(FArchive& Ar, FTalkMark& M) { Ar << M.Event << M.A << M.B; return Ar; }
	bool operator==(const FTalkMark& O) const { return Event == O.Event && A == O.A && B == O.B; }
};

/** 一个人在这一场的立场 */
struct FTalkSeat
{
	FPersonHandle Person;
	ETalkStance Stance = ETalkStance::Watch;
	bool bMuted = false;

	friend FArchive& operator<<(FArchive& Ar, FTalkSeat& S)
	{
		uint8 Stance = static_cast<uint8>(S.Stance);
		Ar << S.Person << Stance << S.bMuted;
		S.Stance = static_cast<ETalkStance>(Stance);
		return Ar;
	}
};

struct FDialogue
{
	int32 Id = INDEX_NONE;
	/** 场的种类（`TalkKinds.csv`） */
	FName Kind;
	/** 议题：一卷案的线号；没有为 INDEX_NONE */
	int32 Case = INDEX_NONE;
	FPersonHandle Host;
	/** 在场的人（不含王）和各自的立场 */
	TArray<FTalkSeat> Seats;
	TArray<FDialogueLine> Lines;
	TArray<FTalkFile> Files;
	TArray<FTalkMark> Marks;
	int32 Turn = 0;
	/** 这个议题臣子说了几句（冷场看它） */
	int32 TopicLines = 0;
	bool bOpen = true;
	/** 喜怒不形于色 */
	bool bPokerFace = false;
	/** 王定的调子（原话） */
	FString Notice;
	/** 在等谁回答（玩家说了、开着大模型）；空 = 没在等 */
	FPersonHandle Waiting;
	FName WaitingIntent;
	/** 规则算的那一档（0 坏 · 1 中 · 2 好） */
	int32 RuleTier = 1;

	XWCORE_API const FTalkSeat* FindSeat(FPersonHandle Person) const;
	bool IsHere(FPersonHandle Person) const { return FindSeat(Person) != nullptr; }

	friend FArchive& operator<<(FArchive& Ar, FDialogue& D)
	{
		Ar << D.Id << D.Kind << D.Case << D.Host << D.Seats << D.Lines << D.Files << D.Marks << D.Turn << D.TopicLines;
		Ar << D.bOpen << D.bPokerFace << D.Notice << D.Waiting << D.WaitingIntent << D.RuleTier;
		return Ar;
	}
};

struct FWorldDialogues
{
	TArray<FDialogue> List;
	int32 NextId = 1;
};

/** 一种场（`TalkKinds.csv`） */
struct FTalkKindDef
{
	FName Id;
	/** 至多几人在场（不含王） */
	int32 Seats = 3;
	/** 全场都听得到（议事会）；否则只有在场的 */
	bool bPublic = false;
	/** 能不能定：空 = 不能；Yes = 能；别的是机构 Id（立了才能） */
	FName Decide;
	/** 只能在临世的哪一段开（空 = 不限） */
	FName Segment;
};

/** 一种脸色（`TalkFaces.csv`） */
struct FTalkFaceDef
{
	FName Id;
	/** 风向：1 往这句的立场吹、-1 反着吹、0 不动 */
	int32 Wind = 0;
	/** 这句的人自己：Keep 接着说 · Hedge 留余地（改观望）· Recant 改口请罪（改观望） */
	FName Self;
	/** 全场听得到的场里还算哪种当众的事（`TalkWritebacks.csv` 的 Rebuke / Praise；空 = 不算） */
	FName Public;
};

/** 一种写回（`TalkWritebacks.csv`）：主体 → 另一方（Self）、在场别人 → 主体（Peers）、记一笔计数 */
struct FTalkWritebackDef
{
	FName Id;
	TArray<TPair<FName, float>> Self;
	TArray<TPair<FName, float>> Peers;
	FName Counter;
};

enum class ETendency : uint8;

namespace XWDialogue
{
	/** 倾向怎么读：规则兜底（L5）登记它的八维倾向，对话（L3）不往上层调（C1-07）；没登记时一律 50 */
	using FTendencyReader = float (*)(const FXWWorld& World, FPersonHandle Person, ETendency Tendency);
	XWCORE_API void SetTendencyReader(FTendencyReader Reader);

	XWCORE_API const FTalkKindDef* FindKind(FName Id);
	XWCORE_API const FTalkFaceDef* FindFace(FName Id);
	XWCORE_API const FTalkWritebackDef* FindWriteback(FName Id);

	XWCORE_API const FDialogue* Find(const FXWWorld& World, int32 Id);
	/** 主角现在开着的对话（最新的一场）；没有返回空 */
	XWCORE_API const FDialogue* FindOpenOf(const FXWWorld& World, FPersonHandle Host);
	/** 规则算的那一档（0 坏 · 1 中 · 2 好）：他对王的恩 − 恨 + 意图看的倾向 */
	XWCORE_API int32 GetRuleTier(const FXWWorld& World, FPersonHandle Guest, FPersonHandle Host, FName Intent);
	XWCORE_API bool IsIntent(FName Intent);
	/** 他正在暗恋的人（暗恋的里爱慕最深的那一个，`XWRomance::HasCrush`）；没有返回空。意图「利用痴情」只对有的人能用 */
	XWCORE_API FPersonHandle FindCrushOf(const FXWWorld& World, FPersonHandle Guest);

	/** 议事会按议题该拉谁上殿（负责人、主题里的人、递奏章的人、同一机构的官，再按品补；至多 Seats 人） */
	XWCORE_API void GetCouncilMembers(const FXWWorld& World, FCivilizationHandle Civ, int32 CaseThread, int32 Seats, TArray<FPersonHandle>& Out);
	/** 他在这一场的立场（规则现算，开场与有人上殿时定下） */
	XWCORE_API ETalkStance GetStance(const FXWWorld& World, const FDialogue& D, FPersonHandle Person);
	/** 这一场能不能定下来（种类的 Decide）；不能时 OutWhy 是文字表的键 */
	XWCORE_API bool CanDecide(const FXWWorld& World, const FDialogue& D, FName* OutWhy = nullptr);
	/** 出示的判定：他那一句（第几句）对这一份群文件 */
	XWCORE_API ETalkVerdict Judge(const FXWWorld& World, const FDialogue& D, int32 Line, int32 Document, FPersonHandle* OutExposer = nullptr);
	/**
	 * 提办法时他能提哪几种：这场议题那卷案能用的处理方式（`CaseActions.csv` 的表序，`XWCases::CanHandle`），不含一并批准。
	 * 没有议题、他不在场或被禁言时为空。「问大家怎么办」里反对的人提的是其中第一种不同于负责人建议的；`Repropose` 只许挑这里面的
	 */
	XWCORE_API void GetProposalCandidates(const FXWWorld& World, int32 DialogueId, FPersonHandle Who, TArray<FName>& Out);

	/** 指令「说」「回答」的检查与执行（指令层调） */
	XWCORE_API FCommandResult CheckSpeak(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Speak(FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult CheckReply(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Reply(FXWWorld& World, const FXWCommand& C);
	/**
	 * 指令「群聊」（`ECommandVerb::Talk`，Id 是动作）的检查与执行；「定下来」由指令层先处理案再调 `MarkDecided`。
	 * `Repropose`（只许来源大模型）：Slot 场、Quote 第几句（Act 是 `Propose`、说的人还在场没被禁言、还是模板句没改过）、
	 * Ids[0] 改提的办法（要在 `GetProposalCandidates` 里）、Reason「说出口的\n---\n心声」，写进那一句的文书
	 */
	XWCORE_API FCommandResult CheckTalk(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Talk(FXWWorld& World, const FXWCommand& C);
	XWCORE_API void MarkDecided(FXWWorld& World, int32 Dialogue, FName Action);

	/** 回合结束：关掉这回合开的对话，还在等回答的照规则那一档 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
