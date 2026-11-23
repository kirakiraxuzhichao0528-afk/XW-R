// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FPerson;

/**
 * 人生阶段（卡片 BASE.Person）：多少岁成年。
 * 放在实体这一层，派地、守城、继承、指令这些低层和高层都从这里问，不向上调家族。
 * 未成年算城市人口（吃粮、占住房），但不派地耕、不当城主或王、不守城、不出城、不接个人指令。
 */
struct FLifeStageParams
{
	/** 多少岁成年（数值在 `Params.csv` 的 LifeStage 段） */
	int32 AdultAge = 12;
	/** 情爱与生育多少岁起（世界构造第七节）：婚配、恋情、爱慕、情欲、生孩子一律 18 岁起，12 岁只是定型 */
	int32 RomanceAge = 18;
};

namespace XWLifeStage
{
	XWCORE_API int32 GetAdultAge();

	/** 成年了吗（怪物一律算成年） */
	XWCORE_API bool IsAdult(const FPerson& Person);

	XWCORE_API int32 GetRomanceAge();
	/** 到了情爱与生育的年纪（18 岁起；怪物不算） */
	XWCORE_API bool IsRomanceAge(const FPerson& Person);
}
