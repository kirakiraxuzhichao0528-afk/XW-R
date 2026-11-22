// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/PersonalityTypes.h"

/**
 * ============================================================================
 * 性格：荣格八维（重做落地 0a，2026-10-17 用户定）
 * ============================================================================
 *
 * 一个人的性格 = 八个功能分（Ni Ne Si Se Ti Te Fi Fe，各 0~100）+ 十六型之一。
 * 功能栈（主导、辅助、第三、劣势）和四个字母都从类型推出来，不另存。
 *
 * 【两种填法，同一套标准】
 *   作答：玩家在题库里选一档作答，按题算出八维，再拿八维去比十六型的标准分，取最像的那一型。
 *   随机：先按人群比例抽一型，再按这一型的标准分加浮动给出八维。
 *   两条路用的是同一份「标准分」（`GetTemplate`），所以随机出来的人拿去作答打分，结果还是同一型。
 *
 * 【题库】`PersonalityQuestions.csv`，以 TypeJung（MIT）为底翻成中日，分三档：
 *   快速 28 题 · 标准 56 题 · 完整 132 题（只有完整档带「压力下」的题）。
 * 【十六型】`PersonalityTypes.csv`：功能栈与人群比例（只影响随机）。
 * 【参数】`Params.csv` 的 Personality 段：各位置的基准分与浮动幅度。
 * ============================================================================
 */

/** 随机生成时各位置的基准分（`Params.csv` 的 Personality 段） */
struct FPersonalityParams
{
	float DominantBase = 80.0f;
	float AuxiliaryBase = 65.0f;
	float TertiaryBase = 50.0f;
	float InferiorBase = 35.0f;
	/** 不在功能栈里的四个影子功能 */
	float ShadowBase = 25.0f;
	/** 每个功能在基准分上下浮动多少 */
	float Noise = 10.0f;
	/** 性格系数（倾向换成的乘数）的下限与从下限往上最多加多少：0.8 ~ 1.25（同类梯度平缓） */
	float TraitBase = 0.8f;
	float TraitSpan = 0.45f;
};

/**
 * 倾向（「爱做哪一类事」；不是人格种类）。2.0 落地 B3-4（世界构造第七节「一张倾向表」）起和原来的 5 个性格系数并成这一张：
 * 权重在 `AI/Tendencies.csv`，读表与算法都在性格模块，规则兜底（`XWAIUtility::GetTendency`，带劣势失控）和人际、关系网络、听令（`XWPersonality::GetTrait`）都往下读这里
 */
enum class ETendency : uint8
{
	Extraversion = 0,   // 外向：人际的事想得勤、联姻、结盟、宴请；原「合群」：相处变化得快
	Boldness,           // 胆量
	Compassion,         // 慈悲
	Greed,              // 贪：城主贪多少、情欲涨多快
	Honor,              // 守信
	Rationality,        // 理智
	Vengeance,          // 记仇：恨、愤怒涨得多、淡忘得慢
	Curiosity,          // 好奇
	Ambition,           // 野心
	Deference,          // 顺从：听令的服从度
	Warmth,             // 念旧情：感恩、好感涨得多，关系淡忘得慢

	Num
};

XWCORE_API const TCHAR* GetTendencyId(ETendency Tendency);

/** 题库的三档 */
enum class EPersonalityTier : uint8
{
	Quick = 0,
	Standard,
	Full,
	Num
};

XWCORE_API const TCHAR* GetPersonalityTierId(EPersonalityTier Tier);

/** 一道题测什么 */
enum class EPersonalityQuestionKind : uint8
{
	/** 平时的表现：越像，这个功能分越高 */
	Normal = 0,
	/** 压力下的表现（这个功能处在劣势、失控时）：越像，这个功能分越低（反向计分，照 TypeJung） */
	Grip,
	/** 内向还是外向 */
	Attitude
};

