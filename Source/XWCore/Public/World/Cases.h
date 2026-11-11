// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FMemorial;
struct FDocCase;

/**
 * ============================================================================
 * 案（2.0 落地 C1-2，2026-11-11；卡 COURT/呈报，骨架「文书与案」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 一卷案 | 一件事一卷：案类（`CaseKinds.csv` 十四类）、主题、诉求（`CaseAsks.csv` 八种）、负责人；存在文书骨架（`FDocCase`，一卷案是一条线） |
 * | 进案 | 递到王手里的奏章按事由表的 `CaseKind`、`Asks`、`Subject` 归卷；只有知悉一种诉求的不进案（并进年报）；压下的不进；只有犹格之国有案 |
 * | 并卷 | 同国、同案类、同主题、开着的案，开案在最近 `Memorials.CaseMergeCourts` 朝以内的，并成一卷（诉求合起来） |
 * | 负责人 | 案类那一行的 `Owners` 从左往右第一个找得到的人；不能是王，告人的案不能是被告 |
 * | 突发 | 事由表 `Sudden` 为 Yes 的奏章进的案是突发的案（用户 11-08 定 12 种） |
 * | 呈册（C1-4） | 临世一开：每卷开着的案重定负责人、负责人给建议去向（奏章带着提议的「准」，有负责人的「交办」，都没有「不理」）；宫务大臣一卷写一段（文书 `CaseBrief`）；牵连他自己、他又不向着王的压下不进册；册的次序：突发在前，再按诉求的急缓、递进来的本数 |
 */

struct FCaseKindDef
{
	FName Id;
	TArray<FName> Owners;
	FName Gate;
	FString DisplayName;
};

struct FCaseAskDef
{
	FName Id;
	bool bToReport = false;
	FName Default;
	FString DisplayName;
};

namespace XWCases
{
	XWCORE_API const TArray<FCaseKindDef>& GetKinds();
	XWCORE_API const FCaseKindDef* FindKind(FName Id);
	XWCORE_API const TArray<FCaseAskDef>& GetAsks();
	XWCORE_API const FCaseAskDef* FindAsk(FName Id);

	/** 这卷案现在的负责人（案类的 Owners 从左往右；找不到返回空） */
	XWCORE_API FPersonHandle ResolveOwner(const FXWWorld& World, const FDocCase& Case);

	/** 一本递到王手里的奏章归卷（Ref：主题是差事、谋划时的 Id）；不进案返回 INDEX_NONE，否则返回线号并记在奏章上 */
	XWCORE_API int32 File(FXWWorld& World, FMemorial& M, int32 Ref);

	/** 这一国开着的案（按开案先后） */
	XWCORE_API void GetOpen(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FDocCase*>& Out);

	/** 呈册（临世开时调）：重定负责人、给建议去向、宫务大臣写一段、压下的标出来 */
	XWCORE_API void PrepareBook(FXWWorld& World, FCivilizationHandle Civ);
	/** 案卷册：这一国开着、没被压下的案，按呈册的次序 */
	XWCORE_API void GetBook(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FDocCase*>& Out);
}
