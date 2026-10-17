// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Aging.h"

#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/XWWorld.h"

namespace XWAging
{
namespace
{
	/** 从句柄（和年龄）推一个 [0, 1) 的数：同一个人、同一岁永远一样，不动世界的随机流 */
	float HashUnit(FPersonHandle Handle, int32 Salt)
	{
		const uint32 H = HashCombine(GetTypeHash(Handle), ::GetTypeHash(Salt * 2654435761u + 0x9E3779B9u));
		return (H % 1000000u) / 1000000.0f;
	}
}

float GetLifespan(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person)
{
	const FAgingParams& P = World.AgingParams;
	if (Person.Rank >= ESequenceRank::QuasiGod) { return -1.0f; }   // 准神及以上不老死
	float Bonus = 0.0f;
	for (int32 R = 1; R <= (int32)Person.Rank && R <= 5; ++R) { Bonus += P.RankBonus[R - 1]; }   // 逐档累加
	const float Roll = HashUnit(Handle, 0) * 2.0f - 1.0f;   // -1 ~ 1
	return P.MortalLifespan + Roll * P.MortalVariance + Bonus;
}

bool IsNewYear(const FXWWorld& World)
{
	const int32 TurnsPerYear = World.AgingParams.TurnsPerYear;
	const int32 Turn = World.GetCurrentTurn();
	return TurnsPerYear > 0 && Turn > 0 && Turn % TurnsPerYear == 0;
}

int32 Tick(FXWWorld& World)
{
	const FAgingParams& P = World.AgingParams;
	if (!IsNewYear(World)) { return 0; }

	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	TArray<FPersonHandle> Dying;
	for (FPersonHandle H : People)
	{
		FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person || Person->IsMonster()) { continue; }
		++Person->Age;
		const float Lifespan = GetLifespan(World, H, *Person);
		if (Lifespan < 0.0f || Person->Age <= Lifespan) { continue; }
		const float Over = Person->Age - Lifespan;   // 过了寿命几年（>0）
		const float Chance = FMath::Min(1.0f, FMath::CeilToFloat(Over) * P.DeathChancePerYear);
		if (HashUnit(H, Person->Age) < Chance) { Dying.Add(H); }
	}
	for (FPersonHandle H : Dying)
	{
		if (const FPerson* Person = World.GetEntities().FindPerson(H))
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] %s died of old age (age %d, lifespan %.0f)"), *Person->Name, Person->Age, GetLifespan(World, H, *Person));
		}
		World.KillPerson(H);
	}
	return Dying.Num();
}

} // namespace XWAging
