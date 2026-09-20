// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/DistrictRegistry.h"

#include "World/Items.h"
#include "World/XWWorld.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "World/DistrictAdjacency.h"
#include "World/WorldMap.h"

void FDistrictRegistry::Reset()
{
	Districts.Reset();
	TileToDistrict.Reset();
}

FDistrict* FDistrictRegistry::Find(FDistrictHandle Handle)
{
	return Districts.Find(Handle);
}

const FDistrict* FDistrictRegistry::Find(FDistrictHandle Handle) const
{
	return Districts.Find(Handle);
}

void FDistrictRegistry::GetDistrictsOf(FCityHandle City,
	TArray<FDistrictHandle>& OutHandles) const
{
	OutHandles.Reset();

	// ⚠️ 按注册表槽位遍历，不按哈希 —— 保证同一局面每次结果相同
	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);

	for (FDistrictHandle Handle : All)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->City == City)
		{
			OutHandles.Add(Handle);
		}
	}
}

FDistrictHandle FDistrictRegistry::GetDistrictAt(int32 TileIndex) const
{
	if (const FDistrictHandle* Found = TileToDistrict.Find(TileIndex))
	{
		return *Found;
	}
	return FDistrictHandle();
}

EDistrictPlacementResult FDistrictRegistry::CanPlaceDistrict(FCityHandle CityHandle,
	int32 TileIndex, EDistrictType Type, EBuildTrack Track,
	const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictParams& Params) const
{
	const FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return EDistrictPlacementResult::InvalidCity;
	}

	if (!Grid.IsValidIndex(TileIndex))
	{
		return EDistrictPlacementResult::InvalidTile;
	}

	// --- 轨道 -----------------------------------------------------------
	{
		const FDistrictPlacementRule& Rule = XWDistrict::GetPlacementRule(Type);
		const bool bTrackOk = (Track == EBuildTrack::Normal)
			? Rule.bAllowsNormalTrack : Rule.bAllowsMiracleTrack;
		if (!bTrackOk)
		{
			return EDistrictPlacementResult::TrackNotAllowed;
		}
	}

	// --- 位置 -----------------------------------------------------------
	if (TileIndex == City->CenterTile)
	{
		return EDistrictPlacementResult::TileIsCityCenter;
	}

	if (Grid.GetDistance(City->CenterTile, TileIndex) > Params.MaxDistanceFromCenter)
	{
		return EDistrictPlacementResult::TooFarFromCenter;
	}

	if (Cities.GetTileOwner(TileIndex) != CityHandle)
	{
		return EDistrictPlacementResult::NotOwnedByCity;
	}

	if (HasDistrictAt(TileIndex))
	{
		return EDistrictPlacementResult::TileAlreadyHasDistrict;
	}

	// --- ⭐ 每座城每种区域只能有一个（文明6 的专业区域规则）-------------
	//
	// ⚠️ 漏了这条的话，玩家可以摊一城学院把科技堆到爆 ——
	//    而"要哪几个区域"正是单城玩家最痛的取舍，那条取舍就没了。
	if (XWDistrict::GetPlacementRule(Type).bOnePerCity
		&& HasDistrictTypeInCity(CityHandle, Type))
	{
		return EDistrictPlacementResult::CityAlreadyHasThisDistrict;
	}

	// --- 每文明一个（政府广场） ---------------------------------------
	{
		const FDistrictPlacementRule& Rule = XWDistrict::GetPlacementRule(Type);
		if (Rule.bOnePerCivilization && HasDistrictOfType(City->Civilization, Type, Cities))
		{
			return EDistrictPlacementResult::AlreadyHasOnePerCivilization;
		}
	}

	// --- 地形与邻居条件 -------------------------------------------------
	{
		// 邻居信息一次算好传进去，免得规则函数反复扫邻居
		FDistrictNeighborInfo Neighbors;
		TArray<int32> Ring;
		Grid.GetRing(TileIndex, 1, Ring);

		for (int32 Near : Ring)
		{
			const FTile& NearTile = Map.GetTile(Near);

			if (!NearTile.IsWater())
			{
				Neighbors.bAdjacentToLand = true;
			}
			if (Near == City->CenterTile)
			{
				Neighbors.bAdjacentToCityCenter = true;
			}

			// 文明6 水渠的水源：河流 / 湖泊 / 绿洲 / 山脉
			if (NearTile.Terrain == ETerrainType::Lake
				|| NearTile.Feature == EFeatureType::Oasis
				|| NearTile.Elevation == EElevationType::Mountains)
			{
				Neighbors.bAdjacentToWaterSource = true;
			}

			// ⭐ 运河要的是**船走得了的水** —— 只有海岸与湖泊算
			if (NearTile.Terrain == ETerrainType::Coast
				|| NearTile.Terrain == ETerrainType::Lake)
			{
				Neighbors.bAdjacentToOpenWater = true;
			}
		}

		if (Map.GetTile(TileIndex).IsAdjacentToRiver())
		{
			Neighbors.bAdjacentToWaterSource = true;
		}

		const EDistrictPlacementResult TerrainResult =
			XWDistrict::CheckTerrain(Type, Map.GetTile(TileIndex), Neighbors);
		if (TerrainResult != EDistrictPlacementResult::Ok)
		{
			return TerrainResult;
		}
	}

	// --- 人口名额 -------------------------------------------------------
	//
	// ⚠️ 只有文明6 的**专业区域**占名额。
	//    水渠 / 邻里 / 运河 / 堤坝 / 政府广场 / 机场 / 太空港都不占。
	//
	// ⭐ 放在最后检查是有意的：前面的失败都是"这一格不行，换一格"，
	//    而名额不足是"整座城都不行，先长人口"。
	//    最后报它，玩家就不会在名额已满时还以为是选址问题。
	if (IsSpecialtyDistrict(Type)
		&& GetRemainingDistrictSlots(CityHandle, Cities, Params) <= 0)
	{
		return EDistrictPlacementResult::PopulationTooLow;
	}

	return EDistrictPlacementResult::Ok;
}

