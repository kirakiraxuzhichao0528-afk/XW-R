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
	/** 多少岁成年（2026-10-18 用户定 12；2 回合 1 岁，即 24 回合） */
	int32 AdultAge = 12;
	/** 情爱与生育多少岁起（2.0 落地 B1-12，世界构造第七节）：婚配、恋情、爱慕、情欲、生孩子一律 18 岁起，12 岁只是定型 */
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
