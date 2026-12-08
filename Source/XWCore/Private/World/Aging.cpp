// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Aging.h"

#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/SequenceTable.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"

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
	const float Life = GetSequenceLifespan(Person.Rank);   // 序列表；负数 = 不老死
	if (Life < 0.0f) { return -1.0f; }
	// 折寿（人格标签的寿命效果写进来，正数是加寿）照减；不老死的阶不减
	// 不减到负数：负数在这里表示「不老死」
	if (Person.Rank != ESequenceRank::Mortal) { return FMath::Max(0.0f, Life - Person.LifespanLost); }
	// -1 ~ 1，两次取平均：中间多、两头少（三角分布）；只有凡人上下浮动
	const float Roll = HashUnit(Handle, 0) + HashUnit(Handle, -1) - 1.0f;
	return FMath::Max(0.0f, Life + Roll * P.MortalVariance - Person.LifespanLost);
}

bool IsAtLifespan(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person)
{
	const float Life = GetLifespan(World, Handle, Person);
	return Life >= 0.0f && static_cast<float>(Person.Age) >= Life;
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
		// 衰老：过了寿命的一定比例，四维的当前值一年年往下掉，快到寿命时掉得快；不老死的人不衰老
		if (Lifespan > 0.0f && Person->Age > FMath::Max(Lifespan * P.DeclineStartShare, static_cast<float>(XWLifeStage::GetAdultAge())))
		{
			const float Rate = Person->Age >= Lifespan * P.DeclineLateShare ? P.DeclineLatePerYear : P.DeclinePerYear;
			for (float& Value : Person->Attributes.Values) { Value *= FMath::Max(0.0f, 1.0f - Rate); }
		}
		if (Lifespan < 0.0f || Person->Age <= Lifespan || World.bDebugNoOldAge) { continue; }
		const float Over = Person->Age - Lifespan;   // 过了寿命几年（>0）
		const float Chance = FMath::Min(1.0f, FMath::CeilToFloat(Over) * P.DeathChancePerYear);
		if (HashUnit(H, Person->Age) < Chance) { Dying.Add(H); }
	}
	for (FPersonHandle H : Dying)
	{
		if (const FPerson* Person = World.GetEntities().FindPerson(H))
		{
			UE_LOG(LogXWCore, Log, TEXT("[XW.Aging] %s died of old age (age %d, lifespan %.0f)"), *Person->Name, Person->Age, GetLifespan(World, H, *Person));
		}
		World.KillPerson(H, FPersonHandle(), TEXT("OldAge"));   // 死因给死亡通知（灭亡结局读）
	}
	return Dying.Num();
}

} // namespace XWAging
