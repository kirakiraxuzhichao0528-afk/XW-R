// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/TileTypes.h"

class FWorldMap;

/**
 * ============================================================================
 * 移动规则
 * ============================================================================
 *
 * 【为什么单独成一层】
 *   寻路、移动执行、AI 的可达性评估、UI 的移动范围显示，全都要问同一个问题：
 *   "从这格走到那格要多少移动力"。
 *   若各处各写一份，迟早会出现"寻路说走得到，实际走不到"这类分歧。
 *
 * 【数值是可调的，规则结构是固定的】
 *   具体消耗数字沿用文明6 的量级，属于平衡参数。
 *   但"起伏定基础消耗、地貌叠加、山脉与水域不可通行"这个结构是规则。
 * ============================================================================
 */

/** 不可通行的标记值 */
inline constexpr float XW_ImpassableCost = -1.0f;

/**
 * 移动消耗的可调参数。
 * 与地图生成参数同一思路：结构写死在代码里，数值放出来给设计者调。
 */
struct FMovementCostParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Movement 段（ER-6-10D D-6），这里只有字段与说明；能否下水 / 飞行 / 涉水是按人算的开关，默认值留在这里

	// --- 起伏定基础消耗 ---
	float FlatCost;
	float HillsCost;
	/** 山脉不可通行 */

	// --- 地貌 ---
	//
	// ⚠️⚠️ **不与起伏相加，取两者的最大值**（2026-09-10 修正）。
	//
	//   原实现是相加：丘陵(2) + 森林(1) = 3。⭐ 而文明6 里
	//   「林地丘陵」就是 2 —— 地貌与起伏**不叠加**，谁贵算谁。
	//   决策记录写的是「移动力与地形移动消耗：沿用文明6」，所以相加是偏差。
	//
	//   ⚠️ 后果不只是数字：移动力上限 2.0 时，3 点的格子**单步就超预算**，
	//      要靠「至少能走一格」那条兜底规则才过得去（见 XWMovement::MovePersonTo）。
	//
	// ⚠️ 名字从 XxxExtraCost 改成 XxxCost：现在是**绝对消耗**不是增量。
	float ForestCost;
	float RainforestCost;
	float MarshCost;
	/**
	 * ⭐⭐ 渡河的额外消耗（2026-09-11 定，文明6 真值）。
	 *
	 * ⚠️⚠️ 这里原先写着「文明6 的规则是**渡河耗尽全部剩余移动力**」——
	 *    ⭐ **那句话是错的，那是文明5**。上网查证后的文明6 真规则是：
	 *       **渡河 = 2 移动力 + 目标格本身的消耗**。
	 *    ⚠️ 值也从占位的 1 改成了 2。
	 *
	 * ⭐ 有路就不走这一条，走 `RoadRiverCrossingCost`（见下）。
	 */
	float RiverCrossingExtraCost;

	/**
	 * ⭐ 有道路的格子的通行消耗（M5.3）。
	 *
	 * ⚠️ 它**覆盖**地形消耗，不是打折 —— 文明6 里道路给的是固定低消耗。
	 *    打折的话"在山里修路"会比"在平地修路"省得多，反了。
	 *
	 * ⭐ 道路是**贸易的副产品**（L3-1），不是单独去修的。
	 *
	 * ⚠️⚠️ 2026-09-11 起**按时代分档**（文明6 真数据），由
	 *    `XWMovement::GetMovementParamsFor` 按这个人的文明时代填 ——
	 *    ⭐ 默认值是**古代道路**，不再是一上来就给现代路面。
	 */
	float RoadCost;

	/**
	 * ⭐⭐ **沿路渡河**的总消耗 —— 桥（2026-09-11，文明6 真数据）。
	 *
	 * ```
	 * 古代道路   渡河 3   ⚠️ 没有桥，路修到河边就到头了
	 * 古典道路   渡河 1   ⭐ **加桥** —— 道路升级真正值钱的那一档
	 * ```
	 *
	 * ⭐ 这是「道路升级」在本作里唯一有分量的效果：
	 *    ⚠️ 单格消耗从 1 降到 0.75 再到 0.5，在移动力只有 2 的尺度上几乎看不出来；
	 *    ⭐⭐ 而**桥把渡河从 3 降到 1**，是实打实的地形解锁。
	 */
	float RoadRiverCrossingCost;

	/**
	 * 路随时代升级（内容审核第 9 批，用户 11-12 定）：路的级就是世界时代，时代一到全世界已有的路一起升。
	 * 每个时代（远古 · 古典 · 蒸汽 · 众神）一格的进格消耗与沿路过河（桥）的消耗；桥那一列 < 0 = 这一级没有桥（土路）。
	 * `XWMovement::ApplyRoadEra` 按时代填上面的 `RoadCost`、`RoadRiverCrossingCost` 与 `bRoadBridge`
	 */
	float RoadCostByEra[4] = { 1.0f, 1.0f, 0.75f, 0.5f };
	float RoadBridgeCostByEra[4] = { -1.0f, 3.0f, 2.25f, 1.5f };

	/** 路上有没有桥（古典起）：没有桥时沿路过河照没路算 */
	bool bRoadBridge = true;

	/** 吞舟渊（带「卷走」的天然神迹，内容审核第 9 批）放不放进去：人放（站得上那片海才走得到），怪物不放；进去的人由 `XWAbyss::SweepIfAbyss` 卷走 */
	bool bAbyssEnterable = false;

	/**
	 * 水域是否可通行。
	 * ⏳ M1 只有陆上活动，海军单位是后面的事。届时这里会变成按单位类型判断。
	 */
	bool bWaterPassable = false;

	/**
	 * ⭐⭐ **飞行**（M6.5，用户定：丙 = 无视地形消耗 + 能跨水域）。
	 *
	 * ⭐ 天使长出翅膀就能飞（`Rank >= Angel`）——
	 *    ⚠️ 这是这一步唯一伸进 **M1 移动层**的地方。
	 *
	 * ```
	 * 无视地形消耗  →  一律按 FlatCost 走（森林/雨林/沼泽/丘陵都不加）
	 * 能跨水域      →  水面不再是墙
	 * ⭐ 山脉        →  也能过（下面有说明）
	 * ```
	 *
	 * ⚠️⚠️ **山脉这一条是我推的，不是用户明说的。**
	 *    ⭐ 用户说的是"无视地形消耗 + 能跨水域"；而山脉与水域一样是
	 *       **不可通行**（不是高消耗），⚠️ 一个能飞过海却飞不过山的天使很怪。
	 *    ⭐ 所以按同一条逻辑放开了 —— ⏳ 若不是这个意思，改这里一行即可。
	 *
	 * ⚠️ 渡河消耗对飞行也不适用 —— 它压根没沾地。
	 */
	bool bFlying = false;

	/**
	 * 航海（星「航海」`Star.ShallowsSailor` 的能力 `CoastalWading`；2.0 落地 B2，用户 11-08 定：「开了近海航行应该是可以在海域畅行无阻的」）：
	 * 所有水格（近海、深海、湖）都能走，每格和平地一样；结冰的水格（地貌冰）照旧走不了。
	 * 原来的「离陆地 3 格内」「进水那步用光移动力」「回合开始在水上只有 1」都删了。
	 * ⚠️ 由 `XWMovement::GetMovementParamsFor` 按文明解锁填（船坞熟手、跑商路的商人没点亮也算）；`MovementParams`（无主之人用）恒为 false
	 */
	bool bCoastalWading = false;

	/**
	 * 攀岩（第一版落地 L2a-3，星「攀崖者」的能力 `Cliffclimb`）：能跨高差一层、没有坡的断崖；
	 * 跨这一步用光本回合剩下的移动力（寻路把它当本回合的终点，和进水格同一个写法）。高差两层以上、孤台照旧过不去。
	 * ⚠️ 由 `XWMovement::GetMovementParamsFor` 等按文明解锁填；`MovementParams` 恒为 false
	 */
	bool bClimbing = false;

	// --- 各神的地形特色（2.0 落地 B2-12；`XWHomeTerrain::FillMovement` 按人的国主信的神填，`MovementParams` 恒为空）---

	/** 偏爱的地形（位 = 枚举序；地形、地貌、起伏任一对上）：进格按平地，走路不减速 */
	uint32 HomeTerrainMask = 0;
	uint32 HomeFeatureMask = 0;
	uint32 HomeElevationMask = 0;
	/** 照常走不了、对他放开的地形与起伏（克苏鲁的海岸与深海、哈斯塔的山）；放开的水格也不「进水就停」 */
	uint32 WalkTerrainMask = 0;
	uint32 WalkElevationMask = 0;
	/** 放开的那些格只许在本国领土里（`IsOwnTile` 判；这两项只在 `bWalkOwnOnly` 时有） */
	bool bWalkOwnOnly = false;
	bool (*IsOwnTile)(const void* World, FCivilizationHandle Civ, int32 Tile) = nullptr;
	const void* OwnTileWorld = nullptr;
	FCivilizationHandle OwnCiv;

	bool IsHomeTile(const FTile& Tile) const
	{
		return (HomeTerrainMask & (1u << (uint32)Tile.Terrain)) != 0
			|| (Tile.Feature != EFeatureType::None && (HomeFeatureMask & (1u << (uint32)Tile.Feature)) != 0)
			|| (HomeElevationMask & (1u << (uint32)Tile.Elevation)) != 0;
	}
	/** 这一格是不是靠地形特色才放开的（不看领土） */
	bool IsWalkOnTile(const FTile& Tile) const
	{
		return (WalkTerrainMask & (1u << (uint32)Tile.Terrain)) != 0 || (WalkElevationMask & (1u << (uint32)Tile.Elevation)) != 0;
	}
};


