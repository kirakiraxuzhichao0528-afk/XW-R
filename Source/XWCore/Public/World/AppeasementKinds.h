// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "World/TileTypes.h"

class FWorldMap;

/**
 * 安抚物的种类（ER-6-11g pre-1，数据在 `Content/XW/Data/AppeasementKinds.csv`）。
 *
 * 安抚物不上地图（不走采集），只靠挖宝获得；开出来是哪一种，看藏宝点所在的格：地貌 → 起伏 → 地形，
 * 全部地形地貌起伏都有对应的一种（大洋除外）。种类决定晋升配方与装备打造要什么。
 * 物品定义（`XWItems`）按这张表一种一行生成，物品 Id = 种类 Id。
 */
struct FAppeasementKindDef
{
	FName Id;
	FString Name;

	/** 从哪几种地貌开出（优先级最高） */
	TArray<EFeatureType> Features;

	/** 从哪几种起伏开出（地貌不对应时看） */
	TArray<EElevationType> Elevations;

	/** 从哪几种地形开出（最后看） */
	TArray<ETerrainType> Terrains;

	/** 四维排序（主 → 末，四维各一次）：晋升吃掉时按品级取前几项（ER-6-11g a） */
	TArray<EAttribute> Attributes;
};

namespace XWAppeasementKinds
{
	XWCORE_API const TArray<FAppeasementKindDef>& GetAll();

	/** 按 Id 找（日语版 T-1c 起不认中文名） */
	XWCORE_API const FAppeasementKindDef* Find(FName Id);

	/** 这一格开出来是哪一种：地貌 → 起伏 → 地形；对不上返回 NAME_None */
	XWCORE_API FName FindForTile(const FTile& Tile);
}
