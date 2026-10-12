// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 知·真理源点·有问必答（玩家介入 C-1e，2026-10-10 用户定）：主角问自己体内的门之钥，固定问题菜单，
 * 答案由规则从真实世界取（不看迷雾），每答一次加响动（能力表那一行的 Clamor）。
 * 问题在 `Content/XW/Data/TruthQuestions.csv`；每个问题的答法写在这里（按 Id 认），以后加问题 = 表里加一行 + 这里加一个答法。
 * 答案卡是剧情表里的布告（表里 Notice 列），正文 {Other} = 这里拼的答案。
 */

/** 问题要什么目标 */
enum class ETruthTarget : uint8 { Tile = 0, Person, Civilization, None, Num };

XWCORE_API const TCHAR* GetTruthTargetName(ETruthTarget Target);
XWCORE_API const TCHAR* GetTruthTargetId(ETruthTarget Target);   // 英文 Id（日语版 T-1a）

struct FTruthQuestionDef
{
	FName Id;
	FString Question;
	ETruthTarget Target = ETruthTarget::None;
	int32 Radius = 0;
	/** 答案卡用哪条布告 */
	FName Notice;
};

namespace XWTruth
{
	XWCORE_API const TArray<FTruthQuestionDef>& GetQuestions();
	XWCORE_API const FTruthQuestionDef* FindQuestion(FName Id);

	/**
	 * 答一问（不改世界）。Asker = 问的文明；Tile / Person / City / Civ 按问题的目标填一个
	 * （「他是谁」点别国的城 = 那座城的城主）。答不了返回空
	 */
	XWCORE_API FString Answer(const FXWWorld& World, FCivilizationHandle Asker, FName QuestionId, int32 Tile, FPersonHandle Person, FCityHandle City, FCivilizationHandle Civ);
}
