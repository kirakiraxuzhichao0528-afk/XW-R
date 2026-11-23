// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/WorldMapBuilder.h"

#include "MapGen/MapGenContext.h"
#include "Movement/MovementRules.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"

namespace XWWorldMapBuilder
{

namespace
{
	/**
	 * 神迹实例表，以及每一格属于哪种神迹。
	 * FTile::Landmark 存**神迹种类下标**（神迹表里第几种）。
	 * 一张图每种最多一个，所以它也唯一标识这张图上的实例；实例表见 OutResult.Landmarks。
	 */
	void BuildLandmarkInstances(const FMapGenContext& Context, FWorldGenResult& OutResult,
		TMap<int32, int32>& TileToLandmarkId)
	{
		OutResult.Landmarks.Reset();
		for (int32 i = 0; i < Context.LandmarkShapes.Num(); ++i)
		{
			const int32 DefIndex = Context.LandmarkDefIndices[i];
			const FLandmarkDef* Def = XWLandmarks::Find(FLandmarkId(static_cast<int16>(DefIndex)));
			if (!ensureMsgf(Def, TEXT("[XW.MapGen] unknown landmark def index %d"), DefIndex)) { continue; }

			FLandmarkInstance& Instance = OutResult.Landmarks.AddDefaulted_GetRef();
			Instance.DefId = Def->Id;
			Instance.Tiles = Context.LandmarkShapes[i];
			if (Context.LandmarkRewards.IsValidIndex(i))
			{
				Instance.RewardSkills = Context.LandmarkRewards[i];
			}
			for (int32 TileIndex : Instance.Tiles)
			{
				TileToLandmarkId.Add(TileIndex, DefIndex);
			}
		}
	}

	/** 隐藏带子：南边 BandRows 行全是深渊，中间一排挖出几片平地（战场）；战场离大地图、彼此隔 ArenaGap 格 */
	void WriteArenaBand(const FMapGenParams& Params, int32 BandRows, FWorldMap& Map)
	{
		const FHexGrid& G = Map.GetGrid();
		const int32 W = Params.HexWidth;
		const int32 R = FMath::Max(1, Params.ArenaRadius);
		const int32 Gap = FMath::Max(1, Params.ArenaGap);
		TArray<int32> Centers;
		const int32 CenterRow = Params.HexHeight + Gap + R;
		if (CenterRow + R < Params.HexHeight + BandRows)
		{
			for (int32 Col = Gap / 2 + R; Col + R + Gap / 2 < W; Col += 2 * R + 1 + Gap) { Centers.Add(CenterRow * W + Col); }
		}
		for (int32 TileIndex = Params.HexHeight * W; TileIndex < G.GetTileCount(); ++TileIndex)
		{
			const bool bPlot = Centers.ContainsByPredicate([&G, TileIndex, R](int32 C) { return G.GetDistance(C, TileIndex) <= R; });
			if (bPlot)
			{
				Map.SetTerrain(TileIndex, ETerrainType::Plains);
				Map.SetElevation(TileIndex, EElevationType::Flat);
			}
			Map.SetArenaTile(TileIndex, !bPlot);
		}
		Map.SetArenaRows(BandRows);
	}

	/** 逐格写地块：地形、起伏、地貌、资源、神迹、河流 */
	void WriteHexTiles(const FMapGenContext& Context, int32 HexCount,
		const TMap<int32, int32>& TileToLandmarkId, FWorldMap& Map)
	{
		for (int32 TileIndex = 0; TileIndex < HexCount; ++TileIndex)
		{
			Map.SetTerrain(TileIndex, Context.HexTerrain[TileIndex]);
			Map.SetElevation(TileIndex, Context.HexElevation[TileIndex]);
			Map.SetFeature(TileIndex, Context.HexFeature[TileIndex]);

			// 资源：当前指向的是占位资源表的下标。
			// 换成真实资源表后，这里的语义不变，只是表换了。
			if (Context.HexResource.IsValidIndex(TileIndex)
				&& Context.HexResource[TileIndex] != INDEX_NONE)
			{
				Map.SetResource(TileIndex,
					FResourceId(static_cast<int16>(Context.HexResource[TileIndex])));
			}

			if (const int32* LandmarkId = TileToLandmarkId.Find(TileIndex))
			{
				Map.SetLandmark(TileIndex,
					FLandmarkId(static_cast<int16>(*LandmarkId)));
			}

			// Appeal（魅力度）暂不填。
			//    它要**接入理性 / 压制疯狂系统**，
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
						Map.SetRiverOnEdge(TileIndex,
							static_cast<EHexDirection>(DirIndex), true);
					}
				}
			}
		}
	}
}

