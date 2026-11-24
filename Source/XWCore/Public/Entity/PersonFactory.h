// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Entity/PersonalityTypes.h"

/**
 * ============================================================================
 * 造人 —— 姓名、出身、人格的生成
 * ============================================================================
 *
 * 【角色的三个来源】
 *   1. 预设角色      手工设计的重要人物
 *   2. 玩家捏的角色  荣格八维题库作答（`Entity/Personality`）
 *   3. 程序生成      新出生的人，按人群比例抽十六型、再给八维
 *
 *   玩家捏角色时是 UI 问卷，程序生成时是同一套八维的随机采样。
 *   **同一个数据结构，两种填法。**
 *
 *   姓名走名字表（`Entity/NameTable.h`），性格用荣格八维与十六型（`Entity/Personality`）。
 * ============================================================================
 */
namespace XWPersonFactory
{
	/** 随机一份性格：按人群比例抽十六型，再给八维（`XWPersonality::Roll`） */
	XWCORE_API FPersonality RollPersonality(FRandomStream& Stream);

}
