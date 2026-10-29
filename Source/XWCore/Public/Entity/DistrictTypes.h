// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/TileTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 区域 —— 城市系统的心脏（设计文档 L2-3）
 * ============================================================================
 *
 * 【⭐⭐ 严格对标文明6】
 *   区域清单、放置要求、相邻加成**全部照文明6 的真实规则**，不自拟。
 *   用不上的（机场/太空港/运河/堤坝…）**先全列上不实现**，由设计者决定删哪些。
 *
 *   ⚠️ 2026-08-31 教训：早先只摆了 6 个自拟区域，且给商业中心加了
 *      文明6 根本没有的「必须临河」硬要求（文明6 里河流是给它 +2 金币的
 *      **相邻加成**）。凡是文明6 已有的东西，先查真值再落地。
 *
 * 【完整保留文明6 的复杂度】
 *   区域**占真实地块**、去堆叠、有地形要求、数量受人口限制。
 *   对**单城玩家**来说这是最硬的约束 ——
 *   一座城就那么几格，要哪几个区域是一次痛苦且不可逆的取舍。
 *
 * 【⭐⭐ 区域不只是产出建筑，它是造人的设施】（2026-08-31 用户定）
 *   专家岗是**角色培养**的场所。玩家造哪几个区域，
 *   直接决定他能培养出什么样的非凡者 ——
 *   与「神性不是拿来堆产出的，是拿来造人的」（L2-6）是同一条线。
 *
 * 【⭐ 双轨：普通 / 神迹】（L2-5，2026-08-31 确认「都分」）
 *   区域、建筑、奇观/工程**都**分普通与神迹两轨。
 *
 *       普通轨：生产力 + 金币；无响动；效果常规
 *       神迹轨：额外要神性/信仰；**高响动**；效果强力但会外泄神性
 * ============================================================================
 */

// ⚠️ 句柄的 typedef 都在 Entity/EntityHandles.h —— 见那里对头文件循环的说明。


// ---------------------------------------------------------------------------
// 区域类型 —— 星位图远古的六种（2026-09-26 清场）
// ---------------------------------------------------------------------------
/**
 * ⚠️ 新增只能往下加，不能插在中间 —— 存档里存的是数值。
 *
 * 2026-09-26（ER-6-3 1-b）：旧的文明6 全清单删掉，只留星位图远古用到的六种；
 * 后面时代的区域做到那个时代时按星位图再加。神性回廊一并删除（旧 H-101）。
 * 存档版本随之 20 → 21。
 */
enum class EDistrictType : uint8
{
	/** 市中心。⚠️ 建城时自动存在，不占区域名额 */
	CityCenter = 0,

	// --- 受人口限制的专业区域 ---
	HolySite,             // 圣地 —— 信仰。晋升链的场所（知识：占卜）
	Campus,               // 学院 —— 科技。术式研究（知识：铭文）
	Encampment,           // 英灵殿（原军营）—— 征兵、教官（打造 4d 起搬到工匠区）。⚠️ 不能邻接市中心
	Preserve,             // 保护区 —— 魅力（社会：秘传）

	// --- 不受人口限制的区域 ---
	GovernmentPlaza,      // 政府广场 —— 每文明 1 个（社会：丁役）

	// --- 古典（3d-6，2026-10-20；⚠️ 只能往后加：存档里存的是数值） ---
	Commercial,           // 行会区 —— 金币、商路（行会会馆）
	Harbor,               // 港湾 —— 建在挨着陆地的水格上；水格耕作、下水、商路走水路（船坞）

	// --- 第 4 步 4d（2026-10-20 用户定：工业区提前、和英灵殿拆开） ---
	Workshop,             // 工匠区 —— 打造（铁匠铺 · 精工坊），岗位练打造

	// --- 第一版落地 L2a-5d（2026-10-24 用户定） ---
	Arena,                // 角斗场 —— 宴与竞技：文化、安宁、比武（沙地斗场 · 比武场）