void Build(const FMapGenContext& Context, FWorldGenResult& OutResult)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();

	// ⚠️ 逐字段清空，**不整体替换 OutResult**。
	//    整体替换会连带销毁 Map 上已有的变更订阅 —— 调用者若在 Build 之前
	//    就挂好了监听（渲染层、缓存层都会这么做），会被静默丢掉。
	//    FWorldMap::Initialize 只重置地块数据，不动委托，正是为此。
	OutResult.StartPositions.Reset();
	OutResult.TreeRootTiles.Reset();
	OutResult.TreeCenterTile = Context.TreeCenterTile;
	for (int32 I = 0; I < Context.HexTreeRoot.Num(); ++I) { if (Context.HexTreeRoot[I]) { OutResult.TreeRootTiles.Add(I); } }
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

	const int32 BandRows = FMath::Max(0, Params.ArenaBandRows);
	OutResult.Map.Initialize(Params.HexWidth, Params.HexHeight + BandRows);

	TMap<int32, int32> TileToLandmarkId;
	BuildLandmarkInstances(Context, OutResult, TileToLandmarkId);

	{
		// 一次写 4500 格 × 若干字段 —— 正是批量作用域的目标场景。
		// 期间只累积脏标记，退出时每格只广播一次合并后的标志。
		FWorldMapBulkScope BulkScope(OutResult.Map);

		if (BandRows > 0)
		{
			WriteArenaBand(Params, BandRows, OutResult.Map);
		}

		WriteHexTiles(Context, HexCount, TileToLandmarkId, OutResult.Map);
	}   // ← 批量作用域在这里结算并广播

	// --- 不属于地块属性的东西，单独带出去 ---
	OutResult.StartPositions = Context.StartPositions;
	OutResult.LandmarkTiles = Context.LandmarkTiles;
	OutResult.SemanticTags = Context.SemanticTags;
	OutResult.ContinentIds = Context.HexContinentId;

	// 高度层与坡
	if (Context.HexTerrace.Num() == HexCount)
	{
		for (int32 TileIndex = 0; TileIndex < Context.HexTerrace.Num(); ++TileIndex)
		{
			OutResult.Map.SetTerrace(TileIndex, Context.HexTerrace[TileIndex]);
		}
	}
	OutResult.ContinentSizes = Context.ContinentSizes;

	// 离板块边界多近
	if (Context.HexPlateProximity.Num() == HexCount)
	{
		for (int32 TileIndex = 0; TileIndex < Context.HexPlateProximity.Num(); ++TileIndex)
		{
			OutResult.Map.SetPlateProximity(TileIndex, Context.HexPlateProximity[TileIndex]);
		}
	}
}

} // namespace XWWorldMapBuilder

// ---------------------------------------------------------------------------
// 开局约束校验
//
// 定义在 XWWorldMapBuilder 命名空间**之外** —— 它是 FWorldGenResult 的成员。
// ---------------------------------------------------------------------------

FWorldGenValidation FWorldGenResult::Validate() const
{
	FWorldGenValidation Out;

	if (!Map.IsValid())
	{
		Out.bOk = false;
		Out.Reason = XWText::Str(TEXT("WorldGen.NoMap"));
		return Out;
	}

	// 唯一的硬约束：每个文明都要有起始点。
	//   生成器已分三级放宽保证这一条（窄带 → 放宽间距 → 放开窄带），
	//   到这里还不够，就是文明数超过了地图能放下的数量。
	if (StartPositions.Num() < ExpectedCivilizationCount)
	{
		Out.bOk = false;
		Out.Reason = XWText::Fmt(TEXT("WorldGen.TooFewStarts"),
			TEXT("Need"), XWText::Int(ExpectedCivilizationCount), TEXT("Got"), XWText::Int(StartPositions.Num()));
		return Out;
	}

	// 起始点不能重复 —— 两个文明落在同一格，后一个会覆盖前一个
	TSet<int32> Unique(StartPositions);
	if (Unique.Num() != StartPositions.Num())
	{
		Out.bOk = false;
		Out.Reason = XWText::Str(TEXT("WorldGen.SharedStart"));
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
		Out.Reason = XWText::Str(TEXT("WorldGen.NoMap"));
		return Out;
	}

	// 不查起始点：真开局回合 0 没有文明

	// --- 两样都要有 ---
	//
	//   ① **深海** —— 亚当的囚笼。没有它亚当不降生，一局里永远不会有人类。
	//   ② **能站人的陆地** —— 他的孩子要落地。没有它生出来的人无处可放。
	//
	//   两条**分开报** —— 合成一句"地图不合格"的话，
	//   调参的人不知道该调陆地占比还是海洋占比。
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
		Out.Reason = XWText::Str(TEXT("WorldGen.NoDeepSea"));
	}
	else
	{
		Out.Reason = XWText::Str(TEXT("WorldGen.NoLand"));
	}
	return Out;
}

FWorldGenValidation FWorldGenResult::ValidateForNewGame() const
{
	return ValidateForNewGame(XWParams::Get<FMovementCostParams>());
}
