// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 地图上的模型对照表（BV-6 起，「城市与边界呈现」）
 * ============================================================================
 *
 * | 项 | 说明 |
 * | --- | --- |
 * | 数据 | `Content/XW/Data/MapModels.csv`，一行一种东西用哪个模型 |
 * | Kind | 区域（Id = 区域英文 id，如 HolySite）/ 改良（Id = 改良 Id）/ 状态（Id = 状态名） |
 * | Building | 只对区域：这个区域里有这栋楼时用这一行；空 = 默认那一行。有楼的行优先，几行都满足时取表里靠后的 |
 * | Model | 相对 `/Game/XW/KayKit/` 的路径；`{Color}` / `{color}` 换成文明色（Blue / blue …）。`Decoration/` 下的模型套装饰材质 |
 * | Scale | 缩放，空 = 1 |
 * | 改完 | `XW.Data.Reload` 重读，下一次刷新标记时生效 |
 *
 * 模型找不到只打警告、那一格退回白膜，不拦开局。
 * ============================================================================
 */

struct FXWMapModelRow
{
	FString Kind;
	FName Id;
	FName Building;
	FString Model;
	float Scale = 1.0f;
};

namespace XWMapModels
{
	/** 全部行（表的顺序）；第一次用时读表 */
	const TArray<FXWMapModelRow>& GetRows();

	/** 区域用哪一行：有对应楼的行优先（表里靠后的优先），没有就用默认行；都没有返回 nullptr */
	const FXWMapModelRow* FindDistrict(FName DistrictId, TFunctionRef<bool(FName)> HasBuilding);

	/** 改良 / 状态用哪一行（取表里最后一行）；没有返回 nullptr */
	const FXWMapModelRow* Find(const TCHAR* Kind, FName Id);

	/** 把 Model 里的 `{Color}` / `{color}` 换成文明色 */
	FString ResolvePath(const FString& Model, const TCHAR* ColorFolder, const TCHAR* ColorSuffix);
}
