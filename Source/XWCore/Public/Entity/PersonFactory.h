// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/PersonTypes.h"

/**
 * ============================================================================
 * 造人 —— 姓名、出身、人格的生成
 * ============================================================================
 *
 * 【角色的三个来源】（设计文档 L6-3）
 *   1. 预设角色      手工设计的重要人物
 *   2. 玩家捏的角色  MBTI 式问卷
 *   3. 程序生成      新出生的人，按出身/文明/神的特性随机滚人格向量
 *
 *   **问卷系统是双用途的**：玩家捏角色时是 UI 问卷，
 *   程序生成时是同一套维度的随机采样。**同一个数据结构，两种填法。**
 *
 * 【当前状态：内容全是占位的】
 *   - 姓名/出身用简单的音节拼接。真实命名风格与世界观强相关，待设计。
 *   - 人格用 MBTI 八维（四条有符号轴）。真实维度待设计。
 *
 *   与占位资源表同一原则：**框架先行，内容后填**。
 *   换成真实内容时，这里的函数签名不变，只是查的表换了。
 * ============================================================================
 */
namespace XWPersonFactory
{
	/**
	 * 问卷的一道题。
	 *
	 * 玩家捏角色时逐题作答；程序生成时按权重随机采样 —— 走的是同一条路径，
	 * 所以两种来源的人格分布是可比的。
	 */
	struct FQuestionnaireItem
	{
		/** 题面。⚠️ 占位文本 */
		FString Prompt;

		/** 这道题影响哪条人格轴 */
		EPersonalityAxis Axis = EPersonalityAxis::ExtraversionIntroversion;

		/** 答"是"时把该轴推向哪个方向、推多少 */
		float Weight = 1.0f;
	};

	/** ⚠️ 占位问卷。真实题库待设计。 */
	XWCORE_API const TArray<FQuestionnaireItem>& GetQuestionnaire();

	/**
	 * 由问卷答案构造人格。
	 * @param Answers 与问卷等长，每项取 [-1, 1]（-1 = 完全否定，+1 = 完全肯定）
	 */
	XWCORE_API FPersonality BuildPersonalityFromAnswers(const TArray<float>& Answers);

	/**
	 * 随机滚一份人格。
	 *
	 * ⚠️ 走的是**与问卷相同的路径**（随机生成答案再套用），
	 *    而不是直接给各轴随机数。这样程序生成的人与玩家捏的人分布一致，
	 *    不会出现"AI 的人格明显比玩家捏的极端"这类问题。
	 */
	XWCORE_API FPersonality RollPersonality(FRandomStream& Stream);

	/** ⚠️ 占位姓名生成器 */
	XWCORE_API FString RollName(FRandomStream& Stream);

	/** ⚠️ 占位出身生成器 */
	XWCORE_API FString RollOrigin(FRandomStream& Stream);

	/** 一次造好一个凡人：姓名、出身、人格都滚好 */
	XWCORE_API FPerson RollMortal(FRandomStream& Stream);
}
