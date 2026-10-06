// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 一个人的一条记忆（AI g6c，编年史重构 C3，用户 2026-10-06 定）：他某一回合答过大模型的事。
 * 跟着人走（换了身份也带着），每人留最近「每人记几条」条（`AIRules.csv`），各项截到「记忆截几个字」；
 * 出题时附在他的人设后面。进存档（`FXWWorld::ModelMemory`），只进提示词、不影响规则
 */
struct FModelMemory
{
	int32 Turn = 0;
	/** 这回合做了什么（他每个决策点选的合成一句） */
	FString Did;
	FString Reason;
	FString Monologue;

	friend FArchive& operator<<(FArchive& Ar, FModelMemory& M)
	{
		Ar << M.Turn << M.Did << M.Reason << M.Monologue;
		return Ar;
	}
};
