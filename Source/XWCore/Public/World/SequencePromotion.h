// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SequenceTable.h"
#include "World/AppeasementTypes.h"

/**
 * 序列晋升到下一阶要吃的安抚物（数据在 `Content/XW/Data/SequencePromotion.csv`）。
 *
 * 吃叶子晋升（`XWSequence::CanPromote` / `Promote`）按这张表取每一阶要几件、什么品级的理性之叶；
 * 天使那一行也是容纳仪式（`XWSequence::CanContain`）要吃的；人物面板的晋升块按它估理性容量。
 */
struct FSequencePromotionDef
{
	/** 从这一阶晋升到下一阶 */
	ESequenceRank From = ESequenceRank::Mortal;

	/** 要什么品级的安抚物（更高品级也能顶） */
	EAppeasementTier Tier = EAppeasementTier::Common;

	/** 要几件 */
	int32 Count = 0;

	/** 不看首项属性（凡人 → 信徒填 Yes：任何种类都行，还要各不相同） */
	bool bAnyAttribute = false;
};

namespace XWSequencePromotion
{
	XWCORE_API const TArray<FSequencePromotionDef>& GetAll();

	/** 这一阶晋升的消耗：取表里不超过这一阶的最高一行（准神、神取天使那一行）；表是空的返回 nullptr */
	XWCORE_API const FSequencePromotionDef* FindFor(ESequenceRank Rank);
}
