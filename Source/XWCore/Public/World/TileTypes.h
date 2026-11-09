// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWId.h"
#include "Hex/HexCoords.h"

/**
 * ============================================================================
 * 地块的类型定义
 * ============================================================================
 *
 * 【enum 与数据表的分工】
 *   - **种类**用 enum：代码要对它 switch、要写规则，数量固定且结构性
 *   - **属性**走数据表：产出、移动消耗、能否建区域 —— 这些是设计师要反复调的数值
 *
 *   所以「什么是沙漠」是 enum，「沙漠产出多少食物」是数据。
 *   对应设计文档架构原则 5「框架优先，内容后填」。
 *
 * 【地块的三层结构】（设计文档 L0-2）
 *   基础地形 × 起伏 × 地貌，三层叠加共同决定一格的产出与通行。
 * ============================================================================
 */


namespace XWSerial
{
	/** enum class 的序列化。底层按 uint8 存，所以枚举值只能往后加，不能插在中间。 */
	template <typename TEnum>
	FORCEINLINE void EnumAsByte(FArchive& Ar, TEnum& Value)
	{
		uint8 Raw = static_cast<uint8>(Value);
		Ar << Raw;
		if (Ar.IsLoading())
		{
			Value = static_cast<TEnum>(Raw);
		}
	}
}


// ---------------------------------------------------------------------------
// 基础地形 —— 按纬度分布（设计文档 L0-2：纬度气候带保留）
// ---------------------------------------------------------------------------
enum class ETerrainType : uint8
{
	Grassland = 0,   // 草原
	Plains,          // 平原
	Desert,          // 沙漠
	Tundra,          // 苔原
	Snow,            // 雪原

	Coast,           // 海岸（浅水）
	Ocean,           // 大洋（深水）
	Lake,            // 湖泊

	Num
};

/** 是否为水域地形 */
inline constexpr bool IsWaterTerrain(ETerrainType Terrain)
{
	return Terrain == ETerrainType::Coast
		|| Terrain == ETerrainType::Ocean
		|| Terrain == ETerrainType::Lake;
}


// ---------------------------------------------------------------------------
// 起伏
// ---------------------------------------------------------------------------
enum class EElevationType : uint8
{
	Flat = 0,        // 平地
	Hills,           // 丘陵
	Mountains,       // 山脉（不可通行，但给相邻加成）

	Num
};


// ---------------------------------------------------------------------------
// 地貌 —— 叠在基础地形之上，部分可被移除
// ---------------------------------------------------------------------------
enum class EFeatureType : uint8
{
	None = 0,
	Forest,          // 森林
	Rainforest,      // 雨林
	Marsh,           // 沼泽
	Oasis,           // 绿洲
	Ice,             // 冰
	Floodplains,     // 泛滥平原
	Reef,            // 礁石

	// ------------------------------------------------------------------
	// ⬇ 2026-09-24（ER-1-6）追加，对照 civilopedia「环境效应」页
	// ------------------------------------------------------------------

	/** 火山：长在山脉格上。休眠火山与山脉相同；⚠️ 本作没有灾害系统，不喷发 */
	Volcano,

	/** 火山土：火山旁的土地。civilopedia 原值无固定产出（额外产出来自喷发） */
	VolcanicSoil,

	/** 地热裂缝：无法清除，科技 +1；地热发电厂必须建在上面 */
	GeothermalFissure,

	// ------------------------------------------------------------------
	// ⬇ 世界观地貌的扩展点（设计文档 L0-2）
	//   污染地带 / 神性溢出区 / 旧日遗骸 等，等具体内容设计完后追加到这里。
	//   ⚠️ 新增只能往下加，不能插在中间 —— 存档里存的是数值。
	// ------------------------------------------------------------------

	Num
};


// ---------------------------------------------------------------------------
// 地块变更的类型标志
// ---------------------------------------------------------------------------
/**
 * 订阅者只关心自己在乎的那几位。
 *
 * 例：相邻加成的缓存只订阅 Terrain | Elevation | Feature | Resource | Landmark，
 *     改良与道路的变化根本不会吵醒它。
 *
 * 这是设计文档架构原则 1「地图是活的」的实现基座。
 */
enum class ETileChangeFlags : uint32
{
	None         = 0,

	Terrain      = 1 << 0,
	Elevation    = 1 << 1,
	Feature      = 1 << 2,
	Resource     = 1 << 3,
	River        = 1 << 4,
	Improvement  = 1 << 5,
	Landmark     = 1 << 6,
	// 1 << 7 曾是 Appeal（魅力），第一版落地 L2a-5a 删了
	/**
	 * ⚠️ 1 << 8 曾是 Ownership，2026-09-10 废除。
	 *    地块归属的真相在 FCity::OwnedTiles / FCityRegistry::GetTileOwner，
	 *    FTile 上不再存归属，这个通知位已经没有来源。
	 *    ⭐ 保留不复用 —— Road 占 1 << 9，下一个新标志从 1 << 10 起。
	 */