	// --- 第一版落地 L3a-3（2026-10-25 用户定） ---
	BardPlaza,            // 吟游者广场 —— 史诗与歌谣：文化、传颂（吟游诗台）
	EnvoyQuarter,         // 使节区 —— 使节之杖：使节岗位，从有使馆的城出发的人对外、密谕的差事推得更远（第一版落地 L3b-8）

	Num
};

XWCORE_API const TCHAR* GetDistrictTypeName(EDistrictType Type);

/** ⭐ 区域的**英文 id** —— 进步树与内容表里用的那个 */
XWCORE_API const TCHAR* GetDistrictTypeId(EDistrictType Type);

/** 是否占用人口名额（文明6 的「专业区域」） */
XWCORE_API bool IsSpecialtyDistrict(EDistrictType Type);


// ---------------------------------------------------------------------------
// ⭐⭐ 2026-09-22：**建造轨道（`EBuildTrack`）整个删除**
// ---------------------------------------------------------------------------
//
// ⚠️⚠️ 原本区域 / 建筑 / 工程都分**普通轨**与**神迹轨**：神迹轨额外要神性与信仰、
//    高响动、效果强力。⭐ 用户 2026-09-22 定「**现在不要神迹轨了**」。
//
// ⭐ 触发点是一次命名冲突：⚠️ 用户要把**奇观**叫「神迹」，
//    而「神迹轨」占着这个词 —— ⭐⭐ 于是轨道这一层直接取消，
//    「**神迹**」从此专指**奇观**（文明6 的 Wonder）。
//
// ⭐ 连带：`FBuildingDef::FaithCost`（神迹轨的额外信仰成本）一并删除
//    （用户：「不要保留，以后需要再加」）；⚠️ 响动少一个来源（用户：「没关系」）。



// ---------------------------------------------------------------------------
// 放置规则
// ---------------------------------------------------------------------------
/**
 * 一种区域能放在什么样的地块上 —— 照文明6 的真实要求。
 *
 * ⚠️ 用**允许集合**而不是禁止集合：默认什么都不许，逐条放开。
 *    禁止集合在加新地形时会静默地"默认允许"，而那通常不是想要的。
 */
struct FDistrictPlacementRule
{
	/** 允许的地形。空 = 全部陆地允许 */
	TArray<ETerrainType> AllowedTerrains;

	bool bAllowHills = true;

	/** ⚠️ 文明6 里没有任何区域能建在山上 */
	bool bAllowMountains = false;

	/** 水域区域（港口 / 水上乐园） */
	bool bRequiresWater = false;

	/** ⚠️ 必须**邻接城市中心**（水渠、运河） */
	bool bRequiresAdjacentToCityCenter = false;

	/** ⚠️ **不能**邻接城市中心（军营、自然保护区） */
	bool bForbidsAdjacentToCityCenter = false;

	/** 必须靠水源：邻接河流 / 湖泊 / 绿洲 / 山脉（水渠） */
	bool bRequiresWaterSource = false;

	/** 必须邻接陆地（港口要贴着城市中心所在的陆地） */
	bool bRequiresAdjacentLand = false;

	/** 必须建在泛滥平原上（堤坝） */
	bool bRequiresFloodplains = false;

	/** ⭐ 必须邻接开阔水面（海岸/湖泊）—— 文明6 运河 */
	bool bRequiresOpenWater = false;

	/** 只能建在平地上（机场、太空港） */
	bool bRequiresFlat = false;

	/**
	 * ⭐ 每座城只能有一个（文明6 的专业区域规则）。
	 *
	 * ⚠️ 默认 true —— 文明6 里绝大多数区域都是每城一个。
	 *    只有**邻里**和**运河**可以建多个（邻里正是靠数量堆住房的）。
	 */
	bool bOnePerCity = true;

