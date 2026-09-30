// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 传教（ER-6-11e，规格 04「传教」，H-127）。
 *
 * 不做文明6 的压力池：城里每个人有 `BelievedGod`，传教直接判定「把谁转过来」。
 * 两个数：**守信**（被转的人，随序列涨，城主 ×2；没信仰的人也这么算）与**布道**（传教的人，吃有效智力）。
 */

/** 传教参数（`Params.csv` 的 Faith 段，数值占位） */
struct FFaithParams
{
	/** 守信的序列曲线：凡人 | 初阶 | 中阶 | 高阶 | 圣徒 | 天使 | 准神（神按准神） */
	float KeepByRank[7];

	/** 城主的守信在序列之上再乘几 */
	float GovernorKeepMultiplier;

	/** 布道 = 有效智力 × 这个倍率（社会树加成以后再接） */
	float PreachMultiplier;
};

namespace XWMissionary
{
	/** 这个人的守信（e-a）：序列曲线，是某座城的城主再 ×`GovernorKeepMultiplier`；怪物返回 0 */
	XWCORE_API float GetKeep(const FXWWorld& World, FPersonHandle Person);

	/** 这个人的布道（e-a）：有效智力（含装备与被动术式）× `PreachMultiplier`；怪物返回 0 */
	XWCORE_API float GetPreach(const FXWWorld& World, FPersonHandle Person);
}
