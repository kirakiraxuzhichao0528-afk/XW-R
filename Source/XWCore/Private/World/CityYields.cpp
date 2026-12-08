// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityYields.h"
#include "Entity/BuildingTypes.h"
#include "Entity/LifeStage.h"
#include "World/AIRules.h"
#include "World/ImprovementTypes.h"

#include "World/LandmarkTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "World/WorldMap.h"
#include "World/ProductionQueue.h"
#include "Core/XWText.h"

namespace XWCityYields
{

bool IsTileWorkable(const FTile& Tile, bool bCityWorksWater)
{
	// 山脉不可工作（但它给相邻加成）
	if (Tile.Elevation == EElevationType::Mountains)
	{
		return false;
	}

	// 不可通行的神迹（余辉 / 启示 / 灾厄等）不可工作
	if (Tile.Landmark.IsValid())
	{
		const FLandmarkDef* Landmark = XWLandmarks::Find(Tile.Landmark);
		if (!Landmark || !Landmark->bWorkable)
		{
			return false;
		}
	}

	// 水域：城里有船坞（带 WaterWork 标签的楼）才能工作
	if (Tile.IsWater() && !bCityWorksWater)
	{
		return false;
	}

	// 堤坝、水渠：不要人、不出产，占着这一格
	if (const FImprovementDef* Imp = XWImprovements::Find(Tile.Improvement); Imp && Imp->bNoWorker)
	{
		return false;
	}

	return true;
}

FYields ComputeCityYields(FCityHandle CityHandle,
	const FCityRegistry& Cities, const FWorldMap& Map, const FYieldTable& Table,
	const FCityGrowthParams& GrowthParams, const FCivilizationProgress* Viewer)
{
	FYields Total;

	const FCity* City = Cities.Find(CityHandle);
	if (!City || !Map.GetGrid().IsValidIndex(City->CenterTile))
	{
		return Total;
	}

	// --- 城市中心：永远算进来，且不占市民 ---
	// 否则人口 1 的城会因为唯一的市民必须站在中心而产出为零。
	Total += Table.ComputeTileYields(Map, City->CenterTile, Viewer);

	// 城市中心的保底产出：无论脚下是什么地形，都得能活下去。
	// 沿用文明6 的思路 —— 建在雪原上的城也不该饿死。
	//
	// ⚠️ 保底值走参数，别写死在这里：AutoAssignCitizens 算温饱线也用它，
	//    写成两份互不知情的副本、改的时候只改一处，就会出现
	//    "分配时以为吃得饱、结算时却是负的"。
	Total.Values[static_cast<int32>(EYieldType::Food)] =
		FMath::Max(Total.Get(EYieldType::Food), GrowthParams.CityCenterFoodFloor);
	Total.Values[static_cast<int32>(EYieldType::Production)] =
		FMath::Max(Total.Get(EYieldType::Production), GrowthParams.CityCenterProductionFloor);
	// ⚠️ 宫殿（王座）的产出**不在这里**：它走楼的加成（`World/BuildingModifiers` 认首都）。
	//    两边都算的话产出会被**算两遍** —— 而且没有任何测试报警，
	//    因为没人断言过宫殿的精确产出。单一来源，别在这里补回来。


	// --- 各市民工作的地块（按人的句柄排了再加：浮点累加要定序）---
	TArray<FPersonHandle> Workers;
	City->WorkAssignments.GetKeys(Workers);
	Workers.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
	for (FPersonHandle Worker : Workers)
	{
		const int32 TileIndex = City->WorkAssignments[Worker];
		if (!Map.GetGrid().IsValidIndex(TileIndex))
		{
			continue;
		}
		Total += Table.ComputeTileYields(Map, TileIndex, Viewer);
	}

	return Total;
}

void UnassignCitizen(FCityHandle CityHandle, FPersonHandle Citizen, FCityRegistry& Cities)
{
	if (FCity* City = Cities.Find(CityHandle))
	{
		City->WorkAssignments.Remove(Citizen);
	}
}

FString CheckWorkTile(FCityHandle CityHandle, int32 TileIndex, const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
	const FCityFoundingParams& FoundingParams, const FDistrictRegistry& Districts, const TSet<int32>* HomeWorkable)
{
	const FCity* City = Cities.Find(CityHandle);
	if (!City) { return XWText::Str(TEXT("Work.NoCity")); }
	if (!Grid.IsValidIndex(TileIndex)) { return XWText::Str(TEXT("Work.NoTile")); }
	if (TileIndex == City->CenterTile) { return XWText::Str(TEXT("Work.Center")); }
	TArray<int32> Workable;
	Cities.GetWorkableTiles(CityHandle, Grid, FoundingParams, Workable);
	if (!Workable.Contains(TileIndex)) { return XWText::Str(TEXT("Work.OutOfRange")); }
	if (Cities.GetTileOwner(TileIndex) != CityHandle) { return XWText::Str(TEXT("Work.NotOwned")); }
	if (!IsTileWorkable(Map.GetTile(TileIndex), Districts.CityHasBuildingTag(CityHandle, TEXT("WaterWork"))) && !(HomeWorkable && HomeWorkable->Contains(TileIndex))) { return XWText::Str(TEXT("Work.Unworkable")); }
	if (Map.HasConstructedWonder(TileIndex)) { return XWText::Str(TEXT("Work.Wonder")); }
	if (Districts.HasDistrictAt(TileIndex)) { return XWText::Str(TEXT("Work.District")); }
	TSet<int32> Reserved;
	XWProduction::GetReservedTiles(Cities, Reserved);
	if (Reserved.Contains(TileIndex)) { return XWText::Str(TEXT("Work.Reserved")); }
	return FString();
}

namespace
{
	/** 派工的一个候选：一格地，或楼里的一个空工作位 */
	struct FCandidate
	{
		int32 TileIndex;
		float Score;
		float Food;
		bool bTaken = false;
		/** 楼的一个空工作位：派到这里 = 进楼工作，不占地 */
		FDistrictHandle Post;
	};

