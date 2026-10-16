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
 *   2. 玩家捏的角色  荣格八维题库作答（`Entity/Personality`）
 *   3. 程序生成      新出生的人，按出身/文明/神的特性随机滚人格向量
 *
 *   **问卷系统是双用途的**：玩家捏角色时是 UI 问卷，
 *   程序生成时是同一套维度的随机采样。**同一个数据结构，两种填法。**
 *
 * 【当前状态：内容全是占位的】
 *   - 姓名/出身用简单的音节拼接。真实命名风格与世界观强相关，待设计。
 *   - 性格用荣格八维与十六型（重做落地 0a，`Entity/Personality`）。
 *
 *   与占位资源表同一原则：**框架先行，内容后填**。
 *   换成真实内容时，这里的函数签名不变，只是查的表换了。
 * ============================================================================
 */
namespace XWPersonFactory
{
	/** 随机一份性格：按人群比例抽十六型，再给八维（`XWPersonality::Roll`，重做落地 0a） */
	XWCORE_API FPersonality RollPersonality(FRandomStream& Stream);

	/** ⚠️ 占位姓名生成器 */
	XWCORE_API FString RollName(FRandomStream& Stream);

	/** ⚠️ 占位出身生成器 */
	XWCORE_API FString RollOrigin(FRandomStream& Stream);

	/** 一次造好一个凡人：姓名、出身、人格都滚好 */
	XWCORE_API FPerson RollMortal(FRandomStream& Stream);
}
