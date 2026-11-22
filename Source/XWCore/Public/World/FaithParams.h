// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 传教参数（`Params.csv` 的 Faith 段，数值占位） */
struct FFaithParams
{
	/** 城主的抵御（别的神加给他的信仰度除以这个数；原守信的城主 ×2 照搬，5c） */
	float GovernorResist;

	/** 布道 = 有效智力 × 这个倍率（社会树加成以后再接）；一次传教给城里每个不信这位神的人加这么多信仰度（再除以各自的抵御，5c） */
	float PreachMultiplier;

	/** 传教要几年（换成回合按 `Aging.TurnsPerYear`，向上取整；第一版落地 L2a-7 由「3 回合」改成按年写，用户定） */
	float MissionYears;

	// --- 第一版落地 L5c：四条路的分量 ---

	/** 人传人（每年年头）：信仰度 + Σ（他在乎的人里主信这位神的：在乎度 ÷ 100 × 这个）；爱人、配偶再 × `KinLoverMultiplier`；只算同城 */
	float KinFaithPerYear = 8.0f;
	float KinLoverMultiplier = 2.0f;
	/** 自己的神挡一挡：推别的神的那份 × (1 − 对主信的神的信仰度 ÷ 这个) */
	float OwnFaithShield = 200.0f;
	/** 传教的做法（L9c 派遣树 P6，用户定）：公开布道布道 +%、信别的神的人对传教的人厌恶 +；结交熟人只劝对他喜爱或信任到线的人、布道 +%；施舍布道 +%，城里过得苦（心气不安及以下）再 +% */
	float PreachOpenPct = 30.0f;
	float PreachOpenDislike = 3.0f;
	float PreachFriendsPct = 60.0f;
	float PreachFriendsLine = 20.0f;
	float PreachAlmsPct = 20.0f;
	float PreachAlmsPoorPct = 50.0f;
	/** 神谕牌办成（第 119 问，用户 126 问甲）：犹格之国各城里主信犹格的人对犹格信仰度 +、畏惧 + */
	float OracleDoneFaith = 3.0f;
	float OracleDoneDread = 5.0f;
	/** 神谕反噬落下（用户 125、126 问甲）：犹格之国各城里主信犹格的人对犹格恐惧 +（惩罚不加） */
	float BacklashDread = 10.0f;
	/** 目睹献上：同城的人对受献的神恐惧 + */
	float OfferDread = 5.0f;
};