namespace XWMovement
{
	/** 按世界时代（`EEra` 的序号 0 ~ 3）填路的消耗与有没有桥（内容审核第 9 批：路随时代升级） */
	XWCORE_API void ApplyRoadEra(FMovementCostParams& Params, int32 EraIndex);

	/**
	 * 进入某格的移动消耗。
	 * @return 消耗值；不可通行时返回 XW_ImpassableCost
	 */
	XWCORE_API float GetEnterCost(const FTile& Tile, const FMovementCostParams& Params);

	/** 该格能否进入 */
	XWCORE_API bool IsPassable(const FTile& Tile, const FMovementCostParams& Params);

	/**
	 * 从一格走到相邻一格的总消耗（含渡河）。
	 *
	 * @param Direction 从 From 看向 To 的方向，用于判断中间那条边上有没有河
	 * @return 消耗值；不可通行时返回 XW_ImpassableCost
	 */
	XWCORE_API float GetStepCost(const FTile& From, const FTile& To,
		EHexDirection Direction, const FMovementCostParams& Params);

	// --- 高低差（2026-09-26，ER-6-8 6-b）------------------------------------
	//
	//   用户定：有高低差的地方不能直接走，得走坡。规则见 `FTileTerrace::CanStep`；孤台按山处理。
	//   飞行不受这两条约束。

