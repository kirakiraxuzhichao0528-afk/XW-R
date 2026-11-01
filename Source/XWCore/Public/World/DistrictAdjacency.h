// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityHandles.h"

class FDistrictRegistry;
class FHexGrid;
class FWorldMap;

/**
 * ============================================================================
 * 区域的相邻加成 —— 严格照文明6
 * ============================================================================
 *
 * 【⭐ 文明6 的每一条相邻规则都是同一个形状】
 *
 *       每邻接 N 个【某种东西】  →  +X 【某种产出】
 *
 *   所以数据结构就照这个形状来，而不是给每种区域写一个 switch。
 *   改平衡和加新区域都只是改表，不动代码 ——
 *   与占位资源表、占位产出表同一套做法。
 *
 * 【⚠️ 相邻只算第 1 环的 6 格】
 *   这是文明6 的规则。别顺手扩大到 2 环 —— 那会让所有数值失去意义。
 *   本作另加一条：和区域那一格高度层差两层以上（断崖）的邻格不算（用户 2026-10-02 定）。
 *
 * 【规则表在数据里】`Content/XW/Data/DistrictAdjacency.csv`（2026-10-02 起，原来写死在代码里）。
 *
 * 【⚠️ 「每 2 个」是向下取整】
 *   3 个邻接区域给 +1，不是 +1.5。文明6 就是这么算的，
 *   而浮点累加很容易在这里悄悄给出 1.5。
 *
 * 【⏳ 有些相邻源现在还不存在】
 *   自然奇观、地热裂缝、奇观、海洋资源、矿场/采石场 ——
 *   地图生成里都还没有。这些规则**先写进表但不生效**（计数恒为 0），
 *   等 M6 补上自然奇观、M5.2 补上改良设施之后自动开始工作。
 *
 *   ⭐ 数据驱动的好处正在这里：内容补齐时不用回头改代码。
 * ============================================================================
 */

/** 相邻加成的来源 */
enum class EAdjacencySource : uint8
{
	/** 邻接的山脉 */
	Mountain = 0,

	/** 邻接的森林 */
	Woods,

	/** 邻接的雨林 */
	Rainforest,

	/** 邻接的礁石 */
	Reef,

	/**
	 * ⚠️ 河流是**这个区域自己那一格临不临河**，不是数邻居。
	 *    计数结果只会是 0 或 1。
	 */
	River,

	/** 邻接的任意区域（含城市中心） */
	AnyDistrict,

	/** 邻接的城市中心 */
	CityCenterDistrict,

	/** 邻接的港口 */
	HarborDistrict,

	/** 邻接的水利设施区域（水渠 / 堤坝 / 运河）—— 工业区吃这个 */
	WaterInfrastructureDistrict,

	/** 邻接的政府广场（文明6：使相邻区域的相邻加成 +1；2026-10-02） */
	GovernmentPlazaDistrict,

	/** 邻接的某一种神迹（规则的 `Landmark` 写神迹 Id，如大堡礁型的白骸礁；按格算；2026-10-02） */
	SpecificLandmark,

	/** 邻接的神迹（任意一种，按格算 —— 一个多格神迹挨着几格算几个；2026-10-02 起生效） */
	NaturalWonder,

	/** 邻接的地热裂缝（地貌；2026-10-02 起计数，地图生成里还不放） */
	GeothermalFissure,

	// --- ⏳ 以下相邻源在当前地图里还不存在，计数恒为 0 ---

	/** ⏳ 奇观（M3.4 的建造队列之后才有） */
	Wonder,

	/** ⏳ 海洋资源（资源表还是占位的） */
	SeaResource,

	/** ⏳ 矿场或采石场（改良设施在 M5.2） */
	MineOrQuarry,

	/** 邻接的角斗场（第一版落地 L3a-3：吟游者广场照文明6 剧院广场挨娱乐区 +2） */
	ArenaDistrict,

