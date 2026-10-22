// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Modifiers.h"

/**
 * ============================================================================
 * 天使的异化（第 6 步 6d，2026-10-22 用户定）
 * ============================================================================
 *
 * 天使身上长出的一处身体变化（原圣徒异化），配方和一件神话装备一样：一级四维（一主一副）+ 二级词条 + 三级词条，
 * 每条途径一种、固定不抽。数据在 `Mutations.csv`，名字在文字表 `Mutations.<途径>.Name`。
 *
 *   四维     人的效果 `Attr.*`，本模块登记成效果骨架的提供方：身上有异化（`FPerson::Mutation`）的人拿到这一行
 *   词条     装备词条库里的 `Affix.*`（`SkillEffects.json`）；晋升天使时写进 `FPerson::MutationAffixes`，战斗里当被动读
 *   长出与消失  晋升天使时长出，掉阶时没了（`XWSequence`）
 * ============================================================================
 */

struct FMutationDef
{
	/** 途径 Id（一条途径一行） */
	FName Pathway;
	FString Name;
	/** 一级：四维（人的效果 `Attr.*`） */
	TArray<FModifierEntry> Effects;
	/** 二级、三级词条（`Affix.*`） */
	FName Affix2;
	FName Affix3;
};

namespace XWMutation
{
	XWCORE_API const TArray<FMutationDef>& GetAll();
	/** 按途径找；没有返回 nullptr */
	XWCORE_API const FMutationDef* Find(FName Pathway);
	/** 给人看的一行：「名字」四维 · 二级 · 三级（面板用，6e） */
	XWCORE_API FString Describe(const FMutationDef& Def);
}
