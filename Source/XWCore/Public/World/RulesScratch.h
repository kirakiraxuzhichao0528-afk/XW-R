// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 规则兜底放在世界临时块里的东西（`FWorldScratch::Rules`；不进存档，读档清空）。只放结构，别带重头。

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

namespace XWRules
{
	/**
	 * 按人的晋升信心（长跑诊断，L9c 晋升信心 b50f 对模型后用户定加）：年头交回安抚物时，卡在理性、神性的人每一阶第一次判定记一次有没有信心；
	 * 有信心的从那一年起算「卡着」，到升成、交出件（之后某年判成没信心）、死了为止。只记不存档、不影响规则（记在世界临时块 `FWorldScratch::Rules`，读档清空）
	 */
	struct FConfidenceDiag
	{
		int32 Confident = 0;
		int32 Unsure = 0;
		int32 Promoted = 0;
		int32 GaveUp = 0;
		int32 Died = 0;
		/** 已经结束的那几段一共卡了几年 */
		float EndedYears = 0.0f;
		/** 还卡着的人数、到现在一共几年 */
		int32 Open = 0;
		float OpenYears = 0.0f;
		/** 按判定时在哪一阶（凡人 · 信徒 · 司祭 · 更高）分开的有信心 / 没信心人数（L9c 货不够，用户定补） */
		int32 ConfidentByRank[4] = {};
		int32 UnsureByRank[4] = {};
	};
}

struct FRulesScratch
{
	/** 按人的晋升信心：一个人在哪一阶判过、有信心卡着的从哪一回合起算（`XWRules::GetConfidenceDiag` 读） */
	struct FConfidenceWatch { int32 JudgedRank = -1; int32 StartTurn = 0; bool bOpen = false; };
	TMap<FPersonHandle, FConfidenceWatch> ConfidenceWatch;
	XWRules::FConfidenceDiag ConfidenceDiag;
	/** 上一次年头结账的回合；世界回合倒退时整份清空 */
	int32 ConfidenceTurn = -1;
};
