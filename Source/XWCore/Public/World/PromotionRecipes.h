// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SequenceTable.h"

/**
 * 晋升配方（ER-6-11g a，数据在 `Content/XW/Data/PromotionRecipes.csv`）。
 * 每条途径从某一阶晋升要吃哪几种安抚物；件数与品级看 `SequencePromotion.csv`。
 * 种类空 = 任意几种不同的（犹格）。现在只有凡人这一阶。
 */
struct FPromotionRecipeDef
{
	ESequenceRank From = ESequenceRank::Mortal;
	FName Pathway;

	/** 要哪几种（种类 Id，不看顺序）；空 = 任意几种不同的 */
	TArray<FName> Kinds;
};

namespace XWPromotionRecipes
{
	XWCORE_API const TArray<FPromotionRecipeDef>& GetAll();

	/** 这条途径从这一阶晋升的配方；没有返回 nullptr（那一阶还没开放） */
	XWCORE_API const FPromotionRecipeDef* Find(ESequenceRank From, FName Pathway);
}