FDistrictHandle FDistrictRegistry::PlaceDistrict(FCityHandle CityHandle, int32 TileIndex,
	EDistrictType Type, EBuildTrack Track,
	const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictParams& Params)
{
	if (CanPlaceDistrict(CityHandle, TileIndex, Type, Track, Cities, Map, Grid, Params)
		!= EDistrictPlacementResult::Ok)
	{
		return FDistrictHandle();
	}

	FDistrict District;
	District.Type = Type;
	District.Track = Track;
	District.TileIndex = TileIndex;
	District.City = CityHandle;
	District.bAdjacencyDirty = true;

	const FDistrictHandle Handle = Districts.Add(MoveTemp(District));
	if (!Handle.IsSet())
	{
		return FDistrictHandle();
	}

	TileToDistrict.Add(TileIndex, Handle);

	// ⭐ 新区域本身就是别人的相邻源（区域相邻区域），
	//    所以周围已有的区域缓存全部失效。
	//    漏了这一句，先建的区域永远看不到后建的邻居 ——
	//    症状是"相邻加成的数字比手算的小"，而且只在特定建造顺序下出现。
	InvalidateAdjacencyNear(TileIndex, Grid, /*Radius*/ 1);

	return Handle;
}

bool FDistrictRegistry::RemoveDistrict(FDistrictHandle Handle)
{
	const FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return false;
	}

	const int32 TileIndex = District->TileIndex;
	Districts.Remove(Handle);
	TileToDistrict.Remove(TileIndex);

	// ⚠️ 拆掉之后周围区域的相邻加成也变了 —— 与建造时同理。
	//    但这里拿不到 Grid，所以退而求其次全部标脏。
	//    区域数量是几十的量级，代价可以接受；正确性优先。
	InvalidateAllAdjacency();
	return true;
}

int32 FDistrictRegistry::GetDistrictCount(FCityHandle City) const
{
	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);

	// ⚠️ 只数**专业区域** —— 水渠/邻里/运河这些不占名额（文明6 规则）
	int32 Count = 0;
	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && IsSpecialtyDistrict(District->Type))
		{
			++Count;
		}
	}
	return Count;
}

bool FDistrictRegistry::HasDistrictOfType(FCivilizationHandle Civilization,
	EDistrictType Type, const FCityRegistry& Cities) const
{
	// ⚠️ 按注册表槽位遍历，不按哈希 —— 保证可复现
	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);

	for (FDistrictHandle Handle : All)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (!District || District->Type != Type)
		{
			continue;
		}

		const FCity* City = Cities.Find(District->City);
		if (City && City->Civilization == Civilization)
		{
			return true;
		}
	}
	return false;
}