	/** 每个文明只能有一个（政府广场） */
	bool bOnePerCivilization = false;

};


/**
 * ⭐ 建在区域上的一栋楼 —— **只有 id，没有状态**。
 *
 * 【⭐⭐ 2026-09-20 用户定：不要「失效建筑」这种东西】（BD-1-0）
 *
 *   ⚠️⚠️ 早先这里有一个 `bActive` ——「不产出、不给槽位，但照收维护费」，
 *      由神性载量超编制造。⭐ 用户核对文明6 后定：**照文明6 来，去掉失效**。
 *
 *   ⭐ 文明6 里楼不工作只有三种，**没有一种是"失效但还在"**：
 *        被掠夺 → 停产，走生产队列维修（楼还在）
 *        断电   → 只是拿不到通电奖励，基础产出照给（本作无电力，不适用）
 *        破产   → **直接拆掉**（不是失效）
 *
 *   ⚠️⚠️ 2026-09-21：制造失效的那个源头（神性载量超编）**整套已删** ——
 *      ⭐ 于是「楼会不会自己消失」这个问题现在只有一个答案：**不会**。
 *
 *   ⚠️ 所以「这栋楼在不在」现在只有**一个**答案：`HasBuilding`。
 *      ⭐ 原先那个 `HasActiveBuilding` 已随字段一起删除 ——
 *      ⭐⭐ 「在但不算数」这类错**不可能再发生**。
 */
struct FDistrictBuilding
{
	FName Id;

	FDistrictBuilding() = default;
	explicit FDistrictBuilding(FName InId) : Id(InId) {}

	friend bool operator==(const FDistrictBuilding& A, const FDistrictBuilding& B)
	{
		return A.Id == B.Id;
	}
	friend bool operator==(const FDistrictBuilding& A, FName B) { return A.Id == B; }

	friend FArchive& operator<<(FArchive& Ar, FDistrictBuilding& Building)
	{
		// ⚠️ 2026-09-20（BD-1-0）`bActive` 已删 —— 存档状态版本号随之 +1。
		Ar << Building.Id;
		return Ar;
	}
};


// ---------------------------------------------------------------------------
// FDistrict
// ---------------------------------------------------------------------------
struct FDistrict
{
	EDistrictType Type = EDistrictType::CityCenter;

	/** 它占的那一格。⚠️ 一格只能有一个区域 */
	int32 TileIndex = INDEX_NONE;

	FCityHandle City;

	/**
	 * ⭐ 缓存下来的相邻加成。
	 *
	 * ⚠️ 这是**派生数据**，由相邻系统维护。
	 *    缓存的理由：相邻加成的计算要扫一圈邻居，而每回合每座城的每个区域
	 *    都要用到它 —— AI 那边会放大几十倍。
	 *
	 *    但缓存**必须能局部失效**：地块一变就全量重算的话，缓存等于没有。
	 */
	FYields CachedAdjacency;

	/** 缓存是否有效。true 时下次读取会重算 */
	bool bAdjacencyDirty = true;

	/**
	 * 建在这个区域上的建筑。
	 * ⚠️ 带状态 —— 神迹建筑会因神性载量溢出而失效（M3.5）。
	 */
	TArray<FDistrictBuilding> Buildings;

	/** 有没有这栋楼（不管死活）；替换它的神的特色也算（3d-7，`XWBuilding::IsKind`） */
	XWCORE_API bool HasBuilding(FName Id) const;

	FDistrictBuilding* FindBuilding(FName Id)
	{
		return Buildings.FindByPredicate(
			[Id](const FDistrictBuilding& B) { return B.Id == Id; });
	}
	const FDistrictBuilding* FindBuilding(FName Id) const
	{
		return Buildings.FindByPredicate(
			[Id](const FDistrictBuilding& B) { return B.Id == Id; });
	}

