// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SkillOps.h"

/**
 * 术式「做什么」（ER-6-11d d2-b，数据在 `Content/XW/Data/SkillEffects.json`）。
 *
 * 分工：名字、品级、类型、兵种、距离、目标、几率、缩放说明、中文效果描述都在 `NeutralSkills.csv`；
 * 这里只放执行用的指令列表，外加几项 csv 表达不了的结构（准备回合、目标个数、要相邻、待接）。
 * 执行（按地图挑目标、主动 / 追击 / 被动接进出手）在 d2-c / d2-d。
 */
struct FSkillEffectDef
{
	FName Id;

	/** 指令列表 */
	TArray<FEffectOp> Ops;

	/** 掷中后要准备几回合才打出（乱击：1）；0 = 当场 */
	int32 Prepare = 0;

	/** 目标个数（「敌 1~2 个」= 1~2，掷出来取；单体 = 1） */
	int32 TargetsMin = 1;
	int32 TargetsMax = 1;

	/** 目标必须和施法者相邻（援护：相邻友单体） */
	bool bAdjacent = false;

	/** 非空 = 还没接执行（写接到哪一段，例如 d3）；检查放行，执行时计入「没接线」 */
	FString Pending;
};

namespace XWSkillEffects
{
	XWCORE_API const TArray<FSkillEffectDef>& GetAll();

	/** 查不到返回 nullptr */
	XWCORE_API const FSkillEffectDef* Find(FName SkillId);
}