int32 FDistrictRegistry::GetDistrictLimit(FCityHandle City, const FCityRegistry& Cities,
	const FDistrictParams& Params) const
{
	const FCity* CityData = Cities.Find(City);
	if (!CityData || Params.PopulationPerDistrict <= 0)
	{
		return 0;
	}

	// ⭐ 文明6 的真实规则是**向上取整**：
	//    1~3 人口 → 1 个区域，4~6 → 2 个，7~9 → 3 个。
	// ⚠️ 曾写成向下取整，那会让 1~2 人口的新城**一个区域都建不了**，
	//    而文明6 从第 1 人口就能建。这类"照搬时把取整方向搞反"的错
	//    不会报错，只会让节奏整体偏慢一档。
	return FMath::DivideAndRoundUp(
		CityData->GetPopulation(), Params.PopulationPerDistrict);
}

int32 FDistrictRegistry::GetRemainingDistrictSlots(FCityHandle City,
	const FCityRegistry& Cities, const FDistrictParams& Params) const
{
	return FMath::Max(0,
		GetDistrictLimit(City, Cities, Params) - GetDistrictCount(City));
}

void FDistrictRegistry::InvalidateAdjacencyNear(int32 TileIndex, const FHexGrid& Grid,
	int32 Radius)
{
	if (!Grid.IsValidIndex(TileIndex))
	{
		return;
	}

	// ⭐ 局部失效：只有**可能**受这一格影响的区域才标脏。
	//    注意范围要覆盖"以邻居为中心的相邻判定"，所以不能只看这一格自己。
	TArray<int32> Spiral;
	Grid.GetSpiral(TileIndex, FMath::Max(1, Radius), Spiral);

	for (int32 Near : Spiral)
	{
		if (const FDistrictHandle* Handle = TileToDistrict.Find(Near))
		{
			if (FDistrict* District = Districts.Find(*Handle))
			{
				District->bAdjacencyDirty = true;
			}
		}
	}
}

void FDistrictRegistry::InvalidateAllAdjacency()
{
	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);
	for (FDistrictHandle Handle : All)
	{
		if (FDistrict* District = Districts.Find(Handle))
		{
			District->bAdjacencyDirty = true;
		}
	}
}

void FDistrictRegistry::RebuildTileIndex()
{
	TileToDistrict.Reset();

	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);
	for (FDistrictHandle Handle : All)
	{
		if (const FDistrict* District = Districts.Find(Handle))
		{
			TileToDistrict.Add(District->TileIndex, Handle);
		}
	}
}

FArchive& operator<<(FArchive& Ar, FDistrictRegistry& Registry)
{
	Ar << Registry.Districts;

	// ⚠️ TileToDistrict 是派生索引，不进存档 —— 读档后重建。
	//    存两份可能不一致的数据是自找麻烦（与 FMapOccupancy 同理）。
	if (Ar.IsLoading())
	{
		Registry.RebuildTileIndex();
		Registry.InvalidateAllAdjacency();
	}

	return Ar;
}

// ---------------------------------------------------------------------------
// 相邻加成（带缓存）
// ---------------------------------------------------------------------------

const FYields& FDistrictRegistry::GetAdjacency(FDistrictHandle Handle,
	const FWorldMap& Map, const FHexGrid& Grid)
{
	static const FYields Empty;

	FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return Empty;
	}

	// ⭐ 只有脏了才重算。这是整个区域系统里唯一的热点 ——
	//    每回合每座城的每个区域都要读它，AI 还会放大几十倍。
	if (District->bAdjacencyDirty)
	{
		District->CachedAdjacency =
			XWAdjacency::Compute(*District, Map, Grid, *this);
		District->bAdjacencyDirty = false;
	}

	return District->CachedAdjacency;
}

FYields FDistrictRegistry::GetCityAdjacencyTotal(FCityHandle City,
	const FWorldMap& Map, const FHexGrid& Grid)
{
	FYields Total;

	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);
	for (FDistrictHandle Handle : Handles)
	{
		Total += GetAdjacency(Handle, Map, Grid);
	}

	return Total;
}

// ---------------------------------------------------------------------------
// 建筑
// ---------------------------------------------------------------------------

