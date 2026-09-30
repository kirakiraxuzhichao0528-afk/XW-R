// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Missionary.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

namespace XWMissionary
{

namespace
{
	/** 他是不是某座城的城主（按城注册表序找，找到即止） */
	bool IsGovernor(const FXWWorld& World, FPersonHandle Person)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (City && City->Governor == Person) { return true; }
		}
		return false;
	}
}

float GetKeep(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || Person->IsMonster()) { return 0.0f; }
	const FFaithParams& Params = World.FaithParams;
	const int32 Index = FMath::Clamp((int32)Person->Rank, 0, (int32)UE_ARRAY_COUNT(Params.KeepByRank) - 1);   // 神按准神
	const float Base = Params.KeepByRank[Index];
	return IsGovernor(World, Handle) ? Base * Params.GovernorKeepMultiplier : Base;
}

float GetPreach(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || Person->IsMonster()) { return 0.0f; }
	return Person->GetEffectiveAttribute(EAttribute::Intelligence) * World.FaithParams.PreachMultiplier;
}

} // namespace XWMissionary