	/** 派工候选之一：工作范围里本城领土上、没人在耕、能耕的空闲地块，按产出权重评分 */
	void AddTileCandidates(FCityHandle CityHandle, const FCity* City, const FCityRegistry& Cities,
		const FWorldMap& Map, const FHexGrid& Grid, const FCityFoundingParams& FoundingParams, const FYieldTable& Table,
		const FDistrictRegistry* Districts, const TSet<int32>* HomeWorkable, TFunctionRef<bool(int32)> IsBlocked,
		const FCivilization* Civ, const FCivilizationProgress* Viewer, TArray<FCandidate>& Candidates)
	{
		const bool bWorksWater = Districts && Districts->CityHasBuildingTag(CityHandle, TEXT("WaterWork"));   // 船坞
		TArray<int32> Workable;
		Cities.GetWorkableTiles(CityHandle, Grid, FoundingParams, Workable);

		TSet<int32> Taken;
		for (const TPair<FPersonHandle, int32>& Assignment : City->WorkAssignments)
		{
			Taken.Add(Assignment.Value);
		}

		Candidates.Reserve(Workable.Num());

		for (int32 TileIndex : Workable)
		{
			if (TileIndex == City->CenterTile || Taken.Contains(TileIndex))
			{
				continue;
			}

			// 只能工作自己领土内的格
			if (Cities.GetTileOwner(TileIndex) != CityHandle)
			{
				continue;
			}

			const FTile& Tile = Map.GetTile(TileIndex);
			if ((!IsTileWorkable(Tile, bWorksWater) && !(HomeWorkable && HomeWorkable->Contains(TileIndex))) || Map.HasConstructedWonder(TileIndex) || IsBlocked(TileIndex))   // 构筑神迹格、区域格、在建占着的格不能工作；本国放开的格能（哈斯塔的山）
			{
				continue;
			}

			const FYields Yields = Table.ComputeTileYields(Map, TileIndex, Viewer);

			// ⚠️ 贪心评分，不做全局最优 —— 每回合会为每座城调用这个函数。
			//    权重读 `AIRules.csv` 的「产出权重」；食物权重最高：早期不长人口什么都免谈。
			const float Score = XWAIRules::WeightedYield(Yields, Civ);   // 定了方针按方针调

			Candidates.Add({ TileIndex, Score, Yields.Get(EYieldType::Food), false });
		}
	}

