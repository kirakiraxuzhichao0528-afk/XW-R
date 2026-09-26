// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 中立（构筑）术式名单 —— 只到 S / A 两级（2026-09-25，ER-4-3b）
 * ============================================================================
 *
 * 来源：`docs/基地/4-参照/参照数据/率土战法库.json` 里**非自带**、品质 S / A 的战法，
 *       S 38 条 · A 78 条，共 116 条。
 *
 * ⭐ 2026-09-26 起数据驱动（H-13）：数据在 `Content/XW/Data/NeutralSkills.csv`，`XW.Data.Reload` 重读。
 *    还没换算、没起新名（H-137），名字暂用率土原名。
 *
 * ⚠️ 用途改了（ER-6-10 · H-133）：神迹、挖宝改吃**武将自带池**（`World/SignatureSkills.h`）；
 *    这 116 条留给大学、研究实验室研究（H-103），现在没有调用方。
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
