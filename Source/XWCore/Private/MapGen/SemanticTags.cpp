// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/SemanticTags.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"

namespace XWSemanticRules
{
	namespace
	{
		// -------------------------------------------------------------
		// 「最大的大陆」
		// -------------------------------------------------------------
		void EvaluateLargestContinent(const FMapGenContext& Context, FSemanticTagTable& Tags)
		{
			int32 BestId = INDEX_NONE;
			int32 BestSize = -1;
			for (int32 Id = 0; Id < Context.ContinentSizes.Num(); ++Id)
			{
				if (Context.ContinentSizes[Id] > BestSize)
				{
					BestSize = Context.ContinentSizes[Id];
					BestId = Id;
				}
			}
			if (BestId != INDEX_NONE)
			{
				Tags.Add(FName(TEXT("LargestContinent")),
					ESemanticTargetType::Continent, BestId);
			}
		}

		// -------------------------------------------------------------
		// 「{文明X} 所在的大陆」—— 带参数的标签，Subject 记录是关于谁的
		// -------------------------------------------------------------
		void EvaluateCivContinent(const FMapGenContext& Context, FSemanticTagTable& Tags)
		{
			for (int32 CivIndex = 0; CivIndex < Context.StartPositions.Num(); ++CivIndex)
			{
				const int32 StartTile = Context.StartPositions[CivIndex];
				if (Context.HexContinentId.IsValidIndex(StartTile))
				{
					Tags.Add(FName(TEXT("CivContinent")),
						ESemanticTargetType::Continent,
						Context.HexContinentId[StartTile],
						CivIndex);
				}
			}
		}

		// -------------------------------------------------------------
		// 「孤岛文明」—— 所在大陆上只有它一个文明
		// -------------------------------------------------------------
		// 这条标签的价值：事件系统可以写「被海隔绝的文明陷入了偏执」，
		// 而不必关心这局是谁被孤立了。
		// -------------------------------------------------------------
		void EvaluateIsolatedCiv(const FMapGenContext& Context, FSemanticTagTable& Tags)
		{
			// 先统计每块大陆上有几个文明
			TMap<int32, int32> CivsPerContinent;
			for (int32 StartTile : Context.StartPositions)
			{
				if (Context.HexContinentId.IsValidIndex(StartTile))
				{
					++CivsPerContinent.FindOrAdd(Context.HexContinentId[StartTile]);
				}
			}

			for (int32 CivIndex = 0; CivIndex < Context.StartPositions.Num(); ++CivIndex)
			{
				const int32 StartTile = Context.StartPositions[CivIndex];
				if (!Context.HexContinentId.IsValidIndex(StartTile))
				{
					continue;
				}
				const int32 ContinentId = Context.HexContinentId[StartTile];
				if (CivsPerContinent.FindRef(ContinentId) == 1)
				{
					Tags.Add(FName(TEXT("IsolatedCiv")),
						ESemanticTargetType::StartPosition, CivIndex, CivIndex);
				}
			}
		}

		// -------------------------------------------------------------
		// 「{神迹X} 所在的大陆」
		// -------------------------------------------------------------
		void EvaluateLandmarkContinent(const FMapGenContext& Context, FSemanticTagTable& Tags)
		{
			for (int32 LandmarkIndex = 0;
				LandmarkIndex < Context.LandmarkTiles.Num(); ++LandmarkIndex)
			{
				const int32 TileIndex = Context.LandmarkTiles[LandmarkIndex];
				if (Context.HexContinentId.IsValidIndex(TileIndex))
				{
					Tags.Add(FName(TEXT("LandmarkContinent")),
						ESemanticTargetType::Continent,
						Context.HexContinentId[TileIndex],
						LandmarkIndex);
				}
			}
		}

		// -------------------------------------------------------------
		// 「最偏远的神迹」—— 离所有文明起始点的距离之和最大
		// -------------------------------------------------------------
		// 这正是「南方那座旧日遗迹」那类事件要引用的东西：
		// 一个谁都够不太着、适合放危险东西的地方。
		// -------------------------------------------------------------
		void EvaluateMostRemoteLandmark(const FMapGenContext& Context, FSemanticTagTable& Tags)
		{
			if (Context.LandmarkTiles.Num() == 0 || Context.StartPositions.Num() == 0)
			{
				return;
			}

			const FHexGrid Grid(
				Context.GetParams().HexWidth, Context.GetParams().HexHeight);

			int32 BestTile = INDEX_NONE;
			int32 BestTotalDistance = -1;

			for (int32 TileIndex : Context.LandmarkTiles)
			{
				int32 TotalDistance = 0;
				for (int32 StartTile : Context.StartPositions)
				{
					TotalDistance += Grid.GetDistance(TileIndex, StartTile);
				}
				if (TotalDistance > BestTotalDistance)
				{
					BestTotalDistance = TotalDistance;
					BestTile = TileIndex;
				}
			}

			if (BestTile != INDEX_NONE)
			{
				Tags.Add(FName(TEXT("MostRemoteLandmark")),
					ESemanticTargetType::Tile, BestTile);
			}
		}
	}

	const TArray<FSemanticRule>& GetDefaultRules()
	{
		// 五条示例规则。
		// **新增一种"地方"只需往这个列表里加一条**，生成器的其他部分一律不动。
		static const TArray<FSemanticRule> Rules = []()
		{
			TArray<FSemanticRule> Result;
			Result.Add({ FName(TEXT("LargestContinent")), &EvaluateLargestContinent });
			Result.Add({ FName(TEXT("CivContinent")), &EvaluateCivContinent });
			Result.Add({ FName(TEXT("IsolatedCiv")), &EvaluateIsolatedCiv });
			Result.Add({ FName(TEXT("LandmarkContinent")), &EvaluateLandmarkContinent });
			Result.Add({ FName(TEXT("MostRemoteLandmark")), &EvaluateMostRemoteLandmark });
			return Result;
		}();

		return Rules;
	}
}
