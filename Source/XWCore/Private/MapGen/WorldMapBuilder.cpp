// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/WorldMapBuilder.h"

#include "MapGen/MapGenContext.h"
#include "Movement/MovementRules.h"

namespace XWWorldMapBuilder
{

void Build(const FMapGenContext& Context, FWorldGenResult& OutResult)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();

	// ⚠️ 逐字段清空，**不整体替换 OutResult**。
	//    整体替换会连带销毁 Map 上已有的变更订阅 —— 调用者若在 Build 之前
	//    就挂好了监听（渲染层、缓存层都会这么做），会被静默丢掉。
	//    FWorldMap::Initialize 只重置地块数据，不动委托，正是为此。
	OutResult.StartPositions.Reset();
	OutResult.LandmarkTiles.Reset();
	OutResult.SemanticTags.Reset();
	OutResult.ContinentIds.Reset();
	OutResult.ContinentSizes.Reset();

	// 供 Validate 判断起始点够不够 —— 结果本身不带参数，所以抄一份
	OutResult.ExpectedCivilizationCount = Params.CivilizationCount;

	if (HexCount <= 0 || Context.HexTerrain.Num() != HexCount)
	{
		return;
	}

	OutResult.Map.Initialize(Params.HexWidth, Params.HexHeight);

	// 神迹的临时 ID：第 i 处神迹就是 ID i。
	// ⏳ 真正的神迹实例表在 M4 建（神迹分「普通地标」与「主动实体」，
	//    后者有运行时状态、且可后天生成，需要模板+实例两层）。
	//    到时这里的临时 ID 会换成实例表的句柄。
	TMap<int32, int32> TileToLandmarkId;
	for (int32 LandmarkId = 0; LandmarkId < Context.LandmarkTiles.Num(); ++LandmarkId)
	{
		TileToLandmarkId.Add(Context.LandmarkTiles[LandmarkId], LandmarkId);
	}

	{
		// 一次写 4500 格 × 若干字段 —— 正是批量作用域的目标场景。
		// 期间只累积脏标记，退出时每格只广播一次合并后的标志。
		FWorldMapBulkScope BulkScope(OutResult.Map);

		for (int32 TileIndex = 0; TileIndex < HexCount; ++TileIndex)
		{
			OutResult.Map.SetTerrain(TileIndex, Context.HexTerrain[TileIndex]);
			OutResult.Map.SetElevation(TileIndex, Context.HexElevation[TileIndex]);
			OutResult.Map.SetFeature(TileIndex, Context.HexFeature[TileIndex]);

			// 资源：当前指向的是占位资源表的下标。
			// ⏳ 换成真实资源表后，这里的语义不变，只是表换了。
			if (Context.HexResource.IsValidIndex(TileIndex)
				&& Context.HexResource[TileIndex] != INDEX_NONE)
			{
				OutResult.Map.SetResource(TileIndex,
					FResourceId(static_cast<int16>(Context.HexResource[TileIndex])));
			}

			if (const int32* LandmarkId = TileToLandmarkId.Find(TileIndex))
			{
				OutResult.Map.SetLandmark(TileIndex,
					FLandmarkId(static_cast<int16>(*LandmarkId)));
			}

			// ⏳ Appeal（魅力度）暂不填。
			//    设计文档 L0-2 定了它要**接入理性 / 压制疯狂系统**，
			//    但那套机制尚未设计，现在填等于替设计者拍板。
			//    等理性系统定了再补。

			// 河流：走官方接口逐条边设置。
			// 生成阶段已经两侧同写过，这里会有冗余，但走官方接口能保证
			// 两侧一致性与变更通知都正确。有测试比对两种表示完全一致。
			if (Context.HexRiverEdges.IsValidIndex(TileIndex))
			{
				const uint8 Edges = Context.HexRiverEdges[TileIndex];
				for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
				{
					if ((Edges & (1u << DirIndex)) != 0)
					{
						OutResult.Map.SetRiverOnEdge(TileIndex,
							static_cast<EHexDirection>(DirIndex), true);
					}
				}
			}
		}
	}   // ← 批量作用域在这里结算并广播

