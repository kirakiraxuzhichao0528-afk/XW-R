// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SequenceTable.h"
#include "World/AppeasementTypes.h"

/**
 * 序列晋升到下一阶要吃的安抚物（ER-6-11d d1-g，数据在 `Content/XW/Data/SequencePromotion.csv`）。
 *
 * 晋升（`XWSequence::Promote`）按这张表取每一阶要几件、什么品级的理性之叶。原来「救回倒下的失控者扣一半」的用处随失控者删了（补完 C0c）。
 */
struct FSequencePromotionDef
{
	/** 从这一阶晋升到下一阶 */
	ESequenceRank From = ESequenceRank::Mortal;

	/** 要什么品级的安抚物（更高品级也能顶） */
	EAppeasementTier Tier = EAppeasementTier::Common;

	/** 要几件 */
	int32 Count = 0;

	/** 不看首项属性（第一版落地 L9c-1d：凡人 → 信徒填 Yes，任何种类都行，还要各不相同） */
	bool bAnyAttribute = false;
};

namespace XWSequencePromotion
{
	XWCORE_API const TArray<FSequencePromotionDef>& GetAll();

	/** 这一阶晋升的消耗；表里没有这一阶（准神、神）就取表里最高的那一阶 */
	XWCORE_API const FSequencePromotionDef* FindFor(ESequenceRank Rank);
}