EBuildingPlacementResult FDistrictRegistry::CanAddBuilding(FDistrictHandle Handle,
	FName BuildingId) const
{
	const FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return EBuildingPlacementResult::InvalidDistrict;
	}

	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	if (!Def)
	{
		return EBuildingPlacementResult::UnknownBuilding;
	}

	if (Def->RequiredDistrict != District->Type)
	{
		return EBuildingPlacementResult::WrongDistrictType;
	}

	// ⚠️ 建筑的轨道必须与所在区域一致 ——
	//    神迹建筑盖在普通区域上是没有意义的，反之亦然。
	if (Def->Track != District->Track)
	{
		return EBuildingPlacementResult::TrackMismatch;
	}

	if (District->HasBuilding(BuildingId))
	{
		return EBuildingPlacementResult::AlreadyBuilt;
	}

	// --- ⭐⭐ 互斥组：同组的楼**一座城只能有一栋**（BD-1-1）---
	//
	//   ⚠️⚠️ 作用域是**城**不是区域 —— 参照文档第四节：食品市场 / 购物商场
	//      的限制是城市级，⭐ **不能通过第二个社区绕开**。
	//   ⭐ 所以这里从 `District->City` 出发扫全城，而不是只看本区域。
	//
	//   ⚠️ 不看死活 —— ⭐ BD-1-0 之后建筑**没有死活**，在就是在。
	if (!Def->MutexGroup.IsNone())
	{
		TArray<FDistrictHandle> CityDistricts;
		GetDistrictsOf(District->City, CityDistricts);

		for (FDistrictHandle OtherHandle : CityDistricts)
		{
			const FDistrict* Other = Districts.Find(OtherHandle);
			if (!Other) { continue; }

			for (const FDistrictBuilding& Building : Other->Buildings)
			{
				const FBuildingDef* OtherDef = XWBuilding::Find(Building.Id);
				if (OtherDef && OtherDef->MutexGroup == Def->MutexGroup)
				{
					return EBuildingPlacementResult::MutexConflict;
				}
			}
		}
	}

	// ⚠️ 前置必须在**同一个区域**上 —— 别的城的图书馆不算数
	if (!Def->Prerequisite.IsNone()
		&& !District->HasBuilding(Def->Prerequisite))
	{
		return EBuildingPlacementResult::MissingPrerequisite;
	}

	return EBuildingPlacementResult::Ok;
}

bool FDistrictRegistry::AddBuilding(FDistrictHandle Handle, FName BuildingId)
{
	if (CanAddBuilding(Handle, BuildingId) != EBuildingPlacementResult::Ok)
	{
		return false;
	}

	FDistrict* District = Districts.Find(Handle);
	District->Buildings.Add(FDistrictBuilding(BuildingId));
	return true;
}

bool FDistrictRegistry::RemoveBuilding(FDistrictHandle Handle, FName BuildingId)
{
	FDistrict* District = Districts.Find(Handle);
	if (!District || !District->HasBuilding(BuildingId))
	{
		return false;
	}

	District->Buildings.RemoveAll(
		[BuildingId](const FDistrictBuilding& B) { return B.Id == BuildingId; });

	// ⭐ 连带拆掉以它为前置的楼。
	//
	// ⚠️ 不这么做就会留下"大学还在，图书馆没了"这种非法状态 ——
	//    它不会报错，只会让前置链在下次检查时给出莫名其妙的结果。
	//    维护费还不起被迫拆楼时（L3-2）就会撞上这条。
	bool bRemovedAny = true;
	while (bRemovedAny)
	{
		bRemovedAny = false;
		for (int32 Index = District->Buildings.Num() - 1; Index >= 0; --Index)
		{
			const FBuildingDef* Def = XWBuilding::Find(District->Buildings[Index].Id);
			if (Def && !Def->Prerequisite.IsNone()
				&& !District->HasBuilding(Def->Prerequisite))
			{
				District->Buildings.RemoveAt(Index);
				bRemovedAny = true;
			}
		}
	}

	// 专家槽位可能因此减少 —— 把超编的专家撤下来
	const int32 Slots = GetSpecialistSlots(Handle);
	while (District->Specialists.Num() > Slots)
	{
		District->Specialists.Pop();
	}

	return true;
}

