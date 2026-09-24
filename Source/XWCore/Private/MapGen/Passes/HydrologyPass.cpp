// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/HydrologyPass.h"

#include "Hex/HexVertexTopology.h"
#include "MapGen/MapGenContext.h"

namespace
{
	/** priority-flood 用的堆元素 */
	struct FFloodEntry
	{
		float Height = 0.0f;
		int32 Vertex = INDEX_NONE;

		bool operator<(const FFloodEntry& Other) const { return Height < Other.Height; }
	};

	/**
	 * 汇流排序用的键。
	 *
	 * 用 (高度, 顶点号) 组成**全序**，而不是只比高度 —— 平坦区域里大量顶点高度相同，
	 * 只比高度会让"谁流向谁"出现环，汇流累积就会死循环或算错。
	 * 加上顶点号做次级比较，保证任意两个顶点都有确定的先后。
	 */
	struct FFlowKey
	{
		float Height = 0.0f;
		int32 Vertex = INDEX_NONE;

		bool IsLowerThan(const FFlowKey& Other) const
		{
			if (Height != Other.Height) { return Height < Other.Height; }
			return Vertex < Other.Vertex;
		}
	};
}

void FHydrologyPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();

	if (Context.HexHeight.Num() != HexCount || Context.HexTerrain.Num() != HexCount)
	{
		return;
	}

	Context.HexRiverEdges.Reset();
	Context.HexRiverEdges.Init(0, HexCount);

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	FHexVertexTopology Topology;
	Topology.Build(Grid);

	const int32 VertexCount = Topology.GetVertexCount();
	if (VertexCount == 0)
	{
		return;
	}

	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	// ---------------------------------------------------------------
	// ① 顶点高度 = 相邻格高度的平均；顺便标出入海口
	// ---------------------------------------------------------------
	TArray<float> VertexHeight;
	TArray<float> VertexWaterInput;
	TArray<bool> bIsOutlet;
	VertexHeight.SetNumZeroed(VertexCount);
	VertexWaterInput.SetNumZeroed(VertexCount);
	bIsOutlet.Init(false, VertexCount);

	TArray<int32> AdjacentHexes;
	for (int32 VertexId = 0; VertexId < VertexCount; ++VertexId)
	{
		Topology.GetAdjacentHexes(VertexId, AdjacentHexes);
		if (AdjacentHexes.Num() == 0)
		{
			bIsOutlet[VertexId] = true;   // 退化情形，当作出口免得卡住淹没
			continue;
		}

		float HeightSum = 0.0f;
		float RainSum = 0.0f;
		bool bTouchesWater = false;

		for (int32 HexIndex : AdjacentHexes)
		{
			HeightSum += Context.HexHeight[HexIndex];
			if (Context.IsHexLand(HexIndex))
			{
				RainSum += Context.HexRainfall[HexIndex];
			}
			else
			{
				bTouchesWater = true;
			}
		}

		VertexHeight[VertexId] = HeightSum / AdjacentHexes.Num();
		VertexWaterInput[VertexId] = RainSum / AdjacentHexes.Num();

		// 挨着水的顶点就是入海口；地图上下边界的顶点（相邻格不足 3 个）也当作出口，
		// 否则极地附近的水无处可去，会把整片区域淹成湖。
		bIsOutlet[VertexId] = bTouchesWater || (AdjacentHexes.Num() < 3);
	}

	// ---------------------------------------------------------------
	// ② 填洼（priority-flood）
	// ---------------------------------------------------------------
	// 从所有入海口出发，按高度从低到高向内陆淹。
	// 每个顶点被淹到的水位 = max(自身高度, 淹过来的水位)，
	// 于是所有洼地恰好被填到"能溢出"的高度，不多不少。
	//
	// 不填的话，噪声地形里到处是小坑，河流流进去就断，
	// 地图上会全是三五格长的断头河，一条入海的大河都没有。
	// ---------------------------------------------------------------
	TArray<float> FilledHeight;
	FilledHeight.Init(TNumericLimits<float>::Max(), VertexCount);

	TArray<FFloodEntry> Queue;
	Queue.Reserve(VertexCount / 4);

	for (int32 VertexId = 0; VertexId < VertexCount; ++VertexId)
	{
		if (bIsOutlet[VertexId])
		{
			FilledHeight[VertexId] = VertexHeight[VertexId];
			Queue.Add({ VertexHeight[VertexId], VertexId });
		}
	}
	Queue.Heapify();

	while (Queue.Num() > 0)
	{
		FFloodEntry Current;
		Queue.HeapPop(Current);

		// 堆里可能有过期的条目（同一顶点被压入多次），跳过
		if (Current.Height > FilledHeight[Current.Vertex])
		{
			continue;
		}

		for (const auto& Link : Topology.GetLinks(Current.Vertex))
		{
			const int32 Next = Link.TargetVertex;
			const float Candidate = FMath::Max(VertexHeight[Next], FilledHeight[Current.Vertex]);

			if (Candidate < FilledHeight[Next])
			{
				FilledHeight[Next] = Candidate;
				Queue.HeapPush({ Candidate, Next });
			}
		}
	}

	// 未被淹到的顶点（完全孤立）退回自身高度
	for (int32 VertexId = 0; VertexId < VertexCount; ++VertexId)
	{
		if (FilledHeight[VertexId] == TNumericLimits<float>::Max())
		{
			FilledHeight[VertexId] = VertexHeight[VertexId];
		}
	}

	// ---------------------------------------------------------------
	// ③ 汇流累积
	// ---------------------------------------------------------------
	TArray<int32> Order;
	Order.SetNumUninitialized(VertexCount);
	for (int32 VertexId = 0; VertexId < VertexCount; ++VertexId)
	{
		Order[VertexId] = VertexId;
	}

	// 按填平后的高度**降序**处理，保证上游先算完再轮到下游
	Order.Sort([&FilledHeight](int32 A, int32 B)
	{
		if (FilledHeight[A] != FilledHeight[B]) { return FilledHeight[A] > FilledHeight[B]; }
		return A > B;
	});

	TArray<float> Flow = VertexWaterInput;
	TArray<int32> DownstreamLinkIndex;
	DownstreamLinkIndex.Init(INDEX_NONE, VertexCount);

	for (int32 VertexId : Order)
	{
		// ⚠️ 水一旦入海就到此为止，不再向下游传递。
		//
		// 不这么做的话，海洋顶点会接收所有上游的水，流量必然超过阈值，
		// 于是整片海都被判成河 —— 实测第一版就是这个症状：
		// 463 条河段里绝大多数画在了海里，陆地上反而只有 8% 临河。
		if (bIsOutlet[VertexId])
		{
			continue;
		}

		const FFlowKey MyKey{ FilledHeight[VertexId], VertexId };

		int32 BestLink = INDEX_NONE;
		FFlowKey BestKey = MyKey;

		TConstArrayView<FHexVertexTopology::FVertexLink> LinkView = Topology.GetLinks(VertexId);
		for (int32 LinkIndex = 0; LinkIndex < LinkView.Num(); ++LinkIndex)
		{
			const int32 Target = LinkView[LinkIndex].TargetVertex;
			const FFlowKey TargetKey{ FilledHeight[Target], Target };

			if (TargetKey.IsLowerThan(BestKey))
			{
				BestKey = TargetKey;
				BestLink = LinkIndex;
			}
		}

		if (BestLink != INDEX_NONE)
		{
			DownstreamLinkIndex[VertexId] = BestLink;
			Flow[LinkView[BestLink].TargetVertex] += Flow[VertexId];
		}
	}

	// ---------------------------------------------------------------
	// ④ 河流：流量进入高分位的边
	// ---------------------------------------------------------------
	// 又一次用分位数而不是绝对阈值 —— 流量的绝对值取决于降水定标，本身没有语义。
	// ---------------------------------------------------------------
	// 只统计内陆顶点：入海口的流量是整条水系的总和，属于极端值，
	// 让它参与定标会把阈值抬得离谱（和降水归一化踩的是同一个坑）。
	TArray<float> CandidateFlows;
	CandidateFlows.Reserve(VertexCount);
	for (int32 VertexId = 0; VertexId < VertexCount; ++VertexId)
	{
		if (!bIsOutlet[VertexId]
			&& DownstreamLinkIndex[VertexId] != INDEX_NONE
			&& Flow[VertexId] > 0.0f)
		{
			CandidateFlows.Add(Flow[VertexId]);
		}
	}

	float FlowThreshold = TNumericLimits<float>::Max();
	if (CandidateFlows.Num() > 0)
	{
		CandidateFlows.Sort();
		const int32 ThresholdIndex = FMath::Clamp(
			FMath::FloorToInt(Params.RiverFlowPercentile * CandidateFlows.Num()),
			0, CandidateFlows.Num() - 1);
		FlowThreshold = CandidateFlows[ThresholdIndex];
	}

	for (int32 VertexId = 0; VertexId < VertexCount; ++VertexId)
	{
		const int32 LinkIndex = DownstreamLinkIndex[VertexId];
		if (LinkIndex == INDEX_NONE || Flow[VertexId] < FlowThreshold)
		{
			continue;
		}

		const FHexVertexTopology::FVertexLink& Link = Topology.GetLinks(VertexId)[LinkIndex];

		const int32 HexIndex = Link.HexIndex;
		const int32 DirIndex = static_cast<int32>(Link.Direction);
		const int32 Neighbor = Grid.GetNeighbor(HexIndex, Link.Direction);

		// 至少要有一侧是陆地才算河 —— 两侧都是水的边是海，不是河
		const bool bTouchesLand =
			Context.IsHexLand(HexIndex)
			|| (Neighbor != INDEX_NONE && Context.IsHexLand(Neighbor));
		if (!bTouchesLand)
		{
			continue;
		}

		// 两侧同写 —— 与 FWorldMap::SetRiverOnEdge 同一约定，
		// 这样读取时不必去问邻居
		Context.HexRiverEdges[HexIndex] |= static_cast<uint8>(1u << DirIndex);

		if (Neighbor != INDEX_NONE)
		{
			const int32 OppositeDir = (DirIndex + 3) % HexDirectionCount;
			Context.HexRiverEdges[Neighbor] |= static_cast<uint8>(1u << OppositeDir);
		}
	}

	// ---------------------------------------------------------------
	// ⑤ 湖泊：被填平深度超阈值的格
	// ---------------------------------------------------------------
	// 一个格的六个角都被显著填高，说明它整个陷在洼地里 —— 那就是湖。
	// ---------------------------------------------------------------
	for (int32 HexIndex = 0; HexIndex < HexCount; ++HexIndex)
	{
		if (!Context.IsHexLand(HexIndex))
		{
			continue;
		}

		float FillDepthSum = 0.0f;
		int32 CornerCount = 0;

		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			int32 A, B;
			if (!Topology.GetEdgeVertices(HexIndex,
				static_cast<EHexDirection>(DirIndex), A, B))
			{
				continue;
			}
			FillDepthSum += (FilledHeight[A] - VertexHeight[A]);
			++CornerCount;
		}

		if (CornerCount > 0
			&& (FillDepthSum / CornerCount) > Params.LakeFillDepthThreshold)
		{
			Context.HexTerrain[HexIndex] = ETerrainType::Lake;
			Context.HexFeature[HexIndex] = EFeatureType::None;
			// ⚠️ 2026-09-24（ER-1-2）：湖泊是浅水水域，没有起伏。civilopedia「海岸与湖泊」是同一个地形页。
			//    原先这里不清起伏，每图约 27 格湖泊带着丘陵 / 山脉。
			Context.HexElevation[HexIndex] = EElevationType::Flat;
		}
	}

	// ---------------------------------------------------------------
	// ⑥ 泛滥平原：临河的平地
	// ---------------------------------------------------------------
	for (int32 HexIndex = 0; HexIndex < HexCount; ++HexIndex)
	{
		if (!Context.IsHexLand(HexIndex)
			|| Context.HexTerrain[HexIndex] == ETerrainType::Lake
			|| Context.HexRiverEdges[HexIndex] == 0
			|| Context.HexElevation[HexIndex] != EElevationType::Flat
			|| Context.HexFeature[HexIndex] != EFeatureType::None)
		{
			continue;
		}

		const ETerrainType Terrain = Context.HexTerrain[HexIndex];
		const bool bSuitable =
			Terrain == ETerrainType::Grassland ||
			Terrain == ETerrainType::Plains ||
			Terrain == ETerrainType::Desert;

		if (bSuitable && Stream.FRand() < Params.FloodplainChance)
		{
			Context.HexFeature[HexIndex] = EFeatureType::Floodplains;
		}
	}
}