	/** 从 From 跨到相邻的 To（方向 Direction），高低差上过不过得去 */
	XWCORE_API bool CanCrossTerrace(const FWorldMap& Map, int32 From, int32 To,
		EHexDirection Direction, const FMovementCostParams& Params);

	/** 从 From 跨到相邻的 To，不知道方向时用（会自己找）；不相邻返回 false */
	XWCORE_API bool CanCrossTerrace(const FWorldMap& Map, int32 From, int32 To,
		const FMovementCostParams& Params);

	/** 这一步是不是攀岩（会攀岩、高差一层、没有坡）：走完就用光本回合的移动力 */
	XWCORE_API bool IsClimbStep(const FWorldMap& Map, int32 From, int32 To,
		EHexDirection Direction, const FMovementCostParams& Params);
	XWCORE_API bool IsClimbStep(const FWorldMap& Map, int32 From, int32 To, const FMovementCostParams& Params);

	/** 这一格站不站得上：地形能走（含近海涉水的浅水）、而且不是孤台。挑落脚点（放人、游荡、选址）都用它 */
	XWCORE_API bool IsStandable(const FWorldMap& Map, int32 Tile, const FMovementCostParams& Params);

	/** 航海能不能下这一格水（会航海、是水、没结冰） */
	XWCORE_API bool IsWadeable(const FWorldMap& Map, int32 Tile, const FMovementCostParams& Params);

	/**
	 * 进了这一格要不要停（用光本回合剩下的移动力）：航海、地形特色放开的水格（克苏鲁的人）、会飞的都不停（2.0 落地 B2）；
	 * 只剩「水本来就能走」（`bWaterPassable`）那种进水会停
	 */
	XWCORE_API bool StopsOnEnter(const FTile& Tile, const FMovementCostParams& Params);

	/**
	 * 在真实地图上从 From 走到相邻 To 的消耗：地形消耗 + 渡河 + 近海涉水 + 高低差。
	 * 寻路一律走它。@return 不可通行时返回 XW_ImpassableCost
	 */
	XWCORE_API float GetMapStepCost(const FWorldMap& Map, int32 From, int32 To,
		EHexDirection Direction, const FMovementCostParams& Params);
}
