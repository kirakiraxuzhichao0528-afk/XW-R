// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/WorldContentPasses.h"

#include "World/LandmarkTypes.h"
#include "World/SignatureSkills.h"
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
		0.0f,   // 安抚物：不上地图（ER-6-11g pre-1，只靠挖宝获得）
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
			//    ⚠️ 只对安抚物：奖励 / 战略 / 奇珍放不满用户定「倒是还好」。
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

namespace
{
	/** 一格能不能当这种神迹的一部分（整块「挨着什么」由 GroupFitsSite 判） */
	bool TileFitsSite(const FMapGenContext& Context, int32 Index, ELandmarkSite Site, bool bAnchor)
	{
		const ETerrainType Terrain = Context.HexTerrain[Index];
		const EFeatureType Feature = Context.HexFeature[Index];
		const EElevationType Elevation = Context.HexElevation[Index];
		const bool bLand = Context.IsHexLand(Index) && Terrain != ETerrainType::Lake;
		const bool bLandNotMountain = bLand && Elevation != EElevationType::Mountains;

		switch (Site)
		{
		case ELandmarkSite::Coast:         return Terrain == ETerrainType::Coast && Feature != EFeatureType::Ice;
		case ELandmarkSite::Ocean:         return Terrain == ETerrainType::Ocean && Feature != EFeatureType::Ice;
		case ELandmarkSite::Lake:          return Terrain == ETerrainType::Lake;
		case ELandmarkSite::FlatGrassland: return bLandNotMountain && Terrain == ETerrainType::Grassland && Elevation == EElevationType::Flat;
		case ELandmarkSite::FlatDesert:    return bLandNotMountain && Terrain == ETerrainType::Desert && Elevation == EElevationType::Flat;
		case ELandmarkSite::Desert:        return bLandNotMountain && Terrain == ETerrainType::Desert;
		case ELandmarkSite::Hills:         return bLandNotMountain && Elevation == EElevationType::Hills;
		case ELandmarkSite::Flat:          return bLandNotMountain && Elevation == EElevationType::Flat;
		case ELandmarkSite::AnyLand:
		case ELandmarkSite::CoastalLand:
		case ELandmarkSite::WaterfrontLand:
		case ELandmarkSite::NearForest:
		case ELandmarkSite::NearMountain:
			return bLandNotMountain;
		case ELandmarkSite::Mountains:
			return bLand && Elevation == EElevationType::Mountains && Feature == EFeatureType::None;
		case ELandmarkSite::FlatDesertOrPlains:
			return bLandNotMountain && Elevation == EElevationType::Flat
				&& (Terrain == ETerrainType::Desert || Terrain == ETerrainType::Plains);
		case ELandmarkSite::PlainsOrGrassland:
			return bLandNotMountain && (Terrain == ETerrainType::Plains || Terrain == ETerrainType::Grassland);
		case ELandmarkSite::Rainforest:
			return bLandNotMountain && Feature == EFeatureType::Rainforest;
		case ELandmarkSite::Volcano:
			// ⭐ 第一格是火山，其余是与它相连的山脉
			return bAnchor
				? Feature == EFeatureType::Volcano
				: (bLand && Elevation == EElevationType::Mountains && Feature == EFeatureType::None);
		default:
			return false;
		}
	}

