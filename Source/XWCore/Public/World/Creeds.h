// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
class FEntityRegistry;

/**
 * 万神殿信条（ER-6-11f，规格 04「万神殿信条」，数据在 `Content/XW/Data/PantheonCreeds.csv`）。
 *
 * 九位神各一棵树，每棵七层、每层三选一（A 产出 / B 城市 / C 信仰）。一个文明只能点自己那位神的树，
 * 每层选定就不能换。层 1：点亮契约神启（`Extra.Covenant`）且国库信仰 ≥ 20（不扣）；
 * 层 2~7：本文明曾经有人达到初阶 … 准神（`FCivilization::PeakRank`，人死了也不掉）。代码里叫 Creed —— `Pantheon` 这个名字是星空谱的。
 */

enum class ECreedDirection : uint8 { Output = 0, City, Faith, Num };   // A 产出 · B 城市 · C 信仰

XWCORE_API const TCHAR* GetCreedDirectionName(ECreedDirection Direction);
XWCORE_API const TCHAR* GetCreedDirectionId(ECreedDirection Direction);   // 英文 Id（日语版 T-1a）

/** 一条信条（CSV 一行） */
struct FCreedDef
{
	FName Id;

	/** 属于哪位神：途径 Id（`XWPantheonContent::GetPathways`） */
	FName Pathway;

	/** 层 1~7 */
	int32 Layer = 1;

	ECreedDirection Direction = ECreedDirection::Output;
	FString Name;

	/** 效果说明（给人看） */
	FString Description;

	/** 效果与数值（CSV 的 Effect / Value 列，`|` 分隔可写多个，个数相等；空 = 还没接） */
	TArray<FName> Effects;
	TArray<float> Values;
};

/** 选信条失败的原因 */
enum class ECreedResult : uint8
{
	Ok = 0,
	NoCivilization,
	NoGod,             // 文明没有主神
	UnknownCreed,
	WrongGod,          // 不是本文明那位神的树
	NoCovenant,        // 层 1：还没点亮契约神启
	NotEnoughFaith,    // 层 1：国库信仰不到 20
	RankNotReached,    // 层 2~7：本文明现在没人到对应序列
	AlreadyChosen,     // 这一层已经选过（选定不能换）

	Num
};

XWCORE_API const TCHAR* GetCreedResultName(ECreedResult Result);

namespace XWCreeds
{
	/** 层数 */
	constexpr int32 LayerCount = 7;

	/** 层 1 要的国库信仰（不扣） */
	constexpr float FirstLayerFaith = 20.0f;

	XWCORE_API const TArray<FCreedDef>& GetAll();

	/** 按 Id 或名字找 */
	XWCORE_API const FCreedDef* Find(FName IdOrName);

	/** 本文明那位神的途径；没有返回 NAME_None */
	XWCORE_API FName GetPathwayOf(const FXWWorld& World, FCivilizationHandle Civ);

	/** 这一层解锁了吗（不看选没选）；没解锁时 OutWhy 写原因 */
	XWCORE_API bool IsLayerUnlocked(const FXWWorld& World, FCivilizationHandle Civ, int32 Layer, ECreedResult* OutWhy = nullptr);

	/** 本文明这一层已选的信条；没选 → nullptr */
	XWCORE_API const FCreedDef* GetChosen(const FXWWorld& World, FCivilizationHandle Civ, int32 Layer);

	XWCORE_API ECreedResult CanChoose(const FXWWorld& World, FCivilizationHandle Civ, FName Creed);

	/** 选定（记进 `FCivilization::Creeds`，不能再换） */
	XWCORE_API ECreedResult Choose(FXWWorld& World, FCivilizationHandle Civ, FName Creed);

	/**
	 * 本文明已选信条里带这个效果的数值之和（f-b）；没选到 → 0。
	 * 效果名（CSV 的 Effect 列）：
	 *   A 产出：HolySiteFaith 有圣地的城 +信仰 · CapitalCulture 首都 +文化 · WaterTileFood 有人干活的海岸 / 湖泊格 +食物 ·
	 *           TradeRouteGold 每条商路 +金币 · MineQuarryProduction 有人干活的完好矿山 / 采石场 +生产力 · CityFood 每城 +食物 ·
	 *           GrowthFoodPercent 人口增长所需食物 ±% · CampusScience 有学院的城 +科技 · CapitalAllYields 首都六项产出各 + ·
	 *           CityCulture 每城 +文化 · CityProduction 每城 +生产力 · WaterCityFood 临水的城 +食物 ·
	 *           PlainsGrasslandProduction 有人干活的平原 / 草原格 +生产力 · PersonMovement 本文明的人回合开始移动力 +（水上也加）
	 *   B 城市：CitySerenity 每城安宁度 + · CapitalSerenity 首都安宁度 + · CityIdentity 每城的人对本国认同每年 + ·
	 *           WaterCityHousing 临水（市中心挨着海岸 / 湖泊 / 河流）的城住房 + · CityHousing 每城住房 + ·
	 *           BorderCulturePercent 城界扩张所需文化 ±% · EngagedRecoveryBonus 交战期间城的恢复上限 + ·
	 *           RepairCostPercent 修复改良的生产力 ±% · WallReductionBonus 城墙减伤 +N 个百分点（只对本来有城墙的城） ·
	 *           HolySiteSerenity 有圣地的城安宁度 + · WaterCitySerenity 临水的城安宁度 + · BuildingCostPercent 建筑入队时的生产力 ±%
	 *   C 信仰：PreachPercent 本文明的人布道 ±% · KeepPercent 本文明的人守信 ±% · PreachKeepPercent 两者都 ±% ·
	 *           OwnPassiveWeight 本国城被动传播权重 + · WaterCityPassiveWeight 临水的本国城权重 + · PassiveRadiusBonus 本国城被动传播半径 + ·
	 *           OwnGodPassiveChancePercent 本国城受压、压力最大的是本国神时几率 ±% · MissionTurnsDelta 本文明的人传教回合 ± ·
	 *           PreachKeepProgress 本文明的人传教被打断不清零（> 0 即生效） · WaterCityPassiveRadius 临水的本国城被动传播半径 +
	 */
	XWCORE_API float GetEffect(const FXWWorld& World, FCivilizationHandle Civ, FName Effect);   // ⭐ 同名的神令效果也并进来（神令登记的额外来源，玩家介入 E-3a；解耦 J8）
	XWCORE_API float GetEffect(const FEntityRegistry& Entities, FCivilizationHandle Civ, FName Effect);   // 没有 World 的地方（生产队列）：只有信条，不含神令
	/** 这个效果名信条认不认（神令表复用信条的效果名时用来校验） */
	XWCORE_API bool IsKnownEffect(FName Effect);

	/**
	 * 同名效果的额外来源（解耦 J8）：`GetEffect(World, …)` = 信条自己的 + 各登记来源之和。
	 * 神令在 `Decrees.cpp` 用 `FXWCreedEffectSourceRegistrar` 登记，信条不回头调神令
	 */
	using FEffectSource = float (*)(const FXWWorld& World, FCivilizationHandle Civ, FName Effect);
	XWCORE_API void AddEffectSource(FEffectSource Source);
}

/** 在 .cpp 里用：`static FXWCreedEffectSourceRegistrar GSource(&GetEffect);` */
struct XWCORE_API FXWCreedEffectSourceRegistrar
{
	explicit FXWCreedEffectSourceRegistrar(XWCreeds::FEffectSource Source) { XWCreeds::AddEffectSource(Source); }
};
