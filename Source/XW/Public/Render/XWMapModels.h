// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 地图上的模型对照表（BV-6 起，「城市与边界呈现」；画风重做 G-5 起一格一座主体：区域按档换整座、楼与挂件长在主体上）
 * ============================================================================
 *
 * | 项 | 说明 |
 * | --- | --- |
 * | 数据 | `Content/XW/Data/MapModels.csv`，一行一种东西用哪个模型 |
 * | Kind | District（区域主体，Id = 区域英文 id，Tier 写第几档、Pathway 写神的专属区域）/ CityBody（内城主体，Id = 地形或地貌英文 id，Tier 写人口档 1 起）/ Base（区域的底，Id = 区域英文 id；建了 Hides 写 `Base` 的楼就不画）/ Building（楼，Id = 楼的 Id）/ Path（区域之间的小路，Id = Default；挨着的格也是区域就朝它摆半截，模型沿 three.js 的 +Z 铺）/ Improvement（改良，Id = 改良 Id）/ State（状态） |
 * | Model | 相对 `/Game/XW/` 的路径；`-` = 不单独画（只升档的楼）；`{Color}` / `{color}` 换成文明色（KayKit 的老模型）；`KayKit/Decoration/` 下的套装饰材质 |
 * | Scale | 缩放，空 = 1 |
 * | OffsetX / OffsetY | 只对 Building：在格里的位置（厘米，UE 的 X / Y；格心 0）；挂件建模时已摆好位置，写 0 |
 * | Yaw | District / CityBody / Base / Building：固定朝向（度），空 = 0；three.js 搭的门朝 +Z，写 180 门朝镜头 |
 * | Hides | 只对 Building：建了它就不画这几栋（`;` 隔开，`Base` = 区域的底） |
 * | Tier | Building：建了它区域升到第几档（1 远古、2 古典），Model 不是 `-` 时这一档的主体就用它（神的特色楼）；District：这一行是第几档的主体；CityBody：人口档 |
 * | OnTier | 只对 Building（挂件）：只在区域是这一档时用这一行；同一栋楼可以按档写几行 |
 * | Pathway | 只对 District：神的专属区域的主体（`FDistrict::Pathway`），空 = 通用 |
 * | Lift | 只对 HomeBase、Landmark：台面高（厘米）。HomeBase 上的楼原样摆在台面上；Landmark 整件往上抬这么多 |
 * | HomeBase | 神的地形底座（C3-9）：Id = `HomeBuildSites.csv` 的 Look（Stilt / Monolith / IceHall / Forge / Canopy / Spire）。这一格的楼归这位神的人、又落在他那一行的地形上，就先摆底座、楼抬到台面上 |
 * | Improvement 的 `改良@Look` | 底座地形上的改良变体（C3-9）：先找它，再找「改良+资源」，再找改良本身；Hides 写 `Decor` = 摆了就撤这一格的地貌装饰（模型自带树、山） |
 * | Landmark | 地图上单独的一件（C3-9），每次刷新照世界状态重摆、不随区域层开关隐藏：RootIsland（树根浮空地块，原点在树根中心那格的顶面；有这一行，建图时树根几格的地形画回周围地面的高度）· AdamCage（亚当还关着时摆在树根中心）· Omen（外神征兆那几年摆在落地格）· Volcano / VolcanoActive（整座火山；有 Volcano 这一行，火山格的地形不按山加高、不撒火山口） |
 * | Hides 的 CityBody | 只对王座 Palace 那一行：首都城心不画内城主体（C3-9：整格只画王座之间） |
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
	int32 Tier = -1;          // 见上表；-1 = 没写
	int32 OnTier = -1;        // 挂件只在这一档用；-1 = 每档都用
	FName Pathway;            // District：神的专属区域
	float Lift = 0.0f;        // HomeBase / Landmark：台面高（厘米）
	bool bHidesDecor = false; // Hides 写了 Decor：摆了就撤这一格的地貌装饰
};

namespace XWMapModels
{
	/** 全部行（表的顺序）；第一次用时读表 */
	const TArray<FXWMapModelRow>& GetRows();

	/** 区域主体：这一档、这条途径的那一行；途径没有退回通用，这一档没有往低档找；都没有返回 nullptr */
	const FXWMapModelRow* FindDistrict(FName DistrictId, int32 Tier, FName Pathway);

	/** 楼那一行：区域是 Tier 档时优先 OnTier = Tier 的，其次不限档的；没有返回 nullptr */
	const FXWMapModelRow* FindBuilding(FName BuildingId, int32 Tier = -1);

	/** 内城主体：这种地形 / 地貌、这个人口档的那一行；这一档没有往低档找；没有返回 nullptr（换地形由调用方做） */
	const FXWMapModelRow* FindCityBody(FName TerrainOrFeatureId, int32 PopTier);

	/** 改良 / 状态用哪一行（取表里最后一行）；没有返回 nullptr */
	const FXWMapModelRow* Find(const TCHAR* Kind, FName Id);

	/** 把 Model 里的 `{Color}` / `{color}` 换成文明色 */
	FString ResolvePath(const FString& Model, const TCHAR* ColorFolder, const TCHAR* ColorSuffix);
}
