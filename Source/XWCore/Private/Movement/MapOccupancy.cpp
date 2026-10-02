// Copyright Epic Games, Inc. All Rights Reserved.

#include "Movement/MapOccupancy.h"
#include "World/Diplomacy.h"

#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"

void FMapOccupancy::Rebuild(const FEntityRegistry& Registry)
{
	TileToPeople.Reset();

	Registry.ForEachPerson(
		[this](FPersonHandle Handle, const FPerson& Person)
		{
			if (Person.IsOnMap())
			{
				TileToPeople.FindOrAdd(Person.TileIndex).Add(Handle);
			}
		});
}

void FMapOccupancy::OnPersonMoved(FPersonHandle Person, int32 FromTile, int32 ToTile)
{
	if (FromTile != INDEX_NONE)
	{
		if (TArray<FPersonHandle>* People = TileToPeople.Find(FromTile))
		{
			People->Remove(Person);
			if (People->Num() == 0)
			{
				// 空了就摘掉，保持稀疏
				TileToPeople.Remove(FromTile);
			}
		}
	}

	if (ToTile != INDEX_NONE)
	{
		TileToPeople.FindOrAdd(ToTile).AddUnique(Person);
	}
}

void FMapOccupancy::OnPersonRemoved(FPersonHandle Person, int32 FromTile)
{
	OnPersonMoved(Person, FromTile, INDEX_NONE);
}

TConstArrayView<FPersonHandle> FMapOccupancy::GetPeopleAt(int32 TileIndex) const
{
	if (const TArray<FPersonHandle>* People = TileToPeople.Find(TileIndex))
	{
		return *People;
	}
	return TConstArrayView<FPersonHandle>();
}

bool FMapOccupancy::HasForeignerAt(int32 TileIndex, FCivilizationHandle Viewer,
	const FEntityRegistry& Registry) const
{
	for (FPersonHandle Handle : GetPeopleAt(TileIndex))
	{
		const FPerson* Person = Registry.FindPerson(Handle);
		if (Person && Person->Civilization != Viewer)
		{
			return true;
		}
	}
	return false;
}

/**
 * ⭐⭐ 这一格上有没有**站着的**外国人（M7.3）。
 *
 * ⚠️⚠️ 与 `HasForeignerAt` 只差「站着」两个字，⭐ 但那两个字很要紧：
 *    控制区问的是「**谁拦得住我**」，⚠️ 而一个重伤倒地的人
 *    既打不了你、也拦不住你 —— ⭐ 让他继续逼停一支军队说不通。
 *
 * ⚠️ 之所以另开一个函数而不是直接改 `HasForeignerAt`：
 *    ⭐ 后者的名字就是「这格有没有外国人」，那个问题的答案**没变** ——
 *       ⚠️ 顺手改掉它的语义，别处再问这句话时会拿到一个不对的答案。
 */
static bool HasStandingHostileAt(const FMapOccupancy& Occupancy, int32 TileIndex,
	const FPerson& Viewer, const FEntityRegistry& Registry)
{
	for (FPersonHandle Handle : Occupancy.GetPeopleAt(TileIndex))
	{
		const FPerson* Person = Registry.FindPerson(Handle);
		if (Person && Person != &Viewer && Person->IsStanding() && XWDiplomacy::BlocksZoneOfControl(Registry, Viewer, *Person))
		{
			return true;
		}
	}
	return false;
}

bool FMapOccupancy::IsInHostileZoneOfControl(int32 TileIndex, const FPerson& Viewer,
	const FEntityRegistry& Registry, const FHexGrid& Grid) const
{
	// ⭐⭐ 只有**站着的**外国人才施加控制区（M7.3，2026-09-06 用户定）——
	//    ⚠️ 「重伤者，不能有 ZoC」：⭐ 他不能移动、不能攻击、不占格，
	//       那也就没有理由逼停一支从他身上走过去的军队。
	//
	// 自己脚下就有站着的外国人
	if (HasStandingHostileAt(*this, TileIndex, Viewer, Registry))
	{
		return true;
	}

	// 相邻一圈有站着的外国人
	TArray<int32> Neighbors;
	Grid.GetNeighbors(TileIndex, Neighbors);
	for (int32 NeighborIndex : Neighbors)
	{
		if (HasStandingHostileAt(*this, NeighborIndex, Viewer, Registry))
		{
			return true;
		}
	}

	return false;
}