/**
 * 把这座城每个区域的每栋建筑喂给 Fn。
 *
 * ⭐ 2026-09-20（BD-1-0）起**没有第三个参数**了 ——
 *    ⚠️⚠️ 原先它是「这栋楼还活着没有」，因为失效的楼「不产出却照收维护费」，
 *    每个调用方都得自己决定要不要跳过。⭐⭐ 失效整个删除之后，
 *    **建在这儿的楼一律算数**，这个不对称连同它带来的一整类错一起没了。
 */
template <typename TFunc>
static void ForEachBuildingOf(const FDistrictRegistry& Registry, FCityHandle City,
	TFunc&& Fn)
{
	TArray<FDistrictHandle> Handles;
	Registry.GetDistrictsOf(City, Handles);

	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Registry.Find(Handle);
		if (!District) { continue; }

		for (const FDistrictBuilding& Building : District->Buildings)
		{
			if (const FBuildingDef* Def = XWBuilding::Find(Building.Id))
			{
				Fn(*District, *Def);
			}
		}
	}
}

FYields FDistrictRegistry::GetCityBuildingYields(FCityHandle City) const
{
	FYields Total;
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			Total += Def.Yields;
		});
	return Total;
}

FYields FDistrictRegistry::GetRangedYieldsFor(FCityHandle City,
	const FCityRegistry& Cities, const FHexGrid& Grid,
	float* OutDivinityCapacity) const
{
	FYields Total;
	if (OutDivinityCapacity) { *OutDivinityCapacity = 0.0f; }

	const FCity* Target = Cities.Find(City);
	if (!Target || Target->CenterTile == INDEX_NONE)
	{
		return Total;
	}

	// ⚠️ 防叠加：**同一种楼只算一份**（参照文档第五节）。
	//    ⭐ 同一种楼的 `RangedYields` 是建筑定义里的同一个常数，
	//       所以"取最强的一份"与"只算一次"在这里是同一件事。
	TSet<FName> Counted;

	TArray<FDistrictHandle> AllHandles;
	GetAllDistricts(AllHandles);

	// ⚠️ 按槽位顺序遍历 —— ⭐ 确定性，不按哈希
	for (FDistrictHandle Handle : AllHandles)
	{
		const FDistrict* Source = Districts.Find(Handle);
		if (!Source || Source->TileIndex == INDEX_NONE) { continue; }

		// ⚠️ **只收同文明的投射**（2026-09-20 用户定）——
		//    ⭐ 文明6 的工厂也只给自己的城。
		const FCity* SourceCity = Cities.Find(Source->City);
		if (!SourceCity || SourceCity->Civilization != Target->Civilization)
		{
			continue;
		}

		for (const FDistrictBuilding& Building : Source->Buildings)
		{
			const FBuildingDef* Def = XWBuilding::Find(Building.Id);
			if (!Def || Def->EffectRange <= 0) { continue; }
			if (Counted.Contains(Building.Id)) { continue; }

			// ⚠️⚠️ 测距两端 = **源区域所在的格** → **本城的市中心格**，
			//    ⭐ 不是两座市中心之间（参照文档第五节第 4 条）。
			if (Grid.GetDistance(Source->TileIndex, Target->CenterTile) > Def->EffectRange)
			{
				continue;
			}

			Counted.Add(Building.Id);
			Total += Def->RangedYields;
			if (OutDivinityCapacity)
			{
				*OutDivinityCapacity += Def->RangedDivinityCapacity;
			}
		}
	}

	return Total;
}

bool FDistrictRegistry::CityHasAbility(FCityHandle City, EBuildingAbility Ability) const
{
	if (Ability == EBuildingAbility::None) { return false; }

	bool bFound = false;
	ForEachBuildingOf(*this, City,
		[&bFound, Ability](const FDistrict&, const FBuildingDef& Def)
		{
			if (Def.Abilities.Contains(Ability)) { bFound = true; }
		});
	return bFound;
}

FYields FDistrictRegistry::GetCitySpecialistYields(FCityHandle City,
	const FSpecialistParams& Params) const
{
	// ⚠️⚠️ **补债**（M6.3-2a）：专家岗从 M3.3 就在，
	//    但在这之前产出结算里**一次都没出现过它** ——
	//    ⭐ 上岗是纯亏：占着一个人，什么都不给，而且不报错。
	FYields Total;

	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);

	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Find(Handle);
		if (!District || District->Specialists.Num() == 0) { continue; }

		const FYields Each = XWSpecialist::GetYieldPerSpecialist(District->Type);

		// ⚠️ 在岗人数不能超过槽位 —— 槽位会因为拆楼而缩水，
		//    ⭐ 按**较小值**算，别让拆了楼的城继续吃满产出。
		const int32 Working =
			FMath::Min(District->Specialists.Num(), GetSpecialistSlots(Handle));

		for (int32 Index = 0; Index < Working; ++Index)
		{
			Total += Each;

			// ⭐ 本作独有：每个专家额外给信仰 —— 顶替伟人点数的位置（用户定）
			Total.Add(EYieldType::Faith, Params.FaithPerSpecialist);
		}
	}

	return Total;
}

