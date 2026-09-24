// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 中立（构筑）术式名单 —— 只到 S / A 两级（2026-09-25，ER-4-3b）
 * ============================================================================
 *
 * 来源：`docs/基地/4-参照/参照数据/率土战法库.json` 里**非自带**、品质 S / A 的战法，
 *       S 38 条 · A 78 条，共 116 条（脚本导出，不是手抄）。
 *
 * ⚠️ 这只是一张**名单**：编号、名字、品级。术式本身（效果、槽位、研究）归术式系统（H-103），
 *    这里不带任何效果。用途只有一个：建图时把它们分给神迹，剩下的记给挖宝。
 *
 * ⚠️ 规则：**每张地图都要涵盖**这 116 条，一条在一张图里只出现在一处（规格 01「神迹」一节）。
 * ============================================================================
 */

enum class ENeutralSkillGrade : uint8
{
	A = 0,
	S,
};

struct FNeutralSkillRef
{
	/** `Skill.<率土战法编号>` */
	FName Id;
	FString Name;
	ENeutralSkillGrade Grade = ENeutralSkillGrade::A;
};

namespace XWNeutralSkills
{
	/** 全部 116 条，S 在前、各级内按编号 */
	XWCORE_API const TArray<FNeutralSkillRef>& GetAll();

	XWCORE_API const FNeutralSkillRef* Find(FName Id);
}