	/**
	 * ⭐⭐ 这个区域承载的**途径**。空 = 不是特色区域。
	 *
	 * 2026-08-31 用户定：
	 *   「每个文明有一个特色区域（肯定是神迹的），可以用来携带途径。
	 *    **其他区域的专家并不会对途径产生影响**。」
	 *
	 * 所以只有这一项非空的区域，它的专家岗才影响角色的途径培养；
	 * 其余所有区域的专家只产出。
	 *
	 * ⚠️ 用 FName 而不是枚举 —— 神与途径的内容要到 M6 才定。
	 */
	FName Pathway;

	bool IsUniqueDistrict() const { return !Pathway.IsNone(); }

	/**
	 * 在这个区域当专家的人。
	 * ⚠️ 槽位数由建在上面的建筑提供，见 FBuildingDef::SpecialistSlots。
	 */
	TArray<FPersonHandle> Specialists;

	friend FArchive& operator<<(FArchive& Ar, FDistrict& District)
	{
		uint8 TypeRaw = (uint8)District.Type;
		Ar << TypeRaw;
		if (Ar.IsLoading()) { District.Type = (EDistrictType)TypeRaw; }

		// ⚠️ 2026-09-22：`Track` 已随神迹轨删除 —— 存档状态版本随之 +1。

		Ar << District.TileIndex;
		Ar << District.City;
		Ar << District.Buildings;
		Ar << District.Pathway;
		Ar << District.Specialists;

		// ⚠️ CachedAdjacency 与 bAdjacencyDirty **不进存档** ——
		//    它们是派生数据，读档后重算一次即可。
		//    存了就会出现"存档里的缓存和当时的地图对不上"这种没法查的问题。
		if (Ar.IsLoading())
		{
			District.bAdjacencyDirty = true;
		}

		return Ar;
	}
};


/** 区域系统的规则参数 */
struct FDistrictParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 District 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * 每多少人口允许一个区域。
	 *
	 * ⚠️⚠️ 文明6 是 **每 3 人口 1 个，且向上取整**：
	 *      1~3 人口 → 1 个，4~6 → 2 个，7~9 → 3 个。
	 *
	 *      曾写成向下取整，那会让 1~2 人口的新城**一个区域都建不了**。
	 *      这类"照搬时把取整方向搞反"的错不会报错，只会让节奏整体偏慢一档。
	 */
	int32 PopulationPerDistrict;

	/** 区域必须在城市的这个环数之内。与 WorkRadius 一致 */
	int32 MaxDistanceFromCenter;

	/** 生产队列修复一块已破坏的改良要多少生产力（ER-6-11d d4-c2，用户定一律 20，占位） */
	float ImprovementRepairCost;

	/** 派人修改良开工时付的金币，按改良的档（第一版落地 L2a-5b：40 / 60 / 90，占位） */
	float ImprovementGoldTier1;
	float ImprovementGoldTier2;
	float ImprovementGoldTier3;

	/** 地块经营的期限 = 差事种类的默认回合 × 这个数 */
	int32 TileWorkDeadlineFactor;

	/** 同类改良相邻最多加几次 */
	int32 SameNeighborMaxTimes;

	/** 买东西的价 = 剩余生产力 × 这几个数（玩家介入 A-8c 从代码挪进表；金币 4、信仰 2 照 civilopedia，神性 1 占位） */
	float PurchaseGoldPerProduction;
	float PurchaseFaithPerProduction;
	float PurchaseDivinityPerProduction;
};


/** 为什么放不了 —— UI 要能告诉玩家具体原因，而不是干巴巴一个"不行" */
enum class EDistrictPlacementResult : uint8
{
	Ok = 0,
	InvalidCity,
	InvalidTile,
	TooFarFromCenter,
	NotOwnedByCity,
	TileAlreadyHasDistrict,
	CityAlreadyHasThisDistrict,
	TileIsCityCenter,
	TerrainNotAllowed,
	NeedsWater,
	NeedsAdjacentLand,
	NeedsWaterSource,
	NeedsOpenWater,
	NeedsAdjacentCityCenter,
	ForbiddenNextToCityCenter,
	NeedsFloodplains,
	NeedsFlatTerrain,
	AlreadyHasOnePerCivilization,
	PopulationTooLow,
	TileHasWonder,               // 2026-09-26：这一格是构筑神迹