int32 FDistrictRegistry::GetCitySpecialistCount(FCityHandle City) const
{
	int32 Total = 0;

	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);
	for (FDistrictHandle Handle : Handles)
	{
		if (const FDistrict* District = Find(Handle))
		{
			Total += FMath::Min(District->Specialists.Num(), GetSpecialistSlots(Handle));
		}
	}
	return Total;
}

float FDistrictRegistry::GetCityBuildingHousing(FCityHandle City) const
{
	float Total = 0.0f;
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			Total += Def.Housing;
		});
	return Total;
}

float FDistrictRegistry::GetCityDistrictHousing(FCityHandle City,
	const FWorldMap& Map) const
{
	float Total = 0.0f;

	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);

	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (!District || District->TileIndex == INDEX_NONE)
		{
			continue;
		}
		Total += XWDistrict::GetDistrictHousing(District->Type,
			Map.GetTile(District->TileIndex));
	}

	return Total;
}

float FDistrictRegistry::GetCityDivinityStorage(FCityHandle City) const
{
	float Total = 0.0f;

	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			Total += Def.DivinityStorage;
		});

	// ⭐ 神性回廊**自带一部分仓储容量**（2026-08-31 用户定：
	//    「神性回廊本身有一部分仓储功能」），仓库建筑再往上加。
	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);
	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->Type == EDistrictType::DivineCloister)
		{
			Total += XWDistrict::GetCloisterBaseStorage();
		}
	}

	return Total;
}

float FDistrictRegistry::GetCityDivinityCapacity(FCityHandle City,
	const FCityRegistry& Cities, const FXWWorld* World) const
{
	float Total = 0.0f;

	// ⭐⭐ 载量来自**放进宫殿格子里的安抚物**（2026-08-31 用户定：
	//    「宫殿里应该有格子放安抚物，可以直接提供神性载量」）。
	//
	// ⚠️ 不是"城市库存里的任何安抚物"—— 必须占着格子才算数。
	//    这让安抚物有了**位置**：同一件东西要么进宫殿格子（撑城市），
	//    要么给人带走（救人），**不能两头都要**。
	//
	// ⚠️ M7.6 起走道具系统 —— ⭐ 「前 N 件」按**注册表槽位序**取，确定。
	{
		const int32 Slots = GetCityAppeasementSlots(City);

		TArray<FItemHandle> Stock;
		if (World) { XWItems::GetStoredIn(*World, City, Stock); }

		const int32 Used = FMath::Min(Slots, Stock.Num());
		for (int32 Index = 0; Index < Used; ++Index)
		{
			Total += XWItems::GetEffect(*World, Stock[Index],
				EItemEffect::DivinityCapacity);
		}
	}

	// ⚠️ 建筑那一份是我把文明6 的「宜居度建筑」映射过来的引申 ——
	//    可以砍掉，主来源不受影响。
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			Total += Def.DivinityCapacity;
		});

	// --- ⭐ 跨城投射来的载量容量（BD-1-3）---
	//
	//   ⚠️ 这里第二次调 `GetRangedYieldsFor`（产出那边已经调过一次）——
	//      ⭐ BD-1 阶段全表 `EffectRange = 0`，循环体一次都不进，代价为零。
	//      ⏳ BD-3 填了真值之后若成为热点，把两次合成一次带两个出参。
	if (World)
	{
		float RangedCapacity = 0.0f;
		GetRangedYieldsFor(City, Cities, World->GetGrid(), &RangedCapacity);
		Total += RangedCapacity;
	}

	// --- ⭐⭐ 古典共和：有区域的城市额外的载量（M4.5，2026-09-11）---
	//
	//   ⚠️ 分到的是这个文明**真的冻结成功**的那一份，按有区域的城**均摊** ——
	//      ⭐ 于是犹格的池子空了的时候，这份容量会自己缩回去，
	//      ⭐⭐ 而不是凭空存在。文明越繁盛，它给得越少。
	if (World)
	{
		TArray<FDistrictHandle> Mine;
		GetDistrictsOf(City, Mine);

		const FCity* CityData = Cities.Find(City);
		if (Mine.Num() > 0 && CityData)
		{
			if (const FCivilization* Civ =
				World->GetEntities().FindCivilization(CityData->Civilization))
			{
				// ⚠️ 分母是**这个文明有区域的城数** —— 与冻结时用的口径必须一致，
				//    ⭐ 两边一飘，容量总和就对不上冻结量。
				int32 Eligible = 0;
				TArray<FCityHandle> CivCities;
				Cities.GetCitiesOf(CityData->Civilization, CivCities);
				for (FCityHandle Other : CivCities)
				{
					TArray<FDistrictHandle> Theirs;
					GetDistrictsOf(Other, Theirs);
					if (Theirs.Num() > 0) { ++Eligible; }
				}

				if (Eligible > 0)
				{
					Total += Civ->Policies.FrozenReason / (float)Eligible;
				}
			}
		}
	}

	return Total;
}