	/** 派工候选之二：楼的空工作位，每个空位一个候选，分 = 这一级楼的「每个工作的人加」按产出权重折算 */
	void AddPostCandidates(FCityHandle CityHandle, const FDistrictRegistry* Districts, const FCivilization* Civ, TArray<FCandidate>& Candidates)
	{
		TArray<FDistrictHandle> Posts;
		Districts->GetDistrictsOf(CityHandle, Posts);
		for (FDistrictHandle DH : Posts)
		{
			const FDistrict* D = Districts->Find(DH);
			const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
			if (!Def || Def->WorkerYields.IsZero()) { continue; }
			const float Score = XWAIRules::WeightedYield(Def->WorkerYields, Civ);
			for (int32 Free = Districts->GetFreeSpecialistSlots(DH); Free > 0; --Free)
			{
				FCandidate Slot{ D->TileIndex, Score, Def->WorkerYields.Get(EYieldType::Food), false };
				Slot.Post = DH;
				Candidates.Add(Slot);
			}
		}
	}

	/**
	 * 派工前的温饱线：城市中心的食物是白得的，已在工作的市民（耕地的、楼里的）也已经在贡献，
	 * 减去全城人口的口粮
	 */
	float ComputeFoodBalance(FCityHandle CityHandle, const FCity* City, const FWorldMap& Map, const FYieldTable& Table,
		const FCityGrowthParams& GrowthParams, const FDistrictRegistry* Districts, const FCivilizationProgress* Viewer)
	{
		float FoodBalance = 0.0f;
		{
			const FYields CenterYields = Table.ComputeTileYields(Map, City->CenterTile, Viewer);
			FoodBalance += FMath::Max(CenterYields.Get(EYieldType::Food),
				GrowthParams.CityCenterFoodFloor);

			TArray<FPersonHandle> Workers;   // 按人的句柄排了再加：浮点累加要定序
			City->WorkAssignments.GetKeys(Workers);
			Workers.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
			for (FPersonHandle Worker : Workers)
			{
				const int32 TileIndex = City->WorkAssignments[Worker];
				if (Map.GetGrid().IsValidIndex(TileIndex))
				{
					FoodBalance += Table.ComputeTileYields(
						Map, TileIndex, Viewer).Get(EYieldType::Food);
				}
			}
			if (Districts)   // 已在楼里工作的人的每人产出（船坞的粮）
			{
				TArray<FDistrictHandle> Posts;
				Districts->GetDistrictsOf(CityHandle, Posts);
				for (FDistrictHandle DH : Posts)
				{
					const FDistrict* D = Districts->Find(DH);
					const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
					if (Def) { FoodBalance += FMath::Min(D->Workers.Num(), Districts->GetSpecialistSlots(DH)) * Def->WorkerYields.Get(EYieldType::Food); }
				}
			}

			FoodBalance -= City->GetPopulation() * GrowthParams.FoodPerCitizen;
		}
		return FoodBalance;
	}

	/** 给一个市民挑候选：饿着只认食物，吃饱了取综合评分最高的（Candidates 已按分降序排过）；没有空闲的返回 INDEX_NONE */
	int32 PickCandidate(const TArray<FCandidate>& Candidates, bool bStarving)
	{
		int32 BestIndex = INDEX_NONE;
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			if (Candidates[Index].bTaken)
			{
				continue;
			}

			if (BestIndex == INDEX_NONE)
			{
				BestIndex = Index;
				continue;
			}

			if (bStarving)
			{
				// 饿着的时候只认食物。多的生产力救不了命。
				// 食物相同时用综合评分与格号打破平局（保证确定性）。
				const FCandidate& Best = Candidates[BestIndex];
				const FCandidate& Cur = Candidates[Index];
				if (Cur.Food > Best.Food)
				{
					BestIndex = Index;
				}
			}
			else
			{
				// 吃饱了才谈别的。Candidates 已按综合评分降序排过，
				// 所以第一个未被占用的就是最优。
				break;
			}
		}
		return BestIndex;
	}
}

