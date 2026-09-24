// 临时统计（2026-09-24 ER-2 验证用），跑完即删，不提交。

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/ResourceTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTmpLuxuryPlacementStats,
	"XW.Tmp.LuxuryPlacementStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTmpLuxuryPlacementStats::RunTest(const FString& Parameters)
{
	static const TCHAR* TerrainNames[] = { TEXT("草原"), TEXT("平原"), TEXT("沙漠"), TEXT("冻土"), TEXT("雪原"), TEXT("海岸"), TEXT("大洋"), TEXT("湖泊") };
	static const TCHAR* FeatureNames[] = { TEXT("无"), TEXT("森林"), TEXT("雨林"), TEXT("沼泽"), TEXT("绿洲"), TEXT("冰"), TEXT("泛滥平原"), TEXT("礁石"), TEXT("火山"), TEXT("火山土"), TEXT("地热裂缝") };
	static const TCHAR* ElevationNames[] = { TEXT("平地"), TEXT("丘陵"), TEXT("山脉") };

	const TArray<FResourceDefinition>& Defs = XWResources::GetAll();
	const int32 MapCount = 20;

	TArray<int32> PlacedSum, PlacedMin, PlacedMax, ZeroMaps, LegalSum;
	PlacedSum.Init(0, Defs.Num()); PlacedMin.Init(MAX_int32, Defs.Num());
	PlacedMax.Init(0, Defs.Num()); ZeroMaps.Init(0, Defs.Num()); LegalSum.Init(0, Defs.Num());
	TMap<FString, int64> Combos;
	int64 TotalHex = 0;

	const FMapGenerator Generator;
	for (int32 MapIndex = 0; MapIndex < MapCount; ++MapIndex)
	{
		FMapGenParams Params;
		Params.Seed = 1000 + MapIndex * 7919;
		Params.HexWidth = 420;   // 最大规格（参数表上限）
		Params.HexHeight = 270;
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		const int32 HexCount = Context.GetHexTileCount();
		TotalHex += HexCount;
		TArray<int32> Placed;
		Placed.Init(0, Defs.Num());

		for (int32 Hex = 0; Hex < HexCount; ++Hex)
		{
			const ETerrainType T = Context.HexTerrain[Hex];
			const EFeatureType F = Context.HexFeature[Hex];
			const EElevationType E = Context.HexElevation[Hex];
			const FString Key = FString::Printf(TEXT("%s,%s,%s"),
				TerrainNames[(int32)T], FeatureNames[(int32)F], ElevationNames[(int32)E]);
			Combos.FindOrAdd(Key) += 1;

			const bool bLand = Context.IsHexLand(Hex);
			for (int32 D = 0; D < Defs.Num(); ++D)
			{
				const FResourceDefinition& Def = Defs[D];
				const bool bAllowsWater = Def.AllowsWater();
				if (F == EFeatureType::Ice || F == EFeatureType::Volcano || F == EFeatureType::VolcanicSoil || F == EFeatureType::GeothermalFissure) { continue; }
				if (!bLand && !bAllowsWater) { continue; }
				if (Def.Matches(T, F, E)) { LegalSum[D] += 1; }
			}

			const int32 R = Context.HexResource.IsValidIndex(Hex) ? Context.HexResource[Hex] : INDEX_NONE;
			if (R != INDEX_NONE && Placed.IsValidIndex(R)) { Placed[R] += 1; }
		}

		for (int32 D = 0; D < Defs.Num(); ++D)
		{
			PlacedSum[D] += Placed[D];
			PlacedMin[D] = FMath::Min(PlacedMin[D], Placed[D]);
			PlacedMax[D] = FMath::Max(PlacedMax[D], Placed[D]);
			if (Placed[D] == 0) { ZeroMaps[D] += 1; }
		}
	}

	FString Out = FString::Printf(TEXT("maps=%d totalhex=%lld\n[resources]\nid,name,class,legal_avg,placed_avg,placed_min,placed_max,zero_maps\n"), MapCount, TotalHex);
	for (int32 D = 0; D < Defs.Num(); ++D)
	{
		Out += FString::Printf(TEXT("%s,%s,%d,%.1f,%.1f,%d,%d,%d\n"),
			*Defs[D].Name.ToString(), *Defs[D].DisplayName, (int32)Defs[D].Class,
			LegalSum[D] / (float)MapCount, PlacedSum[D] / (float)MapCount,
			PlacedMin[D], PlacedMax[D], ZeroMaps[D]);
	}
	Out += TEXT("[combos]\nterrain,feature,elevation,avg_per_map\n");
	Combos.ValueSort([](int64 A, int64 B) { return A > B; });
	for (const TPair<FString, int64>& Pair : Combos)
	{
		Out += FString::Printf(TEXT("%s,%.1f\n"), *Pair.Key, Pair.Value / (double)MapCount);
	}

	FFileHelper::SaveStringToFile(Out,
		TEXT("C:/Users/32292/AppData/Local/Temp/claude/E--epic-XW/34838df6-2366-4b84-a5ea-2da4ac1d7b8f/scratchpad/lux_stats6.csv"),
		FFileHelper::EEncodingOptions::ForceUTF8);
	return true;
}