struct FPersonalityQuestion
{
	FName Id;
	/** Normal / Grip：测哪个功能 */
	ECognitiveFunction Function = ECognitiveFunction::Ni;
	/** Attitude：答「像」是偏外向（true）还是偏内向（false） */
	bool bExtravert = false;
	EPersonalityQuestionKind Kind = EPersonalityQuestionKind::Normal;
	/** 属于哪几档（按 `EPersonalityTier` 的位） */
	uint8 TierMask = 0;
	/** 题目文字（文字表 PersonalityQuestions.<Id>.Prompt） */
	FString Prompt;
};

struct FPersonalityTypeDef
{
	/** INTJ 这样的四个字母 */
	FName Id;
	/** 主导、辅助、第三、劣势 */
	ECognitiveFunction Stack[4] = { ECognitiveFunction::Ni, ECognitiveFunction::Te, ECognitiveFunction::Fi, ECognitiveFunction::Se };
	/** 随机抽到这一型的比例（%） */
	float Weight = 0.0f;
};

namespace XWPersonality
{
	/** 十六型（表的行序） */
	XWCORE_API const TArray<FPersonalityTypeDef>& GetTypes();
	XWCORE_API const FPersonalityTypeDef* FindType(FName Id);

	/**
	 * 某一档的题，顺序固定：按测的东西分组（八个功能 + 内外向），组内照表的顺序，再轮流各取一题，
	 * 同一个功能的题不扎堆（重做落地 0d 用户定）
	 */
	XWCORE_API void GetQuestions(EPersonalityTier Tier, TArray<const FPersonalityQuestion*>& Out);

	/**
	 * 作答打分。
	 * @param Answers 与 `GetQuestions(Tier)` 一一对应：0~4（完全不像我 ~ 非常像我），-1 = 没答
	 */
	XWCORE_API FPersonality Score(EPersonalityTier Tier, const TArray<int32>& Answers);

	/** 随机一份：从外面的流取 1 个数开子流，再按人群比例抽类型、给八维（子流里掷 9 次，外面只算 1 次） */
	XWCORE_API FPersonality Roll(FRandomStream& Stream);

	/** 一型的标准八维：栈里四个位置照基准分，其余四个是影子 */
	XWCORE_API void GetTemplate(const FPersonalityTypeDef& Type, float (&Out)[(int32)ECognitiveFunction::Num]);

	/**
	 * 给大模型人设用的一段性格（重做落地 0c）：类型、功能栈、主导功能平时的样子、压力大时劣势失控的样子。
	 * 文字全在文字表（`Prompt.Personality`、`Personality.Function.<Id>.Trait / Stress`）；还没定类型时只给四个字母。
	 */
	XWCORE_API FString DescribeForPrompt(const FPersonality& Personality);

	/** 功能栈一行（界面用）：「内倾直觉 › 外倾思考 › 内倾情感 › 外倾实感」；还没定类型时为空 */
	XWCORE_API FString DescribeStack(const FPersonality& Personality);

	/** 主导功能平时的样子（bStress = false）或压力大时的样子（文字表 `Personality.Function.<Id>.Trait / Stress`）；还没定类型时为空 */
	XWCORE_API FString DescribeDominant(const FPersonality& Personality, bool bStress);

	/** 性格系数（0.8 ~ 1.25） */
	/** 倾向的读数 0 ~ 100：50 + Σ 权重 × (功能分 − 50) + 类型字母；`Gripped` 是这时失控的劣势功能（分临时加 `GripBoost`），不失控传 Num */
	XWCORE_API float GetTendencyScore(const FPersonality& Personality, ETendency Tendency, ECognitiveFunction Gripped = ECognitiveFunction::Num, float GripBoost = 0.0f, bool bLetters = true);

	/** 性格系数：倾向换成 `TraitBase` ~ `TraitBase + TraitSpan`（0.8 ~ 1.25）的乘数，乘在「同一件事在他心里激起多大波澜」上；不带劣势失控（读口在实体层，没有心境）、不加类型字母（只看八维，和原来的 5 个系数一样） */
	XWCORE_API float GetTrait(const FPersonality& Personality, ETendency Tendency);

	/** 用八维挑最像的一型（打分用；`AttitudeLean` > 0 偏外向，只在打平时用） */
	XWCORE_API FName MatchType(const float (&Functions)[(int32)ECognitiveFunction::Num], float AttitudeLean = 0.0f);
}
