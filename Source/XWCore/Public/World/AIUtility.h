// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "World/Network.h"

class FXWWorld;

/**
 * ============================================================================
 * 规则兜底的决策框架（第一版落地 L8c3，2026-10-26 用户定；方案 Plans/方案草稿/L8c-规则兜底-完整版.md 第三、十五节）
 * ============================================================================
 *
 *   倾向     每个人从自己的八维分算出 11 项「爱做哪一类事」的读数（`AI/Tendencies.csv`），0 ~ 100；
 *            心境绝望 / 恐惧 / 愤怒到线时劣势功能失控（劣势功能分临时加高）。换成乘数 0.75 ~ 1.25 乘在权上。
 *   考量     一个输入（倾向、八维、关系网络、候选带的数）→ 归一 → 曲线 → 0 ~ 1（`AI/Considerations.csv`；IAUS）。
 *   决策点   一处要做决定的地方；做法一行一种（`AI/Options.csv`）：档、底权、考量、频率、问不问大模型。
 *            候选由各系统用登记方 `FXWAIOptionRegistrar` 给（规则兜底不回头调各系统）。
 *   挑法     双效用（Dill）：去掉权 0 → 只留最高档 → 去掉权低于最好那个 `KeepRatio` 的 → 加权抽签。
 *            随机按（世界种子、回合、人、决策点）开子流：不碰别的流，抽签顺序变了也不连锁。
 *            惯性：候选自己报「正在做的那一项」，它的权 × `InertiaBonus`。
 *   频率     每回合 / 每 N 回合（按人的编号错开；人际类按外向调快慢）/ 每年 / 有事才想。
 *   记录     每次挑完记前 3 名，每人留最近 5 次，进存档（用户定）；`Describe` 给开发命令 `XW.AI.Why` 用。
 *
 * 只是框架：L8c3 不接任何树，长跑结果不变；L8c4 起按游戏设计总纲重做的决策点才用它。
 * ============================================================================
 */

/** 倾向（「爱做哪一类事」；不是人格种类。权重在 `AI/Tendencies.csv`） */
enum class ETendency : uint8
{
	Extraversion = 0,   // 外向：人际的事想得勤、联姻、结盟、宴请
	Boldness,           // 胆量
	Compassion,         // 慈悲
	Greed,              // 贪
	Honor,              // 守信
	Rationality,        // 理智
	Vengeance,          // 记仇
	Curiosity,          // 好奇
	Ambition,           // 野心
	Deference,          // 顺从
	Warmth,             // 念旧情

	Num
};

XWCORE_API const TCHAR* GetTendencyId(ETendency Tendency);

/** 考量用的曲线 */
enum class EAICurve : uint8
{
	Linear = 0,   // 归一后的值
	Inverse,      // 1 − 归一后的值
	Step,         // 归一后 ≥ 参数 = 1，否则 0
	Logistic,     // S 形：1 / (1 + e^(−参数 × (x − 0.5)))，参数默认 10

	Num
};

XWCORE_API const TCHAR* GetAICurveId(EAICurve Curve);

/** 频率 */
enum class EAICadence : uint8
{
	Turn = 0,   // 每回合
	Every,      // 每 N 回合，按人的编号错开
	Year,       // 每年年头
	Event,      // 有事才想（调用方说「有事」才算到期）

	Num
};

XWCORE_API const TCHAR* GetAICadenceId(EAICadence Cadence);

/** 一个候选：某种做法落到某个对象上（由登记方给） */
struct FAICandidate
{
	FName Option;
	/** 对象（人、城、文明、组织……；可以没有） */
	FNetNode Target;
	int32 Tile = INDEX_NONE;
	FName Id;
	/** 底权之外再乘的（系统自己的分；默认 1） */
	float Weight = 1.0f;
	/** 候选自己的档（≥ 0 时顶替做法表里的档） */
	int32 Rank = INDEX_NONE;
	/** 正在做的就是这一项：权 × InertiaBonus（用户定惯性甲：由决策点报，不记新状态） */
	bool bCurrent = false;
	/** 给考量读的数（考量的输入写 `Input.<名字>`） */
	TMap<FName, float> Inputs;
	/** 记录里显示的一句（可以空） */
	FString Label;
	/** 挑中以后要下的令（由生成这个候选的系统填；不下令的决策点可以空） */
	TArray<FXWCommand> Commands;
};

/** 打完分的候选 */
struct FAIScored
{
	FAICandidate Candidate;
	int32 Rank = 0;
	float Weight = 0.0f;
	/** 每条考量的分（记录与 `XW.AI.Why` 用） */
	TArray<TPair<FName, float>> Parts;
};

/** 一次挑的记录（进存档） */
struct FAIRecordEntry
{
	FName Option;
	FNetNode Target;
	FName Id;
	int32 Rank = 0;
	float Weight = 0.0f;
	TArray<TPair<FName, float>> Parts;

	friend FArchive& operator<<(FArchive& Ar, FAIRecordEntry& E);
};

struct FAIRecord
{
	int32 Turn = 0;
	FName Decision;
	/** 前 3 名（按权从高到低；只算进了最高档的） */
	TArray<FAIRecordEntry> Top;
	/** 抽到的是 Top 里第几个；INDEX_NONE = 没有可挑的 */
	int32 Chosen = INDEX_NONE;
	/** 是大模型挑的（第一版落地 L8b-2；规则兜底抽签挑的是 false） */
	bool bModel = false;

	friend FArchive& operator<<(FArchive& Ar, FAIRecord& R);
};

