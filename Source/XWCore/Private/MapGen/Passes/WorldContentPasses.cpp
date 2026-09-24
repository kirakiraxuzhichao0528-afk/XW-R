// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/WorldContentPasses.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"
#include "World/ResourceTypes.h"

// ===========================================================================
// Pass 9 —— 大陆标记
// ===========================================================================

void FContinentLabelPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexHeight.Num() != HexCount)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

	Context.HexContinentId.Reset();
	Context.HexContinentId.Init(INDEX_NONE, HexCount);
	Context.ContinentSizes.Reset();

	TArray<int32> Stack;
	TArray<int32> Neighbors;

	for (int32 SeedIndex = 0; SeedIndex < HexCount; ++SeedIndex)
	{
		if (!Context.IsHexLand(SeedIndex) || Context.HexContinentId[SeedIndex] != INDEX_NONE)
		{
			continue;
		}

		// 泛洪填充：从这一格出发把所有相连的陆地标成同一块大陆
		const int32 ContinentId = Context.ContinentSizes.Num();
		int32 Size = 0;

		Stack.Reset();
		Stack.Push(SeedIndex);
		Context.HexContinentId[SeedIndex] = ContinentId;

		while (Stack.Num() > 0)
		{
			const int32 Current = Stack.Pop();
			++Size;

			Grid.GetNeighbors(Current, Neighbors);
			for (int32 Neighbor : Neighbors)
			{
				if (Context.IsHexLand(Neighbor) && Context.HexContinentId[Neighbor] == INDEX_NONE)
				{
					Context.HexContinentId[Neighbor] = ContinentId;
					Stack.Push(Neighbor);
				}
			}
		}

		Context.ContinentSizes.Add(Size);
	}
}


// ===========================================================================
// Pass 10 —— 资源投放
// ===========================================================================

void FResourcePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexTerrain.Num() != HexCount)
	{
		return;
	}

	Context.HexResource.Reset();
	Context.HexResource.Init(INDEX_NONE, HexCount);

	const TArray<FResourceDefinition>& Definitions = XWPlaceholderResources::Get();
	if (Definitions.Num() == 0)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	int32 LandCount = 0;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.IsHexLand(Index)) { ++LandCount; }
	}

	const float ClassDensity[(int32)EResourceClass::Num] =
	{
		Params.BonusResourceDensity,
		Params.AppeasementResourceDensity,
		Params.StrategicResourceDensity,
		// ⚠️⚠️ 这个数组按 `EResourceClass::Num` 定长 —— ⭐ 往枚举里加一类，
		//    **这里漏一行不会编译错，只会让那一类一个点位都不投放**（静默）。
		Params.LuxuryResourceDensity,
	};

	TArray<int32> Candidates;
	TArray<int32> Ring;

	// 逐类投放。每种资源先筛出自己的合法格，再按权重分配名额。
	for (int32 ClassIndex = 0; ClassIndex < (int32)EResourceClass::Num; ++ClassIndex)
	{
		const EResourceClass ResourceClass = static_cast<EResourceClass>(ClassIndex);
		const int32 TargetCount = FMath::RoundToInt(LandCount * ClassDensity[ClassIndex]);
		if (TargetCount <= 0)
		{
			continue;
		}

		// 该类下各资源的权重总和
		float TotalWeight = 0.0f;
		for (const FResourceDefinition& Definition : Definitions)
		{
			if (Definition.Class == ResourceClass)
			{
				TotalWeight += Definition.Weight;
			}
		}
		if (TotalWeight <= 0.0f)
		{
			continue;
		}

		for (int32 DefIndex = 0; DefIndex < Definitions.Num(); ++DefIndex)
		{
			const FResourceDefinition& Definition = Definitions[DefIndex];
			if (Definition.Class != ResourceClass)
			{
				continue;
			}

			const int32 Quota = FMath::RoundToInt(TargetCount * Definition.Weight / TotalWeight);
			if (Quota <= 0)
			{
				continue;
			}

			// 筛出这种资源的合法格
			Candidates.Reset();
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (Context.HexResource[Index] != INDEX_NONE)
				{
					continue;   // 已被别的资源占了
				}
				// ⚠️ 2026-09-24（ER-1-3）：冰、火山、火山土、地热裂缝上不放资源。
				//    civilopedia 这四个地貌页都没有「有效资源」栏；原先冰上会长鱼、珍珠、鲸鱼。
				{
					const EFeatureType Feature = Context.HexFeature[Index];
					if (Feature == EFeatureType::Ice
						|| Feature == EFeatureType::Volcano
						|| Feature == EFeatureType::VolcanicSoil
						|| Feature == EFeatureType::GeothermalFissure)
					{
						continue;
					}
				}
				// 水域资源（如鱼）允许长在水里，其余只在陆地
				const bool bIsWater = !Context.IsHexLand(Index);
				const bool bAllowsWater = Definition.AllowsWater();
				if (bIsWater != bAllowsWater && bIsWater)
				{
					continue;
				}

				if (Definition.Matches(Context.HexTerrain[Index],
					Context.HexFeature[Index], Context.HexElevation[Index]))
				{
					Candidates.Add(Index);
				}
			}

			if (Candidates.Num() == 0)
			{
				continue;
			}

			// 随机打乱后依次放置，同类之间保持间距避免扎堆
			for (int32 i = Candidates.Num() - 1; i > 0; --i)
			{
				Swap(Candidates[i], Candidates[Stream.RandRange(0, i)]);
			}

			// ⭐ 安抚物配额没满时，第二轮把同种间距放宽到 1（2026-09-24，用户定「冢花必须保证有而且数量均衡」）。
			//    沼泽、雨林是成片的，间距 2 会把成片的合法格大半卡掉 —— 冢花、梦脂原先只放到配额的三四成。
			//    ⚠️ 只对安抚物：奖励 / 战略 / 奢侈品放不满用户定「倒是还好」。
			const int32 SpacingRounds = (ResourceClass == EResourceClass::Appeasement) ? 2 : 1;

			int32 Placed = 0;
			for (int32 Round = 0; Round < SpacingRounds && Placed < Quota; ++Round)
			for (int32 TileIndex : Candidates)
			{
				const int32 MinSpacing = (Round == 0) ? Params.ResourceMinSpacing : FMath::Min(1, Params.ResourceMinSpacing);
				if (Placed >= Quota)
				{
					break;
				}
				if (Context.HexResource[TileIndex] != INDEX_NONE)
				{
					continue;
				}

				// 间距检查：附近有同种资源就跳过
				bool bTooClose = false;
				for (int32 Radius = 1; Radius <= MinSpacing && !bTooClose; ++Radius)
				{
					Grid.GetRing(TileIndex, Radius, Ring);
					for (int32 Near : Ring)
					{
						if (Context.HexResource[Near] == DefIndex)
						{
							bTooClose = true;
							break;
						}
					}
				}
				if (bTooClose)
				{
					continue;
				}

				Context.HexResource[TileIndex] = DefIndex;
				++Placed;
			}
		}
	}
}


// ===========================================================================
// Pass 11 —— 神迹投放（硬约束）
// ===========================================================================

void FLandmarkPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexTerrain.Num() != HexCount || Context.HexContinentId.Num() != HexCount)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	Context.LandmarkTiles.Reset();
	Context.LandmarkPlacementRetries = 0;

	// 合法落点：陆地、非山脉（山上放不了）、非湖
	TArray<int32> Candidates;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.IsHexLand(Index)
			&& Context.HexElevation[Index] != EElevationType::Mountains
			&& Context.HexTerrain[Index] != ETerrainType::Lake)
		{
			Candidates.Add(Index);
		}
	}
	if (Candidates.Num() == 0)
	{
		return;
	}

	auto IsFarEnough = [&Context, &Grid, &Params](int32 TileIndex)
	{
		for (int32 Existing : Context.LandmarkTiles)
		{
			if (Grid.GetDistance(TileIndex, Existing) < Params.LandmarkMinDistance)
			{
				return false;
			}
		}
		return true;
	};

	// -----------------------------------------------------------------
	// ① 硬约束优先：先保证每块够大的大陆都拿到名额
	// -----------------------------------------------------------------
	// 顺序很重要 —— 先随机撒再补，很可能补不进去（好位置被占光了）。
	// 先满足硬约束，剩下的名额再自由分配。
	// -----------------------------------------------------------------
	for (int32 ContinentId = 0; ContinentId < Context.ContinentSizes.Num(); ++ContinentId)
	{
		if (Context.ContinentSizes[ContinentId] < Params.LandmarkContinentMinSize)
		{
			continue;   // 太小的岛不强求
		}

		// 这块大陆上的候选格
		TArray<int32> ContinentCandidates;
		for (int32 TileIndex : Candidates)
		{
			if (Context.HexContinentId[TileIndex] == ContinentId)
			{
				ContinentCandidates.Add(TileIndex);
			}
		}
		if (ContinentCandidates.Num() == 0)
		{
			continue;
		}

		for (int32 Slot = 0; Slot < Params.LandmarkMinPerContinent; ++Slot)
		{
			bool bPlaced = false;

			for (int32 Attempt = 0; Attempt < Params.LandmarkPlacementAttempts; ++Attempt)
			{
				const int32 TileIndex =
					ContinentCandidates[Stream.RandRange(0, ContinentCandidates.Num() - 1)];

				if (!Context.LandmarkTiles.Contains(TileIndex) && IsFarEnough(TileIndex))
				{
					Context.LandmarkTiles.Add(TileIndex);
					bPlaced = true;
					break;
				}
				++Context.LandmarkPlacementRetries;
			}

			if (!bPlaced)
			{
				// 这块大陆实在放不下更多了（太小或已被占满），放弃剩余名额。
				// 不重生成整张图 —— 那样代价太大且未必更好。
				break;
			}
		}
	}

	// -----------------------------------------------------------------
	// ② 剩余名额自由分配
	// -----------------------------------------------------------------
	while (Context.LandmarkTiles.Num() < Params.LandmarkCount)
	{
		bool bPlaced = false;

		for (int32 Attempt = 0; Attempt < Params.LandmarkPlacementAttempts; ++Attempt)
		{
			const int32 TileIndex = Candidates[Stream.RandRange(0, Candidates.Num() - 1)];
			if (!Context.LandmarkTiles.Contains(TileIndex) && IsFarEnough(TileIndex))
			{
				Context.LandmarkTiles.Add(TileIndex);
				bPlaced = true;
				break;
			}
			++Context.LandmarkPlacementRetries;
		}

		if (!bPlaced)
		{
			break;   // 地图放不下这么多神迹了
		}
	}
}


// ===========================================================================
// Pass 12 —— 起始点
// ===========================================================================

void FStartPositionPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexTerrain.Num() != HexCount)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

	Context.HexStartScore.Reset();
	Context.HexStartScore.Init(0.0f, HexCount);
	Context.StartPositions.Reset();

	// -----------------------------------------------------------------
	// ① 评分：以 3 环工作范围（37 格）为单位
	// -----------------------------------------------------------------
	// 产出系统还没做（那是 M2），所以这里用地形品质做代理指标。
	// 等 M2 的八元产出上线后，这里应该换成真实的产出估算。
	// -----------------------------------------------------------------
	auto TerrainFoodValue = [](ETerrainType Terrain, EFeatureType Feature)
	{
		float Value = 0.0f;
		switch (Terrain)
		{
		case ETerrainType::Grassland: Value = 3.0f; break;
		case ETerrainType::Plains:    Value = 2.0f; break;
		case ETerrainType::Coast:     Value = 1.5f; break;
		case ETerrainType::Lake:      Value = 2.0f; break;
		case ETerrainType::Tundra:    Value = 0.8f; break;
		case ETerrainType::Desert:    Value = 0.2f; break;
		case ETerrainType::Snow:      Value = 0.0f; break;
		default:                      Value = 0.3f; break;
		}
		if (Feature == EFeatureType::Floodplains) { Value += 1.5f; }
		if (Feature == EFeatureType::Oasis)       { Value += 2.0f; }
		if (Feature == EFeatureType::Rainforest)  { Value -= 0.5f; }
		return FMath::Max(0.0f, Value);
	};

	auto TerrainProductionValue = [](EElevationType Elevation, EFeatureType Feature)
	{
		float Value = 0.5f;
		if (Elevation == EElevationType::Hills)     { Value += 1.5f; }
		if (Elevation == EElevationType::Mountains) { Value = 0.0f; }   // 山不可工作
		if (Feature == EFeatureType::Forest)        { Value += 1.0f; }
		if (Feature == EFeatureType::Rainforest)    { Value += 0.5f; }
		return Value;
	};

	TArray<int32> Workable;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		// 起始点本身必须是能建城的陆地
		if (!Context.IsHexLand(Index)
			|| Context.HexElevation[Index] == EElevationType::Mountains
			|| Context.HexTerrain[Index] == ETerrainType::Lake
			|| Context.HexTerrain[Index] == ETerrainType::Snow)
		{
			continue;
		}

		Grid.GetSpiral(Index, 3, Workable);

		float Food = 0.0f;
		float Production = 0.0f;
		float Resources = 0.0f;

		for (int32 TileIndex : Workable)
		{
			Food += TerrainFoodValue(Context.HexTerrain[TileIndex], Context.HexFeature[TileIndex]);
			Production += TerrainProductionValue(
				Context.HexElevation[TileIndex], Context.HexFeature[TileIndex]);
			if (Context.HexResource.IsValidIndex(TileIndex)
				&& Context.HexResource[TileIndex] != INDEX_NONE)
			{
				Resources += 1.0f;
			}
		}

		// 淡水：临河、临湖。权重给得高 —— 文明6 里淡水直接决定城市住房上限，
		// 是早期建城选址的头号考量。
		float FreshWater = 0.0f;
		if (Context.HexRiverEdges.IsValidIndex(Index) && Context.HexRiverEdges[Index] != 0)
		{
			FreshWater = 1.0f;
		}
		else
		{
			TArray<int32> Neighbors;
			Grid.GetNeighbors(Index, Neighbors);
			for (int32 Neighbor : Neighbors)
			{
				if (Context.HexTerrain[Neighbor] == ETerrainType::Lake)
				{
					FreshWater = 1.0f;
					break;
				}
			}
		}

		Context.HexStartScore[Index] =
			Food * Params.StartScoreFoodWeight
			+ Production * Params.StartScoreProductionWeight
			+ Resources * Params.StartScoreResourceWeight
			+ FreshWater * Params.StartScoreFreshWaterWeight;
	}

	// -----------------------------------------------------------------
	// ② 挑选：只从优质区间里挑，再贪心保证间距
	// -----------------------------------------------------------------
	// 「纯公平」不是事后改地形补偿弱起始点，而是把候选限制在优质区间内，
	// 各起始点的评分自然接近，且不会在地图上留下人工痕迹。
	// -----------------------------------------------------------------
	TArray<int32> Candidates;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.HexStartScore[Index] > 0.0f)
		{
			Candidates.Add(Index);
		}
	}
	if (Candidates.Num() == 0)
	{
		return;
	}

	// 按评分升序排，方便按分位取区间
	Candidates.Sort([&Context](int32 A, int32 B)
	{
		return Context.HexStartScore[A] < Context.HexStartScore[B];
	});

	// 取一条**上下都封口**的窄带。
	// 上限封口是关键：不封的话贪心会让第一个文明拿走全图最好的格，
	// 最后一个只剩区间底部的，评分能差出近一倍。
	const int32 CandidateCount = Candidates.Num();
	int32 LowIndex = FMath::Clamp(
		FMath::FloorToInt(Params.StartCandidateMinPercentile * CandidateCount),
		0, CandidateCount - 1);
	int32 HighIndex = FMath::Clamp(
		FMath::CeilToInt(Params.StartCandidateMaxPercentile * CandidateCount),
		0, CandidateCount);

	// 区间至少要装得下所有文明，否则往下放宽
	while (HighIndex - LowIndex < Params.CivilizationCount && LowIndex > 0)
	{
		LowIndex = FMath::Max(0, LowIndex - Params.CivilizationCount);
	}

	TArray<int32> Band;
	Band.Reserve(HighIndex - LowIndex);
	for (int32 i = LowIndex; i < HighIndex; ++i)
	{
		Band.Add(Candidates[i]);
	}

	// 带内再按评分降序，优先取带内较好的位置
	Band.Sort([&Context](int32 A, int32 B)
	{
		return Context.HexStartScore[A] > Context.HexStartScore[B];
	});
	// ⭐ 留一份**未收窄**的全量候选，第 ③ 级兜底要用
	TArray<int32> AllCandidates = Candidates;

	Candidates = MoveTemp(Band);


	// -----------------------------------------------------------------
	// ③ 贪心分配 —— ★ 硬保证：每个文明都必须拿到起始点
	// -----------------------------------------------------------------
	// 分三级放宽，前一级不够才用后一级：
	//   ① 优质窄带内，间距 = StartMinDistance
	//   ② 同一窄带，间距逐步放宽到 1
	//   ③ ⭐ 放开窄带，退到**全部合法格**，间距再走一遍
	//
	// ⚠️ 第 ③ 级是 2026-09-10 用户定的取舍：
	//    「确实要保证每个文明都有起始点，可以接受起始点的分数要求降低一些」。
	//    公平让位于「开得了局」—— 一个文明没有起始点，这一局根本跑不起来。
	//
	// ⚠️ 走到这里还不够，就是**参数本身不合理**（文明数超过地图容量）。
	//    那种情况**不在这里静默吞掉**，由 FWorldGenResult::Validate() 显式报出。
	// -----------------------------------------------------------------
	auto GreedyFill = [&Context, &Grid, &Params](const TArray<int32>& Pool)
	{
		int32 MinDistance = Params.StartMinDistance;

		for (;;)
		{
			for (int32 TileIndex : Pool)
			{
				if (Context.StartPositions.Num() >= Params.CivilizationCount)
				{
					return;
				}
				if (Context.StartPositions.Contains(TileIndex))
				{
					continue;
				}

				bool bFarEnough = true;
				for (int32 Existing : Context.StartPositions)
				{
					if (Grid.GetDistance(TileIndex, Existing) < MinDistance)
					{
						bFarEnough = false;
						break;
					}
				}
				if (bFarEnough)
				{
					Context.StartPositions.Add(TileIndex);
				}
			}

			if (Context.StartPositions.Num() >= Params.CivilizationCount)
			{
				return;
			}

			// ⚠️ 间距 1 那一轮**必须真的跑过**再退出。
			//    旧写法把判断放在 while 条件上，减到 1 就直接退出，
			//    最宽松的那一轮从来没执行过。
			if (MinDistance <= 1)
			{
				return;
			}
			MinDistance = FMath::Max(1, MinDistance - 2);
		}
	};

	GreedyFill(Candidates);

	if (Context.StartPositions.Num() < Params.CivilizationCount)
	{
		AllCandidates.Sort([&Context](int32 A, int32 B)
		{
			return Context.HexStartScore[A] > Context.HexStartScore[B];
		});
		GreedyFill(AllCandidates);
	}
}

// ===========================================================================
// Pass 13 —— 语义地标
// ===========================================================================

void FSemanticTagPass::Execute(FMapGenContext& Context)
{
	Context.SemanticTags.Reset();

	for (const FSemanticRule& Rule : XWSemanticRules::GetDefaultRules())
	{
		if (Rule.Evaluate)
		{
			Rule.Evaluate(Context, Context.SemanticTags);
		}
	}
}