float FDistrictRegistry::GetCityDivinityLoad(FCityHandle City) const
{
	float Total = 0.0f;

	// ⭐⭐ **建在这儿的设施一律占载量**（2026-09-20，BD-1-0）。
	//
	// ⚠️⚠️ 这一段历史上来回改过两次，都是围绕「失效的设施占不占」：
	//    先是"失效照占、拆掉才止损"，后改成"失效不占、容量够了自愈"。
	//    ⭐⭐ 现在**失效这个状态整个不存在了** —— 超编直接拆楼 ——
	//    ⚠️ 于是这个问题连同它的两版答案一起消失：**在就占，拆了就不占**。
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			Total += Def.DivinityLoad;
		});

	return Total;
}

float FDistrictRegistry::GetCityDivinityHeld(FCityHandle City) const
{
	float Total = 0.0f;

	// ⚠️⚠️ **本函数与 `GetCityDivinityLoad` 现在恒等**（2026-09-20，BD-1-0）。
	//
	//   ⭐⭐ `DivinityLoad` 身兼两职，2026-09-11 因为失效而被拆成两个函数：
	//        ① **占多少载量** —— 当时只有还在运转的才占
	//        ② **持有多少神性** —— 建它时扣的那一笔，停摆也不蒸发
	//   ⚠️ 两者当年的唯一区别就是**失效的算不算**，⭐ 而失效已整个删除。
	//
	//   ⭐ 所以这里**委托给** ①，而不是复制一份相同的循环 ——
	//      ⚠️⚠️ 两份相同的代码迟早会漂移，⭐ 而神性守恒审计对这种漂移极其敏感：
	//      当年 ① 改了 ② 没改，守恒当场差了 2.0（正好一座神性仓库）。
	//   ⏳ 将来若真要再分开，从这里拆回去。
	Total = GetCityDivinityLoad(City);

	return Total;
}

float FDistrictRegistry::GetCityGoldMaintenance(FCityHandle City) const
{
	float Total = 0.0f;
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			// ⭐ 建在这儿的楼一律收维护费（BD-1-0 之后不再有例外）。
			Total += Def.GoldMaintenance;
		});
	return Total;
}

// ---------------------------------------------------------------------------
// 专家岗
// ---------------------------------------------------------------------------

int32 FDistrictRegistry::GetSpecialistSlots(FDistrictHandle Handle) const
{
	const FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return 0;
	}

	int32 Slots = 0;
	for (const FDistrictBuilding& Building : District->Buildings)
	{
		if (const FBuildingDef* Def = XWBuilding::Find(Building.Id))
		{
			Slots += Def->SpecialistSlots;
		}
	}

	// ⚠️⚠️ **文明6 的上限：每种专家最多 3 个**（M6.3-2a，已核实）。
	//
	//   规则来源：每栋建筑给 1 个专家位，一个区域最多 3 栋建筑，
	//   而一座城每种区域只能有一个 —— ⭐ 于是每种专家天然封顶 3。
	//
	// ⚠️ 内容表里有一栋楼配了 2 个位（神迹圣所）——
	//    ⭐ 那是本作独有的神迹建筑，不算破例；但**总数仍要封在 3**，
	//       否则堆神迹建筑就能无限加专家，把文明6 的这条平衡抄漏了。
	return FMath::Min(Slots, XWSpecialist::MaxSpecialistsPerDistrict);
}