	Num
};

XWCORE_API const TCHAR* GetPlacementResultName(EDistrictPlacementResult Result);


/** 判定地形时要知道的邻居信息 —— 一次算好传进去，免得规则函数反复扫邻居 */
struct FDistrictNeighborInfo
{
	bool bAdjacentToLand = false;
	bool bAdjacentToCityCenter = false;

	/** 邻接河流 / 湖泊 / 绿洲 / 山脉 —— 文明6 水渠的水源要求 */
	bool bAdjacentToWaterSource = false;

	/**
	 * ⭐ 邻接**开阔水面**（海岸或湖泊）—— 文明6 运河的要求。
	 * ⚠️ 与上面那条不同：河流与绿洲**不算**，运河要接的是船走得了的水。
	 */
	bool bAdjacentToOpenWater = false;
};


namespace XWDistrict
{
	/** 区域数据表 `Districts.csv` 的标签（功能标签与解锁标签 Unlock.*；3d-6、L2a-2） */
	XWCORE_API const TArray<FName>& GetTags(EDistrictType Type);
	/** 区域每回合的维护费（金币；L2a-5a，L4 之前从国库出） */
	XWCORE_API float GetGoldMaintenance(EDistrictType Type);
	/** 这种区域每位专家的产出（L2a-5a 起在表里；空 = 不收专家） */
	XWCORE_API FYields GetSpecialistYields(EDistrictType Type);
	/** 区域自带的基础产出（`Districts.csv` 的 BaseYields；全局的 GetBaseYields 读它） */
	XWCORE_API FYields GetTableBaseYields(EDistrictType Type);
	/** 这种区域的专家对应的星座（学者专长：本国有这种专家，那个星座的星抽进手牌的权重 × `Progress.ScholarWeight`；空 = 不对应。2026-10-26） */
	XWCORE_API FName GetConstellation(EDistrictType Type);

	/** 某种区域的放置规则 —— 照文明6 */
	XWCORE_API const FDistrictPlacementRule& GetPlacementRule(EDistrictType Type);

	/**
	 * ⭐ 这种区域在这条轨道上的基础产出（不含相邻加成）。
	 * ⚠️ 占位数值。
	 */
	XWCORE_API FYields GetBaseYields(EDistrictType Type);

	/** 地形与邻居条件允不允许放这种区域（不管归属、距离、人口、名额） */
	XWCORE_API EDistrictPlacementResult CheckTerrain(EDistrictType Type,
		const FTile& Tile, const FDistrictNeighborInfo& Neighbors);

	/**
	 * ⭐⭐ 这个区域给这块地上的城市多少住房（2026-09-11 补）。
	 *
	 * ⚠️⚠️ 在此之前**区域一律不给住房** —— 住房只算了建筑那一份。
	 *    ⭐ 而邻里在文明6 里是纯住房区域、且**不占人口名额、能建任意多个**：
	 *       两条凑在一起，AI 会为了永远不涨的住房把整片领土铺满邻里，
	 *       ⭐⭐ 改良设施因此一块地都挑不出来。这才是改良链断掉的真因。
	 *
	 * ⭐ 邻里按**地块魅力**给（文明6 真值，2026-09-11 查证）：
	 *    惊艳 6 / 迷人 5 / 一般 4 / 不宜 3 / 恶心 2。
	 * ⏳ 文明6 里水厂再 +2，我们还没有那栋建筑。
	 */
	XWCORE_API float GetDistrictHousing(EDistrictType Type, const FTile& Tile);
}
