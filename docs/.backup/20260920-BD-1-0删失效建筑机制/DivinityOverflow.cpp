// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinityOverflow.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"

namespace XWDivinityOverflow
{

FCityDivinityStatus GetStatus(FCityHandle City,
	const FCityRegistry& Cities, const FDistrictRegistry& Districts,
	const FXWWorld* World)
{
	FCityDivinityStatus Status;

	if (const FCity* CityData = Cities.Find(City))
	{
		Status.StoredDivinity = CityData->StoredDivinity;
	}

	Status.StorageCapacity = Districts.GetCityDivinityStorage(City);
	Status.FacilityLoad = Districts.GetCityDivinityLoad(City);
	Status.LoadCapacity = Districts.GetCityDivinityCapacity(City, Cities, World);

	return Status;
}

bool HasCapacityFor(FCityHandle City, float ExtraLoad,
	const FCityRegistry& Cities, const FDistrictRegistry& Districts,
	const FXWWorld* World)
{
	const FCityDivinityStatus Status = GetStatus(City, Cities, Districts, World);
	return Status.FacilityLoad + ExtraLoad <= Status.LoadCapacity;
}

void DeactivateOverloadedFacilities(FCityHandle City,
	const FCityRegistry& Cities, FDistrictRegistry& Districts,
	TArray<FName>& OutDeactivated, const FXWWorld* World,
	TArray<FName>* OutReactivated)
{
	OutDeactivated.Reset();
	if (OutReactivated) { OutReactivated->Reset(); }

	const FCityDivinityStatus Status = GetStatus(City, Cities, Districts, World);

	// ⚠️ 按注册表槽位取，倒序遍历 = 建造顺序的倒序。⭐ 确定性，不按哈希。
	TArray<FDistrictHandle> Handles;
	Districts.GetDistrictsOf(City, Handles);

	// --- ① 超编了：废掉**最后建的**那一栋 ---------------------------
	if (Status.GetLoadOverflow() > 0.0f)
	{
		for (int32 DistrictIndex = Handles.Num() - 1; DistrictIndex >= 0; --DistrictIndex)
		{
			FDistrict* District = Districts.Find(Handles[DistrictIndex]);
			if (!District) { continue; }

			for (int32 Index = District->Buildings.Num() - 1; Index >= 0; --Index)
			{
				FDistrictBuilding& Building = District->Buildings[Index];
				if (!Building.bActive) { continue; }

				const FBuildingDef* Def = XWBuilding::Find(Building.Id);
				if (!Def || Def->DivinityLoad <= 0.0f)
				{
					continue;   // 不占载量的楼不受牵连
				}

				Building.bActive = false;
				OutDeactivated.Add(Building.Id);
				return;   // ⭐ 一回合只废一栋 —— 给人反应的时间
			}
		}
		return;
	}

	// --- ② 没超编：看有没有能回来的 ---------------------------------
	//
	// ⭐⭐ 复活不要钱（2026-09-11 用户改定）：**容量够了它自己回来**。
	//
	// ⚠️⚠️ 这里不会来回抖，理由值得写下来：⭐ 失效的那一栋**已经不占载量**了，
	//    所以"刚废掉就发现又装得下"这件事不会发生 ——
	//    废掉它正是因为 `占用 > 容量`，把它的那份减掉之后剩下的仍然顶着容量。
	//    ⭐ 要它回来，必须有**新的**容量（补安抚物）或**别的**设施先腾位置。
	if (!OutReactivated)
	{
		return;
	}

	float Room = Status.LoadCapacity - Status.FacilityLoad;

	// ⭐ 正序 = 建造顺序：先建的先回来，与失效的顺序正好相反。
	for (int32 DistrictIndex = 0; DistrictIndex < Handles.Num(); ++DistrictIndex)
	{
		FDistrict* District = Districts.Find(Handles[DistrictIndex]);
		if (!District) { continue; }

		for (FDistrictBuilding& Building : District->Buildings)
		{
			if (Building.bActive) { continue; }

			const FBuildingDef* Def = XWBuilding::Find(Building.Id);
			if (!Def || Def->DivinityLoad <= 0.0f)
			{
				continue;
			}

			if (Def->DivinityLoad > Room)
			{
				continue;   // ⚠️ 这一栋还装不下，看下一栋
			}

			Building.bActive = true;
			Room -= Def->DivinityLoad;
			OutReactivated->Add(Building.Id);
			return;   // ⭐ 同样一回合只回一栋，读起来才跟得上
		}
	}
}

} // namespace XWDivinityOverflow
