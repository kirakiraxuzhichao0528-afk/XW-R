// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/SignatureSkills.h"

/** 术式研究的可调参数（数值在 `Params.csv` 的 SkillResearch 段） */
struct FSkillResearchParams
{
	/** 得一条要攒几点研究点数，按 D / C / B / A / S（B6-19 起攒满直接得） */
	float UnlockCost[(int32)ESkillGrade::Num];

	/** 从这一级起图纸全局唯一（填等级名，如 A） */
	FName GlobalUniqueFrom;

	/** 抄录图纸：每一级要多少金币（D × 1、C × 2、B × 3，L9c T1） */
	float CopyGoldPerGrade = 30.0f;
};
