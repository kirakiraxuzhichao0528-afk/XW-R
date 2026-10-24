// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Progress/ProgressTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 星位图的选法（第一版落地 L2a-4）
 * ============================================================================
 *
 * 【这一手】每片星河没在研究、这一手又用完了时，从能研的星里按权重抽 `Progress.OfferSize` 颗（不够就全给），
 *   只能在这一手里挑（`XWProgress::SetResearch`），挑了可以在这几颗之间换；研完一颗这一手清空，下一次重抽。
 *   用世界的「星位图」随机流，确定性。参考 Stellaris 科技（每手 3 张、上一手出现过的权重减半）、Old World 科技牌堆。
 *
 * 【权重】基础 1 × 上一手出现过没选（`NotChosenWeight`）× 志向的星座（`DirectionWeight`）× 传播（见下）。
 *   L3c 学者献策改成奏章时再加学者的专长。
 *
 * 【志向】每片星河可以定一个星座当方向（用户定：只定方向，不定哪颗星）；那个星座的星更常被抽到。
 *
 * 【传播】已经认识、关系值到 `SpreadOpinionLine` 的国家里，每有一个点亮了这颗星：抽到的权重 +`SpreadWeightPerCiv`
 *   （最多 ×`SpreadWeightMax`），花费 −`SpreadDiscountPerCiv`%（最多 −`SpreadDiscountMax`%）。参考文明4 已知科技、CK3 革新传播。
 *   「关系好的国家」由外交登记（`FXWStarSpreadRegistrar`），星位图不回头调外交。
 * ============================================================================
 */
namespace XWStarDraw
{
	/** 这国每片星河：没在研究、这一手又空了（或里面一颗能研的都没有了）就抽新的一手 */
	XWCORE_API void EnsureOffers(FXWWorld& World, FCivilizationHandle Civ);

	/** 这颗星对这国现在的实际花费：灵感打折 × 传播减价 */
	XWCORE_API float GetCost(const FXWWorld& World, FCivilizationHandle Civ, const FProgressNode& Node);

	/** 关系好的国家里有几个点亮了这颗星 */
	XWCORE_API int32 CountSpread(const FXWWorld& World, FCivilizationHandle Civ, FName Star);

	/** 定志向：Constellation 是这片星河里的星座（空 = 取消这片星河的志向）。不认识的星座、星河对不上返回 false */
	XWCORE_API bool SetDirection(FXWWorld& World, FCivilizationHandle Civ, EProgressTree Tree, FName Constellation);

	/** 关系好的国家（外交登记：已经认识、关系值到线） */
	using FSpreadPartners = void (*)(const FXWWorld& World, FCivilizationHandle Civ, float OpinionLine, TArray<FCivilizationHandle>& Out);
	XWCORE_API void SetSpreadPartners(FSpreadPartners Lookup);
}

/** 在 .cpp 里用：`static FXWStarSpreadRegistrar GReg(&Partners);` */
struct XWCORE_API FXWStarSpreadRegistrar
{
	explicit FXWStarSpreadRegistrar(XWStarDraw::FSpreadPartners Lookup) { XWStarDraw::SetSpreadPartners(Lookup); }
};