	/** ⭐ 道路（M5.3）—— 商人往返踩出来的，会降低通行消耗 */
	Road         = 1 << 9,

	/**
	 * 影响相邻加成计算的全部变更（区域相邻加成缓存订阅这一组）。
	 *
	 * ⚠️⚠️ `Improvement` 是 2026-09-11 补进来的：⭐ 工业区吃「每 2 座矿山/采石场 +1 生产力」，
	 *    ⚠️ 而这一组原先**不含改良** —— 于是新建一座矿山不会把相邻缓存标脏，
	 *    ⭐⭐ 加成要等到别的原因碰巧刷新缓存时才补上，中间那段时间它就是不生效。
	 *    ⚠️ 这个漏洞此前**看不出来**：矿山相邻源当时根本没实现，计数恒为 0。
	 */
	AffectsAdjacency = Terrain | Elevation | Feature | Resource | Improvement
		| Landmark | River,

	/** 影响通行与寻路的变更 */
	AffectsMovement  = Terrain | Elevation | Feature | Improvement | Road,

	All = 0xFFFFFFFF
};
ENUM_CLASS_FLAGS(ETileChangeFlags);


// ---------------------------------------------------------------------------
// FTile —— 一个地块
// ---------------------------------------------------------------------------
/** 地形 / 起伏 / 地貌的中文名（数据表里填这个，2026-09-26 ER-6-10D）。三种名字互不重名 */
XWCORE_API const TCHAR* GetTerrainName(ETerrainType Terrain);
XWCORE_API const TCHAR* GetTerrainId(ETerrainType Terrain);   // 英文 Id（日语版 T-1a）
XWCORE_API const TCHAR* GetElevationName(EElevationType Elevation);
XWCORE_API const TCHAR* GetElevationId(EElevationType Elevation);   // 英文 Id（日语版 T-1a）
XWCORE_API const TCHAR* GetFeatureName(EFeatureType Feature);
XWCORE_API const TCHAR* GetFeatureId(EFeatureType Feature);   // 英文 Id（日语版 T-1a）

/**
 * 【布局：AoS，不是 SoA】
 *   中图 4500 格 × 12 字节 ≈ 54KB，整张地图能塞进 L2 缓存，
 *   AoS 的代码简单得多而性能完全够。
 *   ⚠️ 早期方案曾定 SoA，已推翻。等 M6 做 AI 时若真测出瓶颈再拆热字段。
 *
 * 【河流是边属性】
 *   RiverEdges 的低 6 位对应 EHexDirection 的 6 个方向。
 *   一条边被两格共享，所以 FWorldMap::SetRiverOnEdge() 会同时写两侧，
 *   保证读取时不必去问邻居。
 */
struct FTile
{
	// --- 三层结构（4 字节） -------------------------------------------
	ETerrainType   Terrain    = ETerrainType::Ocean;
	EElevationType Elevation  = EElevationType::Flat;
	EFeatureType   Feature    = EFeatureType::None;

	/** 河流：低 6 位对应 6 个方向的边 */
	uint8          RiverEdges = 0;

	// --- 派生属性（2 字节） -------------------------------------------
	/**
	 * ⭐ 道路（M5.3）。
	 *
	 * ⚠️ 借用原来的 padding 字节，**不加宽 FTile** ——
	 *    地块结构体会被复制上万份，多一个字节就是几十 KB。
	 *
	 * ⭐ 道路是**贸易的副产品**（L3-1）：商人往返踩出来的，
	 *    不是单独去修的。
	 */
	uint8          bHasRoad   : 1 = 0;

	/**
	 * 改良「已破坏」（ER-6-11d d4-c，怪物劫掠）：改良还在，但按没有改良算（产出、住房、奇珍、相邻、魅力、入库、灵感）；
	 * 修一次恢复。和道路挤一个字节（`FTile` 不加宽）；存档按位打包，旧存档这一位是 0。
	 */
	uint8          bImprovementPillaged : 1 = 0;

	/**
	 * 隐藏带子（2.0 落地 B8c / B2-7）：地图南边多生成的几行，神迹战（以后神战星空层）在这里打。
	 * `bArena` = 这一格在带子里（不画、不进大地图的视野与挑格）；`bVoid` = 深渊（谁都走不进，飞的也不行）。也挤在这一个字节里，不加宽
	 */
	uint8          bArena : 1 = 0;
	uint8          bVoid  : 1 = 0;

	// --- 内容引用（6 字节） ------------------------------------------
	FResourceId    Resource;
	FImprovementId Improvement;
	FLandmarkId    Landmark;

	// ⚠️⚠️ 这里**不存归属**。
	//   地块属于哪座城的唯一真相是 FCity::OwnedTiles（正向）
	//   与 FCityRegistry::GetTileOwner（反向，TMap，O(1)）；
	//   文明级归属再由城市取 FCity::Civilization。
	//
	//   2026-09-10 删掉了原来那对 OwnerCivilization / OwnerCity ——
	//   它们从未被任何系统写入过，留着只会诱导出第二份说法不一的真相。