	// --- 不属于地块属性的东西，单独带出去 ---
	OutResult.StartPositions = Context.StartPositions;
	OutResult.LandmarkTiles = Context.LandmarkTiles;
	OutResult.SemanticTags = Context.SemanticTags;
	OutResult.ContinentIds = Context.HexContinentId;
	OutResult.ContinentSizes = Context.ContinentSizes;
}

} // namespace XWWorldMapBuilder

// ---------------------------------------------------------------------------
// 开局约束校验
//
// ⚠️ 定义在 XWWorldMapBuilder 命名空间**之外** —— 它是 FWorldGenResult 的成员。
// ---------------------------------------------------------------------------

FWorldGenValidation FWorldGenResult::Validate() const
{
	FWorldGenValidation Out;

	if (!Map.IsValid())
	{
		Out.bOk = false;
		Out.Reason = TEXT("地图本体没有成形");
		return Out;
	}

	// ★ 唯一的硬约束：每个文明都要有起始点。
	//   生成器已分三级放宽保证这一条（窄带 → 放宽间距 → 放开窄带），
	//   到这里还不够，就是文明数超过了地图能放下的数量。
	if (StartPositions.Num() < ExpectedCivilizationCount)
	{
		Out.bOk = false;
		Out.Reason = FString::Printf(
			TEXT("起始点不足：需要 %d 个，只分到 %d 个。"
				 "多半是文明数超过了这张图能放下的数量。"),
			ExpectedCivilizationCount, StartPositions.Num());
		return Out;
	}

	// 起始点不能重复 —— 两个文明落在同一格，后一个会覆盖前一个
	TSet<int32> Unique(StartPositions);
	if (Unique.Num() != StartPositions.Num())
	{
		Out.bOk = false;
		Out.Reason = TEXT("有两个文明被分到了同一格");
		return Out;
	}

	return Out;
}

FWorldGenValidation FWorldGenResult::ValidateForNewGame(const FMovementCostParams& MovementParams) const
{
	FWorldGenValidation Out;

	if (!Map.IsValid())
	{
		Out.bOk = false;
		Out.Reason = TEXT("地图本体没有成形");
		return Out;
	}

	// ⚠️ 不查起始点：真开局回合 0 没有文明（用户 2026-09-16 定）

	// --- ⭐⭐ 两样都要有（2026-09-19 亚当改放深海之后）---
	//
	//   ⚠️⚠️ 原来只查一条「有没有能站人的地」，理由写的是"亚当得有地方降生"。
	//      ⭐ 而亚当现在关在**深海海底的囚笼**里，那条理由换人了：
	//
	//   ⭐ ① **深海** —— 亚当的囚笼。没有它亚当不降生，一局里永远不会有人类。
	//   ⭐ ② **能站人的陆地** —— 他的孩子要落地。没有它生出来的人无处可放。
	//
	//   ⚠️⚠️ 两条**分开报** —— ⭐ 合成一句"地图不合格"的话，
	//      调参的人不知道该调陆地占比还是海洋占比。
	const int32 TileCount = Map.GetTileCount();

	bool bHasDeepSea = false;
	bool bHasStandableLand = false;

	for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
	{
		const FTile& Tile = Map.GetTile(TileIndex);

		if (Tile.Terrain == ETerrainType::Ocean) { bHasDeepSea = true; }
		if (XWMovement::IsPassable(Tile, MovementParams)) { bHasStandableLand = true; }

		if (bHasDeepSea && bHasStandableLand) { return Out; }
	}

	Out.bOk = false;
	if (!bHasDeepSea)
	{
		Out.Reason = TEXT("地图上没有深海，亚当的囚笼无处安放（海洋占比是不是太低？）");
	}
	else
	{
		Out.Reason = TEXT("地图上没有一块能站人的地，亚当的孩子无处降生（陆地占比是不是调成了 0？）");
	}
	return Out;
}

FWorldGenValidation FWorldGenResult::ValidateForNewGame() const
{
	return ValidateForNewGame(FMovementCostParams());
}
