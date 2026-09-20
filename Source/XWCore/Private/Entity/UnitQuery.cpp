// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/UnitQuery.h"

#include "Entity/EntityRegistry.h"

namespace XWUnits
{

bool Matches(const FPerson& Person, const FUnitFilter& Filter)
{
	// ⚠️ 两个互斥开关同时打开时返回 false —— 那是调用方写错了，
	//    与其猜他想要哪个，不如让结果明显为空。
	if (Filter.bExcludeAvatars && Filter.bAvatarsOnly)
	{
		return false;
	}

	if (Filter.Civilization.IsSet() && Person.Civilization != Filter.Civilization)
	{
		return false;
	}

	if (Filter.bOnMapOnly && !Person.IsOnMap())
	{
		return false;
	}

	if (Filter.bExcludeAvatars && Person.IsAvatar())
	{
		return false;
	}

	if (Filter.bAvatarsOnly && !Person.IsAvatar())
	{
		return false;
	}

	if (Filter.bExcludeIncapacitated && Person.IsIncapacitated())
	{
		return false;
	}

	if (Filter.bRogueOnly && !Person.bRogue)
	{
		return false;
	}

	return true;
}

void ForEach(const FEntityRegistry& Entities, const FUnitFilter& Filter,
	TFunctionRef<void(FPersonHandle, const FPerson&)> Fn)
{
	// ⭐ 槽位顺序 —— 确定性。不要换成哈希序。
	Entities.ForEachPerson(
		[&Filter, &Fn](FPersonHandle Handle, const FPerson& Person)
		{
			if (Matches(Person, Filter))
			{
				Fn(Handle, Person);
			}
		});
}

void Collect(const FEntityRegistry& Entities, const FUnitFilter& Filter,
	TArray<FPersonHandle>& OutHandles)
{
	OutHandles.Reset();
	ForEach(Entities, Filter,
		[&OutHandles](FPersonHandle Handle, const FPerson&)
		{
			OutHandles.Add(Handle);
		});
}

int32 Count(const FEntityRegistry& Entities, const FUnitFilter& Filter)
{
	int32 Total = 0;
	ForEach(Entities, Filter,
		[&Total](FPersonHandle, const FPerson&)
		{
			++Total;
		});
	return Total;
}

void CollectMortals(const FEntityRegistry& Entities,
	FCivilizationHandle Civilization, TArray<FPersonHandle>& OutHandles)
{
	FUnitFilter Filter;
	Filter.Civilization = Civilization;
	Filter.bExcludeAvatars = true;
	Collect(Entities, Filter, OutHandles);
}

void CollectMortalsOnMap(const FEntityRegistry& Entities,
	FCivilizationHandle Civilization, TArray<FPersonHandle>& OutHandles)
{
	FUnitFilter Filter;
	Filter.Civilization = Civilization;
	Filter.bExcludeAvatars = true;
	Filter.bOnMapOnly = true;
	Collect(Entities, Filter, OutHandles);
}

} // namespace XWUnits