	// --- 神的专属区域（2026-11-01；⚠️ 只能往后加） ---
	/** 邻接的水格：海岸、湖（深潮圣所、沉梦海湾；大洋不算） */
	Water,
	/** 邻接的沼泽（毒蛇林） */
	Marsh,
	/** 邻接的没有改良的平原、苔原（风猎场；被破坏的改良也算有改良） */
	OpenPlains,

	Num
};

XWCORE_API const TCHAR* GetAdjacencySourceName(EAdjacencySource Source);
XWCORE_API const TCHAR* GetAdjacencySourceId(EAdjacencySource Source);   // 英文 Id（日语版 T-1a）

/** 这种相邻源当前有没有内容支撑。false 的会被跳过，且面板上应当标注 */
XWCORE_API bool IsAdjacencySourceImplemented(EAdjacencySource Source);


/** 一条相邻规则：每 PerCount 个 Source → +Amount 的 Yield */
struct FAdjacencyRule
{
	EAdjacencySource Source = EAdjacencySource::Mountain;
	EYieldType Yield = EYieldType::Food;
	float Amount = 1.0f;

	/** 只给 `SpecificLandmark` 用：神迹 Id */
	FName Landmark;

	/** 每几个算一次。⚠️ 向下取整 —— 3 个「每2个+1」的源给 +1，不是 +1.5 */
	int32 PerCount = 1;

	/** 只给这条途径的专属区域（`Pathway` 列，神的专属区域）；空 = 这种区域都给 */
	FName Pathway;

	FAdjacencyRule() = default;
	FAdjacencyRule(EAdjacencySource InSource, EYieldType InYield,
		float InAmount, int32 InPerCount = 1)
		: Source(InSource), Yield(InYield), Amount(InAmount), PerCount(InPerCount) {}
};


/** 一条规则算出来的明细 —— ⭐ 面板要能展开看「这 +3 是从哪来的」 */
struct FAdjacencyBreakdownEntry
{
	EAdjacencySource Source = EAdjacencySource::Mountain;
	EYieldType Yield = EYieldType::Food;

	/** 数到了几个源 */
	int32 Count = 0;

	/** 实际加了多少 */
	float Amount = 0.0f;
};


namespace XWAdjacency
{
	/** 某种区域的相邻规则表 —— 照文明6 */
	XWCORE_API TArrayView<const FAdjacencyRule> GetRules(EDistrictType Type);

	/**
	 * 数一数这个区域周围有几个某种相邻源。
	 *
	 * ⚠️ 只看第 1 环。⏳ 未实现的源恒返回 0。
	 */
	XWCORE_API int32 CountSource(EAdjacencySource Source, int32 DistrictTile,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictRegistry& Districts, FName Landmark = NAME_None);

	/**
	 * 算出一个区域的相邻加成。
	 *
	 * ⚠️ 这是**全量重算**，不走缓存。走缓存的是下面的 `Get`。
	 *    测试会拿它与缓存值对照 —— 两者必须永远一致。
	 *
	 * @param OutBreakdown 可空。非空时填入逐条明细，供面板展开
	 */
	XWCORE_API FYields Compute(const FDistrict& District,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictRegistry& Districts,
		TArray<FAdjacencyBreakdownEntry>* OutBreakdown = nullptr);

	/**
	 * ⭐ 取一个区域的相邻加成 —— **走缓存**（解耦 J4 从 `FDistrictRegistry` 搬来）。
	 *
	 * 缓存脏了才重算。这是整个区域系统里唯一的热点：
	 * 每回合每座城的每个区域都要用到它，AI 那边还会放大几十倍。
	 * 缓存与脏标记存在 `FDistrict` 上，标脏由登记表管（`InvalidateAdjacencyNear` 等）。
	 */
	XWCORE_API const FYields& Get(FDistrictRegistry& Districts, FDistrictHandle Handle,
		const FWorldMap& Map, const FHexGrid& Grid);
}