void AutoAssignCitizens(FCityHandle CityHandle,
	FCityRegistry& Cities, const FEntityRegistry& Entities,
	const FWorldMap& Map, const FHexGrid& Grid,
	const FCityFoundingParams& FoundingParams, const FYieldTable& Table,
	const FCityGrowthParams& GrowthParams, FDistrictRegistry* Districts, const TSet<FPersonHandle>* Away, const TSet<int32>* HomeWorkable)
{
	FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return;
	}

	// 不耕地的人：在楼里工作的；未成年；在办历练的；化身（主角不自动派工）。手上有地的收回来，下面派工也跳过
	// （免得在楼里工作的人既拿楼里的产出又占着一格地）
	auto IsSpecialist = [Districts, Away, &Entities](FPersonHandle Citizen)
	{
		const FPerson* P = Entities.FindPerson(Citizen);
		return (P && (!XWLifeStage::IsAdult(*P) || P->bProtagonist)) || (Districts && Districts->GetSpecialistDistrict(Citizen).IsSet()) || (Away && Away->Contains(Citizen));
	};
	for (FPersonHandle Citizen : City->Citizens)
	{
		if (IsSpecialist(Citizen)) { City->WorkAssignments.Remove(Citizen); }
	}

	// 区域格（建成的）和在建占着的格不能耕：正在耕的收回来，下面重新派
	TSet<int32> Reserved;
	XWProduction::GetReservedTiles(Cities, Reserved);
	auto IsBlocked = [Districts, &Reserved](int32 TileIndex) { return Reserved.Contains(TileIndex) || (Districts && Districts->HasDistrictAt(TileIndex)); };
	for (auto It = City->WorkAssignments.CreateIterator(); It; ++It)
	{
		if (IsBlocked(It->Value)) { It.RemoveCurrent(); }
	}

	// 资源显示：按这座城所属文明看得见的资源评分
	const FCivilization* Civ = Entities.FindCivilization(City->Civilization);
	const FCivilizationProgress* Viewer = Civ ? &Civ->Progress : nullptr;

	// 先收集可用的空闲地块与它们的评分
	TArray<FCandidate> Candidates;
	AddTileCandidates(CityHandle, City, Cities, Map, Grid, FoundingParams, Table, Districts, HomeWorkable, IsBlocked, Civ, Viewer, Candidates);

	// 楼的空工作位（派工一个入口）：每个空位一个候选，分 = 这一级楼的「每个工作的人加」按产出权重折算；
	// 没有每人产出的楼（城墙守卫、隐修）不在这里派，留给规则兜底按岗位看
	if (Districts)
	{
		AddPostCandidates(CityHandle, Districts, Civ, Candidates);
	}

	if (Candidates.Num() == 0)
	{
		return;
	}

	// 排序只为**确定性**：同分按格号，保证同样的局面每次结果相同。
	// 真正挑哪一块由下面的两段式决定。
	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		if (A.Score != B.Score) { return A.Score > B.Score; }
		return A.TileIndex < B.TileIndex;
	});

	// ---------------------------------------------------------------
	// 先算温饱线
	// ---------------------------------------------------------------
	float FoodBalance = ComputeFoodBalance(CityHandle, City, Map, Table, GrowthParams, Districts, Viewer);

	// ---------------------------------------------------------------
	// 逐个派人：净食物不到 AssignFoodSurplus 时只看食物，够了才按综合评分挑（只在「为负时」看食物的话，立了非粮食的方针就只剩 0 余粮、人长不起来）
	// ---------------------------------------------------------------
	// 遍历市民按 Citizens 数组顺序，同样是为了确定性。
	for (FPersonHandle Citizen : City->Citizens)
	{
		if (City->WorkAssignments.Contains(Citizen) || IsSpecialist(Citizen))
		{
			continue;
		}

		const bool bStarving = FoodBalance < GrowthParams.AssignFoodSurplus;

		const int32 BestIndex = PickCandidate(Candidates, bStarving);

		if (BestIndex == INDEX_NONE)
		{
			break;   // 没有空闲地块了，剩下的人只能闲着
		}

		Candidates[BestIndex].bTaken = true;
		FoodBalance += Candidates[BestIndex].Food;
		if (Candidates[BestIndex].Post.IsSet())
		{
			Districts->AssignSpecialist(Candidates[BestIndex].Post, Citizen);
		}
		else
		{
			City->WorkAssignments.Add(Citizen, Candidates[BestIndex].TileIndex);
		}
	}
}

} // namespace XWCityYields