	bool IsWater() const { return IsWaterTerrain(Terrain); }

	/** 起作用的改良：被破坏了就当没有（占地判断仍看 `Improvement`） */
	FImprovementId GetWorkingImprovement() const { return bImprovementPillaged ? FImprovementId() : Improvement; }

	/** 该方向的边上是否有河 */
	bool HasRiverOnEdge(EHexDirection Direction) const
	{
		return (RiverEdges & (1u << static_cast<uint8>(Direction))) != 0;
	}

	/** 是否临河（任意一条边上有河） */
	bool IsAdjacentToRiver() const { return RiverEdges != 0; }

	friend FArchive& operator<<(FArchive& Ar, FTile& Tile)
	{
		// 逐字段序列化，不做整体 memcpy ——
		// 后者虽快，但字段一改存档就悄悄错位，代价太大。
		XWSerial::EnumAsByte(Ar, Tile.Terrain);
		XWSerial::EnumAsByte(Ar, Tile.Elevation);
		XWSerial::EnumAsByte(Ar, Tile.Feature);
		Ar << Tile.RiverEdges;
		// 道路与「改良已破坏」按位打包成一个字节（d4-c；旧存档只有道路那一位）
		uint8 Flags = (uint8)((Tile.bHasRoad ? 1 : 0) | (Tile.bImprovementPillaged ? 2 : 0) | (Tile.bArena ? 4 : 0) | (Tile.bVoid ? 8 : 0));
		Ar << Flags;
		if (Ar.IsLoading())
		{
			Tile.bHasRoad = (Flags & 1) ? 1 : 0;
			Tile.bImprovementPillaged = (Flags & 2) ? 1 : 0;
			Tile.bArena = (Flags & 4) ? 1 : 0;
			Tile.bVoid = (Flags & 8) ? 1 : 0;
		}
		Ar << Tile.Resource;
		Ar << Tile.Improvement;
		Ar << Tile.Landmark;
		return Ar;
	}
};

static_assert(sizeof(FTile) <= 12, "FTile grew. It is the hottest data structure on the map; growth directly destroys the cache advantage.");


// ---------------------------------------------------------------------------
// 高度层与坡（2026-09-26，ER-6-8 6-a）
// ---------------------------------------------------------------------------
/**
 * 一格的高度层与坡 —— 地图生成时定死，之后不变。
 *
 * 【为什么不放进 FTile】FTile 会被各文明的认知地图整格复制，而高度层只有寻路（走真实地图）
 *   与渲染要读；放进去白白把全图最热的结构撑大。存在 `FWorldMap` 的平行数组里。
 *
 * 【规则】用户 2026-09-26 定：有高低差的地方不能直接走，得走坡。
 *   同层照常走；差一层只能走坡（坡格的低边朝向那一格）；差两层以上是断崖。
 *   水面算 -1 层。
 */
struct FTileTerrace
{
	static constexpr uint8 NoSlope = 0xFF;

	/** 高度层：水 -1，陆地 0 ~ 最高层数 */
	int8 Tier = -1;

	/** 坡的低边朝哪个方向（EHexDirection）；NoSlope = 不是坡 */
	uint8 SlopeDir = NoSlope;

	/** 孤台：四周全是断崖、补坡也接不上的小块平台，按山处理（不可达，出生与建城选址排除） */
	uint8 bStranded = 0;

	/** 离最近陆地几格（陆地 0；水格按六边形格距，封顶 255）—— 近海涉水用（2026-09-26，6-d） */
	uint8 LandDistance = 0;

	bool HasSlope() const { return SlopeDir != NoSlope; }

	/**
	 * 从 From 走到相邻的 To（方向 FromToDir），高低差上过不过得去 —— 不看地形消耗、山、水能不能走。
	 *
	 *   同层 → 能；差一层 → 高的那格是坡、且坡的低边正朝着矮的那格才能；差两层以上 → 断崖。
	 *   水面 -1 层：水与水之间、水与 0 层陆地（海滩）之间能走，更高的岸是断崖。
	 */
	static bool CanStep(const FTileTerrace& From, const FTileTerrace& To, uint8 FromToDir)
	{
		if (From.Tier < 0 || To.Tier < 0) { return From.Tier <= 0 && To.Tier <= 0; }

		const int32 Diff = To.Tier - From.Tier;
		if (Diff == 0) { return true; }

		const uint8 Back = static_cast<uint8>((FromToDir + 3) % 6);
		if (Diff == 1)  { return To.SlopeDir == Back; }       // 上坡：高的那格的低边朝着我
		if (Diff == -1) { return From.SlopeDir == FromToDir; } // 下坡：脚下是坡，低边朝着要去的那格
		return false;
	}

	friend FArchive& operator<<(FArchive& Ar, FTileTerrace& T)
	{
		Ar << T.Tier;
		Ar << T.SlopeDir;
		Ar << T.bStranded;
		Ar << T.LandDistance;
		return Ar;
	}
};
