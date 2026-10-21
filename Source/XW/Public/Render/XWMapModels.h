// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 地图上的模型对照表（BV-6 起，「城市与边界呈现」；低模地图美术 M-8 起区域格 = 底座 + 每栋楼一件）
 * ============================================================================
 *
 * | 项 | 说明 |
 * | --- | --- |
 * | 数据 | `Content/XW/Data/MapModels.csv`，一行一种东西用哪个模型 |
 * | Kind | District（区域底座，Id = 区域英文 id）/ Building（楼，Id = 楼的 Id）/ Wall（城墙，Id = 楼的 Id，Model 写「直墙;城门」两个，沿内城格的 6 条边摆）/ House（内城民居，Id = 地形或地貌英文 id，Era 写时代）/ Improvement（改良，Id = 改良 Id）/ State（状态） |
 * | Model | 相对 `/Game/XW/` 的路径，`;` 隔开可以写几个（House 按格散列挑，Wall 第一个直墙、第二个城门）；`{Color}` / `{color}` 换成文明色（KayKit 的老模型）；`KayKit/Decoration/` 下的套装饰材质 |
 * | Scale | 缩放，空 = 1 |
 * | OffsetX / OffsetY | 只对 Building：在格里的位置（厘米，UE 的 X / Y；格心 0），神的替换建筑写被替换那栋的位置 |
 * | Yaw | District / Building：固定朝向（度），空 = 0 |
 * | Hides | 只对 Building / Wall：建了它就不画这几栋（`;` 隔开），如古典城墙盖掉远古城墙 |
 * | Era | 只对 House：远古 / 古典……（时代英文 Id） |
 * | 改完 | `XW.Data.Reload` 重读，下一次刷新标记时生效 |
 *
 * 模型找不到只打警告，不拦开局。
 * ============================================================================
 */

struct FXWMapModelRow
{
	FString Kind;
	FName Id;
	FString Model;            // 第一个模型（= Models[0]）
	TArray<FString> Models;
	float Scale = 1.0f;
	float OffsetX = 0.0f;
	float OffsetY = 0.0f;
	float Yaw = 0.0f;
	TArray<FName> Hides;
	int32 Era = -1;           // House：EEra；-1 = 没写
};

namespace XWMapModels
{
	/** 全部行（表的顺序）；第一次用时读表 */
	const TArray<FXWMapModelRow>& GetRows();

	/** 区域底座那一行；没有返回 nullptr */
	const FXWMapModelRow* FindDistrict(FName DistrictId);

	/** 楼那一行（Building 或 Wall）；没有返回 nullptr */
	const FXWMapModelRow* FindBuilding(FName BuildingId);

	/** 内城民居：这种地形 / 地貌在这个时代的那一行；没有返回 nullptr（退回由调用方做） */
	const FXWMapModelRow* FindHouse(FName TerrainOrFeatureId, int32 Era);

	/** 改良 / 状态用哪一行（取表里最后一行）；没有返回 nullptr */
	const FXWMapModelRow* Find(const TCHAR* Kind, FName Id);

	/** 把 Model 里的 `{Color}` / `{color}` 换成文明色 */
	FString ResolvePath(const FString& Model, const TCHAR* ColorFolder, const TCHAR* ColorSuffix);
}