	/** 整块的条件：临海 / 临水 / 森林旁 / 山脉旁 —— 至少一格挨着 */
	bool GroupFitsSite(const FMapGenContext& Context, const FHexGrid& Grid,
		const TArray<int32>& Shape, ELandmarkSite Site)
	{
		if (Site != ELandmarkSite::CoastalLand && Site != ELandmarkSite::WaterfrontLand
			&& Site != ELandmarkSite::NearForest && Site != ELandmarkSite::NearMountain)
		{
			return true;
		}
		TArray<int32> Neighbors;
		for (int32 Index : Shape)
		{
			Grid.GetNeighbors(Index, Neighbors);
			for (int32 Near : Neighbors)
			{
				if (Shape.Contains(Near)) { continue; }
				const ETerrainType T = Context.HexTerrain[Near];
				const bool bSea = T == ETerrainType::Coast || T == ETerrainType::Ocean;
				switch (Site)
				{
				case ELandmarkSite::CoastalLand:    if (bSea) { return true; } break;
				case ELandmarkSite::WaterfrontLand: if (bSea || T == ETerrainType::Lake) { return true; } break;
				case ELandmarkSite::NearForest:     if (Context.HexFeature[Near] == EFeatureType::Forest) { return true; } break;
				case ELandmarkSite::NearMountain:   if (Context.HexElevation[Near] == EElevationType::Mountains) { return true; } break;
				default: break;
				}
			}
		}
		return false;
	}
}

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
	Context.LandmarkDefIndices.Reset();
	Context.LandmarkShapes.Reset();
	Context.LandmarkPlacementRetries = 0;

	// ⭐⭐ 2026-09-25（ER-4-4）重写：原先是 10 个单格随机占位。
	//    现在从神迹表 32 个里按类抽池子的一半（丰饶 4 · 余辉 4 · 启示 3 · 庇护 3 · 灾厄 2 = 16），
	//    每个按「放在哪」找一片连着的格子。某个种类放不下就换同类的下一个 —— 池子是每图的两倍。
	const TArray<FLandmarkDef>& Defs = XWLandmarks::GetAll();

	TArray<bool> Used;
	Used.Init(false, HexCount);
	TArray<bool> ContinentCovered;
	ContinentCovered.Init(false, Context.ContinentSizes.Num());

	auto IsFarEnough = [&Context, &Grid, &Params](const TArray<int32>& Shape)
	{
		for (const TArray<int32>& Placed : Context.LandmarkShapes)
		{
			for (int32 A : Placed)
			{
				for (int32 B : Shape)
				{
					if (Grid.GetDistance(A, B) < Params.LandmarkMinDistance) { return false; }
				}
			}
		}
		return true;
	};

	// 从锚点往外长一片：广度优先，按邻居顺序取 —— 确定性
	TArray<int32> Neighbors;
	auto GrowShape = [&](int32 Anchor, const FLandmarkDef& Def, TArray<int32>& OutShape)
	{
		OutShape.Reset();
		OutShape.Add(Anchor);
		for (int32 Cursor = 0; Cursor < OutShape.Num() && OutShape.Num() < Def.TileCount; ++Cursor)
		{
			Grid.GetNeighbors(OutShape[Cursor], Neighbors);
			for (int32 Near : Neighbors)
			{
				if (OutShape.Num() >= Def.TileCount) { break; }
				if (Used[Near] || OutShape.Contains(Near)) { continue; }
				if (TileFitsSite(Context, Near, Def.Site, false)) { OutShape.Add(Near); }
			}
		}
		return OutShape.Num() == Def.TileCount && GroupFitsSite(Context, Grid, OutShape, Def.Site);
	};

	auto IsUncoveredBigContinent = [&](int32 Index)
	{
		const int32 C = Context.HexContinentId[Index];
		return C != INDEX_NONE && Context.ContinentSizes.IsValidIndex(C)
			&& Context.ContinentSizes[C] >= Params.LandmarkContinentMinSize && !ContinentCovered[C];
	};

	auto TryPlace = [&](int32 DefIndex) -> bool
	{
		const FLandmarkDef& Def = Defs[DefIndex];

		TArray<int32> Anchors;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!Used[Index] && TileFitsSite(Context, Index, Def.Site, true)) { Anchors.Add(Index); }
		}
		for (int32 i = Anchors.Num() - 1; i > 0; --i)
		{
			Swap(Anchors[i], Anchors[Stream.RandRange(0, i)]);
		}
		// ⭐ 每块够大的大陆至少一个：还没有神迹的大陆上的锚点排前面（稳定排序，保留随机次序）
		Anchors.StableSort([&](int32 A, int32 B)
		{
			return IsUncoveredBigContinent(A) && !IsUncoveredBigContinent(B);
		});

		TArray<int32> Shape;
		const int32 Tries = FMath::Min(Anchors.Num(), Params.LandmarkPlacementAttempts);
		for (int32 t = 0; t < Tries; ++t)
		{
			if (GrowShape(Anchors[t], Def, Shape) && IsFarEnough(Shape))
			{
				for (int32 Index : Shape)
				{
					Used[Index] = true;
					Context.HexResource[Index] = INDEX_NONE;   // ⚠️ 资源 pass 在前，神迹格上的资源清掉
					const int32 C = Context.HexContinentId[Index];
					if (C != INDEX_NONE && ContinentCovered.IsValidIndex(C)) { ContinentCovered[C] = true; }
				}
				Context.LandmarkTiles.Add(Shape[0]);
				Context.LandmarkDefIndices.Add(DefIndex);
				Context.LandmarkShapes.Add(Shape);
				return true;
			}
			++Context.LandmarkPlacementRetries;
		}
		return false;
	};

	// ⭐ 放置要求最苛刻的类先放（火山 / 大洋 / 湖泊），免得好位置先被要求宽松的占掉
	const ELandmarkClass Order[] = {
		ELandmarkClass::Calamity, ELandmarkClass::Sanctuary, ELandmarkClass::Revelation,
		ELandmarkClass::Afterglow, ELandmarkClass::Bounty };

	for (ELandmarkClass Class : Order)
	{
		TArray<int32> Pool;
		for (int32 i = 0; i < Defs.Num(); ++i)
		{
			if (Defs[i].Class == Class) { Pool.Add(i); }
		}
		for (int32 i = Pool.Num() - 1; i > 0; --i)
		{
			Swap(Pool[i], Pool[Stream.RandRange(0, i)]);
		}
		const int32 Quota = Pool.Num() / 2;   // ⭐ 每张图抽池子的一半
		int32 Placed = 0;
		for (int32 DefIndex : Pool)
		{
			if (Placed >= Quota) { break; }
			if (TryPlace(DefIndex)) { ++Placed; }
		}
	}

	// -----------------------------------------------------------------
	// ⭐ 术式分配（2026-09-25，ER-4-3b）
	// -----------------------------------------------------------------
	//   ⭐ 2026-09-26（ER-6-10 · 旧 H-133）：来源从中立构筑池改成**武将自带池**（`SignatureSkills.csv`，
	//      扣掉填了 `Pathway` 的神赐术式 / 神赐领域；领域也进）。中立构筑池留给研究（旧 H-103）。
	//   每张图都要涵盖池子全部 S / A，一条只出现在一处：
	//   先按神迹表的奖励形状发给这张图的神迹，剩下的全部记给挖宝。
	//     双 S   → 两个 S
	//     S+A    → 一个 S + 两个 A
	//     启示类 → 再多一份：还有 S 就给一个 S，否则两个 A
	//   ⚠️ S 不够时一个 S 换成两个 A（按「一份 = 1 S 或 2 A」的口径）。每图 16 个神迹最多要 35 个 S，
	//      自带池有 63 个（神赐选走之后会少），正常用不到这条兜底。
	{
		TArray<FName> SPool;
		TArray<FName> APool;
		for (const FSignatureSkillDef& Def : XWSignatureSkills::GetAll())   // CSV 顺序 —— 确定性
		{
			if (Def.IsReservedForPathway()) { continue; }   // 神赐术式 / 神赐领域不进奖励
			if (Def.Grade == ESkillGrade::S) { SPool.Add(Def.Id); }
			else if (Def.Grade == ESkillGrade::A) { APool.Add(Def.Id); }
		}
		for (int32 i = SPool.Num() - 1; i > 0; --i) { Swap(SPool[i], SPool[Stream.RandRange(0, i)]); }
		for (int32 i = APool.Num() - 1; i > 0; --i) { Swap(APool[i], APool[Stream.RandRange(0, i)]); }

		int32 SNext = 0;
		int32 ANext = 0;
		auto TakeA = [&](TArray<FName>& Out)
		{
			if (ANext < APool.Num()) { Out.Add(APool[ANext++]); }
		};
		auto TakeS = [&](TArray<FName>& Out)
		{
			if (SNext < SPool.Num()) { Out.Add(SPool[SNext++]); return; }
			TakeA(Out);
			TakeA(Out);
		};

		Context.LandmarkRewards.Reset();
		Context.LandmarkRewards.SetNum(Context.LandmarkDefIndices.Num());
		for (int32 i = 0; i < Context.LandmarkDefIndices.Num(); ++i)
		{
			const FLandmarkDef& Def = Defs[Context.LandmarkDefIndices[i]];
			TArray<FName>& Rewards = Context.LandmarkRewards[i];
			if (Def.Reward == ELandmarkReward::DoubleS)
			{
				TakeS(Rewards);
				TakeS(Rewards);
			}
			else
			{
				TakeS(Rewards);
				TakeA(Rewards);
				TakeA(Rewards);
			}
			if (Def.bExtraReward)
			{
				if (SNext < SPool.Num()) { TakeS(Rewards); }
				else { TakeA(Rewards); TakeA(Rewards); }
			}
		}

		Context.TreasureSkills.Reset();
		for (int32 i = SNext; i < SPool.Num(); ++i) { Context.TreasureSkills.Add(SPool[i]); }
		for (int32 i = ANext; i < APool.Num(); ++i) { Context.TreasureSkills.Add(APool[i]); }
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
			|| (Context.HexTerrace.IsValidIndex(Index) && Context.HexTerrace[Index].bStranded)   // 孤台按山处理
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

		// 尽量避开走不出去的高地（不是排除：候选不够时照样能挑到；2026-10-03）
		if (Context.HexWalkMainPiece.IsValidIndex(Index) && Context.HexWalkMainPiece[Index] == 0)
		{
			Context.HexStartScore[Index] *= Params.StartScoreSeparatePieceFactor;
		}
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
