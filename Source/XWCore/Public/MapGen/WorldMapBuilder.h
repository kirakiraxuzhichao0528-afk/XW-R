// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/SemanticTags.h"
#include "World/LandmarkTypes.h"
#include "World/WorldMap.h"

class FMapGenContext;

/**
 * 生成结果的校验。
 *
 * ⭐ 存在的理由：`IsValid()` 只回答「地图本体成形了吗」，
 *    回答不了「这局开得起来吗」。起始点少一个，就有一个文明无处落脚，
 *    而那在运行时**不会报错**，只会表现为「少了一个文明」。
 */
struct FWorldGenValidation
{
	bool bOk = true;

	/** 失败时说明是哪一条约束没满足；成功时为空 */
	FString Reason;
};


/**
 * ============================================================================
 * 世界生成的最终产物
 * ============================================================================
 *
 * 地图生成管线的中间数据都在 FMapGenContext 里（各种平行数组），
 * 那是为生成算法服务的布局。游戏跑起来要用的是 FWorldMap。
 * 本结构就是两者之间的交接面。
 *
 * 【为什么起始点、语义地标不塞进 FWorldMap】
 *   它们不是**地块的属性**，而是**一局游戏的开局设定**。
 *   FWorldMap 只管"地图长什么样"，谁从哪开局、哪块大陆叫什么，是上层的事。
 * ============================================================================
 */
struct FMovementCostParams;

struct FWorldGenResult
{
	/** 地图本体 */
	FWorldMap Map;

	/** 各文明的起始格，下标即文明编号 */
	TArray<int32> StartPositions;

	/** 每个神迹的锚点格（第一格）。与 Landmarks 下标对齐 */
	TArray<int32> LandmarkTiles;

	/**
	 * ⭐ 这张图上的神迹实例（2026-09-25，ER-4-4）：种类、占哪几格、分到的术式。
	 * ⚠️ FTile::Landmark 存的是种类下标，不是这个数组的下标。
	 */
	TArray<FLandmarkInstance> Landmarks;

	/**
	 * ⭐ 这张图上没分给神迹的 S / A 术式 —— 归挖宝（ER-4-3b，🔗 旧 H-128）。
	 *    与 Landmarks 里的 RewardSkills 合起来恰好是武将自带池（扣掉神赐）全部 S / A，一条不重不漏。
	 *    ⚠️ 2026-09-26（ER-6-10）起来源是自带池（`SignatureSkills.csv`），不再是中立构筑池。
	 */
	TArray<FName> TreasureSkills;

	/** 语义地标，供剧情事件引用"地方"而非坐标 */
	FSemanticTagTable SemanticTags;

	/**
	 * 每格所属的大陆编号（水域为 INDEX_NONE）。
	 * 不放进 FTile 是因为它是可推导的派生数据，而 FTile 是全图最热的结构。
	 */
	TArray<int32> ContinentIds;
	TArray<int32> ContinentSizes;

	/** Build 时从生成参数抄下来，供 Validate 判断起始点够不够 */
	int32 ExpectedCivilizationCount = 0;

	/** 地图本体是否成形。⚠️ 不检查开局约束，那是 Validate 的事。 */
	bool IsValid() const { return Map.IsValid(); }

	/**
	 * ★ 开局约束校验。
	 *
	 * 目前只查一条**硬约束**：每个文明都拿到了起始点。
	 * 生成器已分三级放宽保证这一条，走到失败就是参数本身不合理
	 * （文明数超过地图容量），必须让调用方看见，不能静默。
	 *
	 * ⏳ 神迹的数量与分布**暂不纳入**：内容设计未做，少放几个
	 *    不影响任何已实现的系统。等神迹设计落地时一并补进来。
	 */
	// MF.4：直开局与测试用；开局向导第一页已改用 ValidateForNewGame
	XWCORE_API FWorldGenValidation Validate() const;

	/**
	 * ⭐ 真开局（`FXWWorld::InitializeNewGame`）的开局约束（MF.4，2026-09-16 用户定）。
	 *
	 * ⚠️ **不查起始点**：真开局回合 0 没有文明，起始点用不上 ——
	 *    用户：「真开局用不上起始点，那就去掉校验」。
	 *
	 * 只查两条：
	 *   1. 地图本体成形
	 *   2. ⭐ 至少有一块能站人的地 —— 亚当要降生在上面，否则这一局永远不会有人类
	 *      （用户同意加这一道闸；正常参数下几乎不会触发，除非陆地占比调到 0）
	 *
	 * 原来的 Validate() 保持不动：直开局要用起始点，那道闸对它仍然有意义。
	 */
	XWCORE_API FWorldGenValidation ValidateForNewGame(const FMovementCostParams& MovementParams) const;

	/** 同上，用默认移动规则（开局向导里还没有 FXWWorld，拿不到世界自己的参数） */
	XWCORE_API FWorldGenValidation ValidateForNewGame() const;
};


namespace XWWorldMapBuilder
{
	/**
	 * 把生成结果转写进 FWorldMap。
	 *
	 * 【全程包在 FWorldMapBulkScope 里】
	 *   一次要写 4500 格 × 若干字段。逐格广播是纯浪费，
	 *   批量作用域会把变更累积起来，退出时每格只广播一次合并后的标志。
	 *   这正是 M0.2 建那套批量机制的目标场景。
	 *
	 * 【河流走官方接口】
	 *   逐条边调 FWorldMap::SetRiverOnEdge，而不是直接写 RiverEdges 字段。
	 *   虽然生成阶段已经两侧同写过、这里会有些冗余，但走官方接口能保证
	 *   两侧一致性与变更通知都正确 —— 有测试比对两种表示是否完全一致。
	 *
	 * 【会保留 OutResult.Map 上已有的变更订阅】
	 *   本函数逐字段清空 OutResult，**不整体替换它**。
	 *   所以调用者可以先挂好监听再 Build，也可以对同一个产物反复重建
	 *   （调试面板换参数重新生成就是这个用法）。
	 */
	XWCORE_API void Build(const FMapGenContext& Context, FWorldGenResult& OutResult);
}
