// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FPerson;

/**
 * 人生阶段（重做落地第 2 步 2c；卡片 BASE.Person）：多少岁成年。
 * 放在实体这一层，派地、守城、继承、指令这些低层和高层都从这里问，不向上调家族。
 * 未成年算城市人口（吃粮、占住房），但不派地耕、不当专家、不当城主或王、不守城、不出城、不接个人指令（2026-10-18 用户定）。
 */
struct FLifeStageParams
{
	/** 多少岁成年（2026-10-18 用户定 16；2 回合 1 岁，即 32 回合） */
	int32 AdultAge = 16;
};

namespace XWLifeStage
{
	XWCORE_API int32 GetAdultAge();

	/** 成年了吗（怪物一律算成年） */
	XWCORE_API bool IsAdult(const FPerson& Person);
}
