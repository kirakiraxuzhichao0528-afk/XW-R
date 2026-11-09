// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vision/CivilizationKnowledge.h"
#include "Core/XWArchive.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "Movement/MapOccupancy.h"
#include "Progress/CivilizationProgress.h"
#include "World/ResourceTypes.h"
#include "Core/XWText.h"

const TCHAR* GetIntelLayerName(EIntelLayer Layer)
{
	switch (Layer)
	{
	case EIntelLayer::Geography: return XWText::Ptr(TEXT("Enum.EIntelLayer.Geography"));
	case EIntelLayer::Surface:   return XWText::Ptr(TEXT("Enum.EIntelLayer.Surface"));
	case EIntelLayer::Domestic:  return XWText::Ptr(TEXT("Enum.EIntelLayer.Domestic"));
	case EIntelLayer::Mind:      return XWText::Ptr(TEXT("Enum.EIntelLayer.Mind"));
	case EIntelLayer::Omen:      return XWText::Ptr(TEXT("Enum.EIntelLayer.Omen"));
	default:                     return XWText::Ptr(TEXT("Enum.EIntelLayer.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetIntelLayerName */
const TCHAR* GetIntelLayerId(EIntelLayer Value)
{
	switch (Value)
	{
	case EIntelLayer::Geography: return TEXT("Geography");
	case EIntelLayer::Surface: return TEXT("Surface");
	case EIntelLayer::Domestic: return TEXT("Domestic");
	case EIntelLayer::Mind: return TEXT("Mind");
	case EIntelLayer::Omen: return TEXT("Omen");
	default: return TEXT("?");
	}
}

// ===========================================================================
// FCivilizationKnowledge
// ===========================================================================

void FCivilizationKnowledge::Initialize(int32 Width, int32 Height)
{
	BelievedMap.Initialize(Width, Height);

	const int32 TileCount = BelievedMap.GetTileCount();

	Visibility.Reset();
	Visibility.Init(ETileVisibility::Unexplored, TileCount);

	LastKnownOccupants.Reset();
	LastKnownOccupants.SetNum(TileCount);

	IntelGrants.Reset();
}

int32 FCivilizationKnowledge::GetExploredCount() const
{
	int32 Count = 0;
	for (ETileVisibility State : Visibility)
	{
		if (State != ETileVisibility::Unexplored)
		{
			++Count;
		}
	}
	return Count;
}

int32 FCivilizationKnowledge::GetVisibleCount() const
{
	int32 Count = 0;
	for (ETileVisibility State : Visibility)
	{
		if (State == ETileVisibility::Visible)
		{
			++Count;
		}
	}
	return Count;
}

const FResourceDefinition* FCivilizationKnowledge::GetPerceivedResource(int32 TileIndex,
	const FCivilizationProgress& Progress) const
{
	if (!IsExplored(TileIndex) || !BelievedMap.GetGrid().IsValidIndex(TileIndex))
	{
		return nullptr;
	}

	const FTile& Seen = BelievedMap.GetTile(TileIndex);
	if (!Seen.Resource.IsValid())
	{
		return nullptr;
	}

	const FResourceDefinition* Resource = XWResources::Find(Seen.Resource);
	return (Resource && XWResources::IsVisibleTo(*Resource, &Progress)) ? Resource : nullptr;
}

const FLastKnownOccupant& FCivilizationKnowledge::GetLastKnownOccupant(int32 TileIndex) const
{
	static const FLastKnownOccupant Empty;
	return LastKnownOccupants.IsValidIndex(TileIndex) ? LastKnownOccupants[TileIndex] : Empty;
}

EIntelLayer FCivilizationKnowledge::GetIntelGrant(FCivilizationHandle Target) const
{
	if (const EIntelLayer* Level = IntelGrants.Find(Target))
	{
		return *Level;
	}
	// 没有额外授予 = 地理层（实际情报层还要和外交算出来的取大，见 XWDiplomacy::GetIntelLevel）
	return EIntelLayer::Geography;
}

void FCivilizationKnowledge::SetIntelGrant(FCivilizationHandle Target, EIntelLayer Level)
{
	IntelGrants.Add(Target, Level);
}

void FCivilizationKnowledge::RefreshFromVisibility(const TSet<int32>& VisibleTiles,
	const FWorldMap& Truth,
	const FEntityRegistry& Registry,
	const FMapOccupancy& Occupancy,
	int32 CurrentTurn)
{
	if (!IsValid() || Truth.GetTileCount() != BelievedMap.GetTileCount())
	{
		return;
	}

	const int32 TileCount = BelievedMap.GetTileCount();

	// ---------------------------------------------------------------
	// ① 上一回合可见的格子降级为"已探索"
	// ---------------------------------------------------------------
	// ⭐ 关键：**只改可见性，不动认知里的地图数据**。
	//    那份数据就此定格在最后一次看到的样子 —— 这正是迷雾的意义。
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		if (Visibility[Index] == ETileVisibility::Visible)
		{
			Visibility[Index] = ETileVisibility::Explored;
		}
	}

	// ---------------------------------------------------------------
	// ② 此刻可见的格子：标为可见，并从真相同步
	// ---------------------------------------------------------------
	{
		// 批量作用域：同步几十上百格，逐格广播是浪费
		FWorldMapBulkScope Scope(BelievedMap);

		for (int32 TileIndex : VisibleTiles)
		{
			if (!BelievedMap.GetGrid().IsValidIndex(TileIndex))
			{
				continue;
			}

			Visibility[TileIndex] = ETileVisibility::Visible;

			// 照抄真相。CopyTileFrom 内部逐字段比较，
			// 没变的字段不会广播 —— 而绝大多数格子每回合都没变化。
			BelievedMap.CopyTileFrom(TileIndex, Truth.GetTile(TileIndex));

			// --- 更新"我上次看到这格有谁" ---
			FLastKnownOccupant& Memory = LastKnownOccupants[TileIndex];
			Memory.bHasKnowledge = true;
			Memory.LastSeenTurn = CurrentTurn;

			TConstArrayView<FPersonHandle> People = Occupancy.GetPeopleAt(TileIndex);
			Memory.PersonCount = People.Num();
			Memory.Civilization = FCivilizationHandle();

			if (People.Num() > 0)
			{
				if (const FPerson* Person = Registry.FindPerson(People[0]))
				{
					Memory.Civilization = Person->Civilization;
				}
			}
		}
	}

	// ⚠️ 注意这里**没有**清理不可见格子的记忆。
	//    敌人早就绕走了，但记忆里他还在老地方 —— 这是刻意的，
	//    正是 AI 会误判的主要来源。
}

FArchive& operator<<(FArchive& Ar, FCivilizationKnowledge& Knowledge)
{
	Ar << Knowledge.BelievedMap;

	// 可见性按字节存
	int32 Count = Knowledge.Visibility.Num();
	Ar << Count;
	if (Ar.IsLoading())
	{
		Knowledge.Visibility.SetNum(Count);
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		uint8 Raw = static_cast<uint8>(Knowledge.Visibility[Index]);
		Ar << Raw;
		if (Ar.IsLoading())
		{
			Knowledge.Visibility[Index] = static_cast<ETileVisibility>(Raw);
		}
	}

	Ar << Knowledge.LastKnownOccupants;
	XWArchive::SerializeSorted(Ar, Knowledge.IntelGrants);

	return Ar;
}

// ===========================================================================
// FKnowledgeSystem
// ===========================================================================

void FKnowledgeSystem::Reset()
{
	Knowledge.Reset();
}

void FKnowledgeSystem::InitializeCivilization(FCivilizationHandle Civilization,
	int32 Width, int32 Height)
{
	FCivilizationKnowledge& Entry = Knowledge.FindOrAdd(Civilization);
	Entry.Initialize(Width, Height);
}

const FCivilizationKnowledge* FKnowledgeSystem::Find(FCivilizationHandle Civilization) const
{
	return Knowledge.Find(Civilization);
}

FCivilizationKnowledge* FKnowledgeSystem::Find(FCivilizationHandle Civilization)
{
	return Knowledge.Find(Civilization);
}

namespace
{
	XWVision::FTileSightFn GTileSight = nullptr;
}

void XWVision::SetTileSight(FTileSightFn Fn) { GTileSight = Fn; }

void FKnowledgeSystem::ComputeVisibleTiles(FCivilizationHandle Civilization,
	const FEntityRegistry& Registry,
	const FWorldMap& Truth,
	const FHexGrid& Grid,
	const FVisionParams& Params,
	TSet<int32>& OutVisibleTiles,
	const FCityRegistry* Cities,
	const TMap<FCityHandle, int32>* CitySight)
{
	OutVisibleTiles.Reset();

	const FCivilization* Civ = Registry.FindCivilization(Civilization);
	if (!Civ)
	{
		return;
	}

	TArray<int32> Spiral;

	// 站在某一格上能看多远：站得高看得远
	auto SeeFrom = [&](int32 Tile, int32 Extra)
	{
		int32 Radius = Params.BaseSightRadius + Extra;
		switch (Truth.GetTile(Tile).Elevation)
		{
		case EElevationType::Hills:     Radius += Params.HillsSightBonus;    break;
		case EElevationType::Mountains: Radius += Params.MountainSightBonus; break;
		default: break;
		}
		Grid.GetSpiral(Tile, FMath::Max(0, Radius), Spiral);
		const bool bInArena = Truth.GetTile(Tile).bArena;
		for (int32 TileIndex : Spiral)
		{
			if (Truth.GetTile(TileIndex).bArena != bInArena) { continue; }   // 隐藏带子与大地图互相看不见（2.0 落地 B8c / B2-7）
			OutVisibleTiles.Add(TileIndex);
		}
	};

	// 视野源一：这个文明**在地图上**的人（在城里的人不提供野外视野，城另算）
	for (FPersonHandle Handle : Civ->People)
	{
		const FPerson* Person = Registry.FindPerson(Handle);
		if (!Person || !Person->IsOnMap() || !Grid.IsValidIndex(Person->TileIndex))
		{
			continue;
		}
		SeeFrom(Person->TileIndex, 0);
	}

	// 视野源二：这个文明的城（旧 H-157，2026-10-04 用户定丙）——城中心按站在那格的人算，本城的领土全部可见
	if (Cities)
	{
		TArray<FCityHandle> Own;
		Cities->GetCitiesOf(Civilization, Own);
		for (FCityHandle CityHandle : Own)
		{
			const FCity* City = Cities->Find(CityHandle);
			if (!City || !Grid.IsValidIndex(City->CenterTile))
			{
				continue;
			}
			const int32* Extra = CitySight ? CitySight->Find(CityHandle) : nullptr;
			SeeFrom(City->CenterTile, Extra ? *Extra : 0);   // 城的视野加成（效果 VisionRadius：格赫罗斯像，3d-7）
			for (int32 TileIndex : City->OwnedTiles)
			{
				OutVisibleTiles.Add(TileIndex);
				const int32 TileExtra = GTileSight ? GTileSight(Truth.GetTile(TileIndex)) : 0;
				if (TileExtra > 0) { SeeFrom(TileIndex, TileExtra); }   // 格的视野（哨石场，L9b）
			}
		}
	}
}

void FKnowledgeSystem::RefreshCivilization(FCivilizationHandle Civilization,
	const FEntityRegistry& Registry,
	const FWorldMap& Truth,
	const FMapOccupancy& Occupancy,
	const FHexGrid& Grid,
	const FVisionParams& Params,
	int32 CurrentTurn,
	const FCityRegistry* Cities,
	const TMap<FCityHandle, int32>* CitySight,
	const TSet<int32>* ExtraTiles)
{
	FCivilizationKnowledge* Entry = Knowledge.Find(Civilization);
	if (!Entry)
	{
		return;
	}

	TSet<int32> VisibleTiles;
	ComputeVisibleTiles(Civilization, Registry, Truth, Grid, Params, VisibleTiles, Cities, CitySight);
	if (ExtraTiles) { VisibleTiles.Append(*ExtraTiles); }

	Entry->RefreshFromVisibility(VisibleTiles, Truth, Registry, Occupancy, CurrentTurn);
}

void FKnowledgeSystem::RefreshAll(const FEntityRegistry& Registry,
	const FWorldMap& Truth,
	const FMapOccupancy& Occupancy,
	const FHexGrid& Grid,
	const FVisionParams& Params,
	int32 CurrentTurn,
	const FCityRegistry* Cities,
	const TMap<FCityHandle, int32>* CitySight,
	const TMap<FCivilizationHandle, TSet<int32>>* ExtraTiles)
{
	// 顺序确定：按注册表的槽位顺序遍历，不按 TMap 的哈希顺序 ——
	// 后者在不同运行间可能不同，会破坏模拟的可复现性。
	TArray<FCivilizationHandle> Civilizations;
	Registry.GetAllCivilizations(Civilizations);

	for (FCivilizationHandle Handle : Civilizations)
	{
		RefreshCivilization(Handle, Registry, Truth, Occupancy, Grid, Params, CurrentTurn, Cities, CitySight, ExtraTiles ? ExtraTiles->Find(Handle) : nullptr);
	}
}
