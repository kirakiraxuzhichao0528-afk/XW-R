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

void DemolishOverloadedFacilities(FCityHandle City,
	const FCityRegistry& Cities, FDistrictRegistry& Districts,
	TArray<FName>& OutDemolished, const FXWWorld* World)
{
	OutDemolished.Reset();

	const FCityDivinityStatus Status = GetStatus(City, Cities, Districts, World);

	// ⭐ 没超编就什么都不做 —— ⚠️⚠️ 注意这与旧版的一个**实质差别**：
	//    旧版即使不超编也要跑一趟（那时要给失效的设施**复活**的机会），
	//    ⭐⭐ 而现在拆掉的楼不会回来，不超编时这里无事可做。
	if (Status.GetLoadOverflow() <= 0.0f)
	{
		return;
	}

	// ⚠️ 按注册表槽位取，倒序遍历 = 建造顺序的倒序。⭐ 确定性，不按哈希。
	TArray<FDistrictHandle> Handles;
	Districts.GetDistrictsOf(City, Handles);

	for (int32 DistrictIndex = Handles.Num() - 1; DistrictIndex >= 0; --DistrictIndex)
	{
		const FDistrict* District = Districts.Find(Handles[DistrictIndex]);
		if (!District) { continue; }

		for (int32 Index = District->Buildings.Num() - 1; Index >= 0; --Index)
		{
			const FName BuildingId = District->Buildings[Index].Id;

			const FBuildingDef* Def = XWBuilding::Find(BuildingId);
			if (!Def || Def->DivinityLoad <= 0.0f)
			{
				continue;   // 不占载量的楼不受牵连
			}

			// ⚠️⚠️ `RemoveBuilding` 会**连带拆掉以它为前置的楼** ——
			//    ⭐ 所以这一下可能拆掉不止一栋。⚠️ `OutDemolished` 只记我们
			//       点名的那一栋，连带的那些不在名单上（⏳ 要记得让 RemoveBuilding
			//       回报才行，🔗 挂在 BD-5）。
			// ⚠️ 取完 id 再删 —— ⭐ 删完 District/Buildings 的引用就不能用了。
			Districts.RemoveBuilding(Handles[DistrictIndex], BuildingId);
			OutDemolished.Add(BuildingId);
			return;   // ⭐ 一回合只拆一栋 —— 不可逆，更要给人反应的时间
		}
	}
}

} // namespace XWDivinityOverflow