int32 FDistrictRegistry::GetFreeSpecialistSlots(FDistrictHandle Handle) const
{
	const FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return 0;
	}
	return FMath::Max(0, GetSpecialistSlots(Handle) - District->Specialists.Num());
}

bool FDistrictRegistry::AssignSpecialist(FDistrictHandle Handle, FPersonHandle Person,
	FEntityRegistry& Entities)
{
	FDistrict* District = Districts.Find(Handle);
	if (!District || !Person.IsSet())
	{
		return false;
	}

	if (GetFreeSpecialistSlots(Handle) <= 0)
	{
		return false;
	}

	// ⚠️ 一个人只能在一个地方当专家 —— 先把他从别处撤下来
	const FDistrictHandle Existing = GetSpecialistDistrict(Person);
	if (Existing.IsSet())
	{
		if (Existing == Handle)
		{
			return false;   // 已经在这儿了
		}
		RemoveSpecialist(Existing, Person, Entities);
		District = Districts.Find(Handle);   // RemoveSpecialist 可能动过表
	}

	District->Specialists.Add(Person);

	// ⭐⭐ 只有**特色区域**才给他挂上培养途径。
	//
	//    2026-08-31 用户定：「其他区域的专家并不会对途径产生影响」。
	//    所以这里必须判 IsUniqueDistrict —— 少了这一句，
	//    随便进个学院也能推途径，整条 BD 设计就塌了。
	if (FPerson* PersonData = Entities.FindPerson(Person))
	{
		if (District->IsUniqueDistrict())
		{
			// ⭐ 换途径就换记录 —— ⚠️ 进度在 PathwayProgress 里，不在这儿清（M8.6-1）
			if (PersonData->TrainingPathway != District->Pathway)
			{
				PersonData->TrainingPathway = District->Pathway;
			}
		}
		else
		{
			// 普通区域的专家不培养任何途径
			PersonData->TrainingPathway = FName();
		}
	}

	return true;
}

bool FDistrictRegistry::RemoveSpecialist(FDistrictHandle Handle, FPersonHandle Person,
	FEntityRegistry& Entities)
{
	FDistrict* District = Districts.Find(Handle);
	if (!District || District->Specialists.Remove(Person) == 0)
	{
		return false;
	}

	// 离岗就停止积累。
	// ⚠️ 但**已经写进履历的段落不会消失** —— 那是历史，不是状态。
	if (FPerson* PersonData = Entities.FindPerson(Person))
	{
		PersonData->TrainingPathway = FName();
	}

	return true;
}

FDistrictHandle FDistrictRegistry::GetSpecialistDistrict(FPersonHandle Person) const
{
	// ⚠️ 按注册表槽位遍历，不按哈希 —— 保证可复现
	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);

	for (FDistrictHandle Handle : All)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->Specialists.Contains(Person))
		{
			return Handle;
		}
	}
	return FDistrictHandle();
}

int32 FDistrictRegistry::GetCityAppeasementSlots(FCityHandle City) const
{
	int32 Total = 0;

	// ⚠️ 目前只有宫殿提供格子。
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def)
		{
			Total += Def.AppeasementSlots;
		});

	return Total;
}

FDistrictHandle FDistrictRegistry::AddPrebuiltDistrict(FDistrict&& District)
{
	const int32 TileIndex = District.TileIndex;
	if (TileIndex == INDEX_NONE || HasDistrictAt(TileIndex))
	{
		return FDistrictHandle();
	}

	District.bAdjacencyDirty = true;

	const FDistrictHandle Handle = Districts.Add(MoveTemp(District));
	if (!Handle.IsSet())
	{
		return FDistrictHandle();
	}

	TileToDistrict.Add(TileIndex, Handle);

	// ⚠️ 城市中心也是相邻源（「每 2 个邻接区域 +1」把它算在内），
	//    所以周围的缓存照样要失效。
	InvalidateAllAdjacency();
	return Handle;
}

bool FDistrictRegistry::HasDistrictTypeInCity(FCityHandle City, EDistrictType Type) const
{
	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);

	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->Type == Type)
		{
			return true;
		}
	}
	return false;
}