/** 世界一段：每人最近几次的决策记录（进存档，用户定 3 丙）；个人目标的记账（L8c4） */
struct FWorldAIRecords
{
	TMap<FPersonHandle, TArray<FAIRecord>> ByPerson;
	/** 个人目标是哪一回合定的（至少保持 `GoalMinYears`） */
	TMap<FPersonHandle, int32> GoalTurn;
	/** 出了大事、下一次规则兜底当场重想个人目标的人（结仇、丧偶、被注视、恋爱） */
	TSet<FPersonHandle> GoalDirty;
};

/** 登记方给候选：这位（人；王、城主也是人）在这个决策点、这种做法下有哪些候选 */
using FAIOptionGenerator = void (*)(const FXWWorld& World, FPersonHandle Actor, FName Option, TArray<FAICandidate>& Out);

/** 在 .cpp 里用：`static FXWAIOptionRegistrar GReg(TEXT("King.Edict"), TEXT("Reward"), &Generate);` */
struct XWCORE_API FXWAIOptionRegistrar
{
	FXWAIOptionRegistrar(const TCHAR* Decision, const TCHAR* Option, FAIOptionGenerator Generator);
};

namespace XWAIUtility
{
	// --- 倾向 ---

	/** 0 ~ 100：这个人自己的八维分 × 权重表，外向加内外向字母；心境到线时劣势功能失控 */
	XWCORE_API float GetTendency(const FXWWorld& World, FPersonHandle Person, ETendency Tendency);
	/** 换成乘数：1 + (倾向 ÷ 100 − 0.5) × 2 × `TendencyFactorSpan`（默认 0.25 → 0.75 ~ 1.25，`C2-03`） */
	XWCORE_API float GetTendencyFactor(const FXWWorld& World, FPersonHandle Person, ETendency Tendency);
	/** 心境「绝望」「恐惧」「愤怒」任一 ≥ `GripMoodLine`：劣势功能失控 */
	XWCORE_API bool IsInGrip(const FXWWorld& World, FPersonHandle Person);

	// --- 考量 ---

	/** 一条考量的分 0 ~ 1；考量表里没有这一条返回 1（不影响） */
	XWCORE_API float Consider(const FXWWorld& World, FPersonHandle Actor, const FAICandidate& Candidate, FName Consideration);

	// --- 决策点 ---

	XWCORE_API bool HasDecision(FName Decision);
	// 保留：L8c4 起按总纲重做的决策点用（L8c3 只建框架）
	/** 这位这回合该不该想这个决策点（频率；`bEvent` = 调用方说有事） */
	XWCORE_API bool IsDue(const FXWWorld& World, FPersonHandle Actor, FName Decision, bool bEvent = false);
	/** 收齐候选并打分（不抽签、不记录）；`Out` 按档、权从高到低 */
	XWCORE_API void Score(const FXWWorld& World, FPersonHandle Actor, FName Decision, TArray<FAIScored>& Out);
	/**
	 * 双效用挑一个，并记进这个人的决策记录（`bRecord`）。没有可挑的返回 false。
	 * 随机按（世界种子、回合、人、决策点）开子流，不碰世界的随机流
	 */
	XWCORE_API bool Pick(const FXWWorld& World, FPersonHandle Actor, FName Decision, FAIScored& Out, bool bRecord = true);
	/** 同上，只在过了 `Filter` 的候选里挑；`SubKey` 进子流的种子（同一个决策点一回合要挑几次时用，比如每片星河一次） */
	XWCORE_API bool PickAmong(const FXWWorld& World, FPersonHandle Actor, FName Decision, TFunctionRef<bool(const FAICandidate&)> Filter, uint32 SubKey, FAIScored& Out, bool bRecord = true, bool bBestOnly = false);
	/** 不抽签、直接取最高档里权最大的（同样记录）：几年一次的大方向用（王立方针，L8c4 用户定 1 甲：文明 5 大战略的取法） */
	XWCORE_API bool PickBest(const FXWWorld& World, FPersonHandle Actor, FName Decision, FAIScored& Out, bool bRecord = true);
	/** 同上，不改世界（开发命令试挑用） */
	XWCORE_API bool PickDry(const FXWWorld& World, FPersonHandle Actor, FName Decision, FAIScored& Out, TArray<FAIScored>& OutCandidates);

	// --- 大模型（第一版落地 L8b-2，用户定 2 丙、3 甲）---

	/** 这个决策点开着大模型时可问（`AI/Options.csv` 的 `AskModel`，有一种做法是 Yes 就算） */
	XWCORE_API bool IsAskModel(FName Decision);
	/** 一个候选的键（做法 | 对象 | Id | 格）：大模型的答案按它对回这回合的候选，对不上就当没答 */
	XWCORE_API FString CandidateKey(const FAICandidate& Candidate);
	/**
	 * 大模型挑的（规则兜底登记，读这回合的 `FRuleSkip::Picks`）：给过了 `Filter`、按档与权排好的候选，返回挑第几个；INDEX_NONE = 没有答案或对不上，照双效用抽。
	 * 只问 `IsAskModel` 的决策点；挑中的照规则兜底的路下令（同一套关卡）
	 */
	using FAIModelPicker = int32 (*)(const FXWWorld& World, FPersonHandle Actor, FName Decision, const TArray<FAIScored>& Candidates);
	XWCORE_API void SetModelPicker(FAIModelPicker Picker);

	// --- 记录 ---

	/** 这个人最近的决策记录（`Decision` 为空 = 全部），一条一行 */
	XWCORE_API void Describe(const FXWWorld& World, FPersonHandle Person, FName Decision, TArray<FString>& OutLines);
}
