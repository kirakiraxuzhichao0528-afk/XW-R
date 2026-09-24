// 临时统计（2026-09-25 ER-4-4 验证用），跑完即删，不提交。

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Hex/HexGrid.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/LandmarkTypes.h"
#include "MapGen/WorldMapBuilder.h"
#include "Movement/MovementRules.h"
#include "World/YieldTypes.h"
#include "World/NeutralSkillPool.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTmpLandmarkPlacementStats,
	"XW.Tmp.LandmarkPlacementStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTmpLandmarkPlacementStats::RunTest(const FString& Parameters)
{
	const TArray<FLandmarkDef>& Defs = XWLandmarks::GetAll();
	FString Out;

	const int32 Sizes[2][2] = { { 168, 108 }, { 420, 270 } };
	for (int32 S = 0; S < 2; ++S)
	{
		const int32 MapCount = 20;
		TArray<int32> DefHits; DefHits.Init(0, Defs.Num());
		int32 TotalMin = MAX_int32, TotalMax = 0, TotalSum = 0;
		int32 ClassMin[5], ClassMax[5];
		for (int32 c = 0; c < 5; ++c) { ClassMin[c] = MAX_int32; ClassMax[c] = 0; }
		int32 BadShapes = 0, BadDistance = 0, UncoveredContinentMaps = 0, MinDist = MAX_int32;
		int64 Retries = 0;

		for (int32 MapIndex = 0; MapIndex < MapCount; ++MapIndex)
		{
			FMapGenParams Params;
			Params.Seed = 1000 + MapIndex * 7919;
			Params.HexWidth = Sizes[S][0];
			Params.HexHeight = Sizes[S][1];
			const FMapGenerator Generator;
			FMapGenContext Context;
			Generator.Generate(Params, Context);
			const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

			const int32 N = Context.LandmarkShapes.Num();
			TotalMin = FMath::Min(TotalMin, N); TotalMax = FMath::Max(TotalMax, N); TotalSum += N;
			Retries += Context.LandmarkPlacementRetries;

			int32 PerClass[5] = { 0, 0, 0, 0, 0 };
			for (int32 i = 0; i < N; ++i)
			{
				const int32 D = Context.LandmarkDefIndices[i];
				DefHits[D] += 1;
				PerClass[(int32)Defs[D].Class] += 1;
				const TArray<int32>& Shape = Context.LandmarkShapes[i];
				if (Shape.Num() != Defs[D].TileCount) { ++BadShapes; }
				// 连通性
				for (int32 k = 1; k < Shape.Num(); ++k)
				{
					bool bLinked = false;
					for (int32 j = 0; j < Shape.Num(); ++j)
					{
						if (j != k && Grid.GetDistance(Shape[j], Shape[k]) == 1) { bLinked = true; break; }
					}
					if (!bLinked) { ++BadShapes; }
				}
				for (int32 j = 0; j < i; ++j)
				{
					for (int32 A : Shape) for (int32 B : Context.LandmarkShapes[j])
					{
						const int32 Dist = Grid.GetDistance(A, B);
						MinDist = FMath::Min(MinDist, Dist);
						if (Dist < Params.LandmarkMinDistance) { ++BadDistance; }
					}
				}
			}
			for (int32 c = 0; c < 5; ++c)
			{
				ClassMin[c] = FMath::Min(ClassMin[c], PerClass[c]);
				ClassMax[c] = FMath::Max(ClassMax[c], PerClass[c]);
			}

			// 每块够大的大陆有没有
			TArray<bool> Covered; Covered.Init(false, Context.ContinentSizes.Num());
			for (const TArray<int32>& Shape : Context.LandmarkShapes)
				for (int32 T : Shape)
				{
					const int32 C = Context.HexContinentId[T];
					if (Covered.IsValidIndex(C)) { Covered[C] = true; }
				}
			for (int32 C = 0; C < Context.ContinentSizes.Num(); ++C)
			{
				if (Context.ContinentSizes[C] >= Params.LandmarkContinentMinSize && !Covered[C]) { ++UncoveredContinentMaps; break; }
			}
		}

		Out += FString::Printf(TEXT("[size %dx%d] maps=%d total min/avg/max=%d/%.1f/%d retries=%lld badShapes=%d badDistance=%d minDist=%d mapsWithUncoveredBigContinent=%d\n"),
			Sizes[S][0], Sizes[S][1], MapCount, TotalMin, TotalSum / (float)MapCount, TotalMax, Retries, BadShapes, BadDistance, MinDist, UncoveredContinentMaps);
		Out += TEXT("class min/max: ");
		for (int32 c = 0; c < 5; ++c)
		{
			Out += FString::Printf(TEXT("%s %d/%d  "), GetLandmarkClassName((ELandmarkClass)c), ClassMin[c], ClassMax[c]);
		}
		Out += TEXT("\n");
		for (int32 D = 0; D < Defs.Num(); ++D)
		{
			Out += FString::Printf(TEXT("  %s %s %d/%d\n"), GetLandmarkClassName(Defs[D].Class), *Defs[D].DisplayName, DefHits[D], MapCount);
		}
	}

	// --- 地块效果核对（ER-4-5a）：默认尺寸 5 个种子 ---
	{
		int32 Checked = 0, WorkableBad = 0, PassBad = 0, AdjChecked = 0, AdjBad = 0;
		const FYieldTable& Table = FYieldTable::GetPlaceholder();
		FMovementCostParams MoveParams;
		for (int32 MapIndex = 0; MapIndex < 5; ++MapIndex)
		{
			FMapGenParams Params;
			Params.Seed = 1000 + MapIndex * 7919;
			const FMapGenerator Generator;
			FMapGenContext Context;
			Generator.Generate(Params, Context);
			FWorldGenResult Result;
			XWWorldMapBuilder::Build(Context, Result);
			const FWorldMap& Map = Result.Map;
			TArray<int32> Nb;
			for (const FLandmarkInstance& Inst : Result.Landmarks)
			{
				const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
				for (int32 T : Inst.Tiles)
				{
					++Checked;
					const FTile& Tile = Map.GetTile(T);
					if (XWLandmarks::Find(Tile.Landmark) != Def) { ++WorkableBad; continue; }
					const FYields Y = Table.ComputeTileYields(Map, T);
					const FYields Expect = Def->bWorkable ? Def->TileYields : FYields();
					for (int32 k = 0; k < (int32)EYieldType::Num; ++k)
						if (!FMath::IsNearlyEqual(Y.Values[k], Expect.Values[k])) { ++WorkableBad; break; }
					const bool bPass = XWMovement::IsPassable(Tile, MoveParams);
					// 水上的神迹本来就不可通行（陆上单位），只核陆地
					if (!Tile.IsWater() && Tile.Elevation != EElevationType::Mountains && bPass != Def->bWorkable) { ++PassBad; }
				}
				// 相邻：挑只挨着这一个神迹的非神迹格
				Map.GetGrid().GetNeighbors(Inst.Tiles[0], Nb);
				for (int32 N : Nb)
				{
					const FTile& NT = Map.GetTile(N);
					if (NT.Landmark.IsValid()) { continue; }
					TArray<int32> Nb2; Map.GetGrid().GetNeighbors(N, Nb2);
					int32 Distinct = 0; FLandmarkId Last;
					for (int32 M : Nb2) { const FLandmarkId L = Map.GetTile(M).Landmark; if (L.IsValid() && L != Last) { Last = L; ++Distinct; } }
					if (Distinct != 1) { continue; }
					++AdjChecked;
					const FYields With = Table.ComputeTileYields(Map, N);
					const FYields Without = Table.ComputeTileYields(NT);
					FYields Expect = Def->AdjacentYields;
					if (Def->HasEffect(ELandmarkEffect::DoubleAdjacentTerrain)) { Expect += Table.TerrainYields[(int32)NT.Terrain]; }
					for (int32 k = 0; k < (int32)EYieldType::Num; ++k)
					{
						const float Diff = FMath::Max(0.0f, With.Values[k]) - FMath::Max(0.0f, Without.Values[k]);
						if (!FMath::IsNearlyEqual(Diff, Expect.Values[k])) { ++AdjBad; break; }
					}
				}
			}
		}
		Out += FString::Printf(TEXT("[effects] landmarkTiles=%d yieldOrIdBad=%d passBad=%d adjacentChecked=%d adjacentBad=%d\n"),
			Checked, WorkableBad, PassBad, AdjChecked, AdjBad);
	}

	// --- 术式分配核对（ER-4-3b）：两种尺寸各 20 种子 ---
	{
		int32 Maps = 0, CoverBad = 0, DupBad = 0, ShapeBad = 0;
		int32 SMin = MAX_int32, SMax = 0, AMin = MAX_int32, AMax = 0, TSMin = MAX_int32, TSMax = 0, TAMin = MAX_int32, TAMax = 0;
		for (int32 S = 0; S < 2; ++S)
		for (int32 MapIndex = 0; MapIndex < 20; ++MapIndex)
		{
			FMapGenParams Params;
			Params.Seed = 1000 + MapIndex * 7919;
			Params.HexWidth = Sizes[S][0];
			Params.HexHeight = Sizes[S][1];
			const FMapGenerator Generator;
			FMapGenContext Context;
			Generator.Generate(Params, Context);
			FWorldGenResult Result;
			XWWorldMapBuilder::Build(Context, Result);
			++Maps;
			TSet<FName> Seen; int32 Total = 0; int32 SUsed = 0, AUsed = 0;
			for (const FLandmarkInstance& Inst : Result.Landmarks)
			{
				const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
				int32 s = 0, a = 0;
				for (FName Id : Inst.RewardSkills)
				{
					++Total; if (Seen.Contains(Id)) { ++DupBad; } Seen.Add(Id);
					const FNeutralSkillRef* Ref = XWNeutralSkills::Find(Id);
					if (Ref && Ref->Grade == ENeutralSkillGrade::S) { ++s; } else { ++a; }
				}
				SUsed += s; AUsed += a;
				const int32 ExpS = (Def->Reward == ELandmarkReward::DoubleS ? 2 : 1) + (Def->bExtraReward ? 1 : 0);
				const int32 ExpA = (Def->Reward == ELandmarkReward::DoubleS ? 0 : 2);
				if (s != ExpS || a != ExpA) { ++ShapeBad; }
			}
			int32 TS = 0, TA = 0;
			for (FName Id : Result.TreasureSkills)
			{
				++Total; if (Seen.Contains(Id)) { ++DupBad; } Seen.Add(Id);
				const FNeutralSkillRef* Ref = XWNeutralSkills::Find(Id);
				if (Ref && Ref->Grade == ENeutralSkillGrade::S) { ++TS; } else { ++TA; }
			}
			if (Total != XWNeutralSkills::GetAll().Num() || Seen.Num() != Total) { ++CoverBad; }
			SMin = FMath::Min(SMin, SUsed); SMax = FMath::Max(SMax, SUsed); AMin = FMath::Min(AMin, AUsed); AMax = FMath::Max(AMax, AUsed);
			TSMin = FMath::Min(TSMin, TS); TSMax = FMath::Max(TSMax, TS); TAMin = FMath::Min(TAMin, TA); TAMax = FMath::Max(TAMax, TA);
		}
		Out += FString::Printf(TEXT("[rewards] maps=%d coverBad=%d dupBad=%d shapeBad=%d landmarkS=%d~%d landmarkA=%d~%d treasureS=%d~%d treasureA=%d~%d\n"),
			Maps, CoverBad, DupBad, ShapeBad, SMin, SMax, AMin, AMax, TSMin, TSMax, TAMin, TAMax);
	}

	FFileHelper::SaveStringToFile(Out,
		TEXT("C:/Users/32292/AppData/Local/Temp/claude/E--epic-XW/34838df6-2366-4b84-a5ea-2da4ac1d7b8f/scratchpad/landmark_stats.txt"),
		FFileHelper::EEncodingOptions::ForceUTF8);
	return true;
}
