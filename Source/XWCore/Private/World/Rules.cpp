// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rules.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "HAL/PlatformTime.h"
#include "World/Observation.h"
#include "World/XWWorld.h"

namespace XWRules
{

namespace
{
	void Issue(FXWWorld& World, FCivilizationHandle Civ, const TArray<FXWCommand>& Orders)
	{
		FRuleStats& Stats = World.RuleStats.FindOrAdd(Civ);
		if (Stats.ByVerb.Num() == 0) { Stats.ByVerb.Init(0, (int32)ECommandVerb::Num); }
		for (FXWCommand Order : Orders)
		{
			Order.Source = ECommandSource::Rule;
			const FCommandResult R = XWCommand::Issue(World, Order);
			++Stats.Issued;
			if (R.bOk) { ++Stats.Succeeded; }
			if (Stats.ByVerb.IsValidIndex((int32)Order.Verb)) { ++Stats.ByVerb[(int32)Order.Verb]; }
		}
	}
}

void RunTurn(FXWWorld& World)
{
	if (!World.AIParams.bRuleAI) { return; }

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
	for (FCivilizationHandle Civ : Civs)
	{
		if (!World.GetEntities().FindCivilization(Civ)) { continue; }

		// 王先下：城主看得到王这回合刚下的令（城主局面的 kingOrders）
		double Start = FPlatformTime::Seconds();
		const FCivObservation CivObs = XWObserve::ObserveCivilization(World, Civ);
		World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
		if (CivObs.Issuer.IsSet())
		{
			TArray<FXWCommand> Orders;
			DecideKing(World, CivObs, Orders);
			Issue(World, Civ, Orders);
		}

		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle City : Cities)
		{
			if (!World.GetCities().Find(City)) { continue; }   // 前面的指令可能让城没了（摧毁、迁徙易主）
			Start = FPlatformTime::Seconds();
			const FCityObservation CityObs = XWObserve::ObserveCity(World, City);
			World.RuleObserveSeconds += FPlatformTime::Seconds() - Start;
			if (!CityObs.Issuer.IsSet()) { continue; }
			TArray<FXWCommand> Orders;
			DecideGovernor(World, CityObs, Orders);
			Issue(World, Civ, Orders);
		}
	}
	++World.RuleTurns;
}

void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders)
{
	// c1：骨架，不做决定（c2 填：研究、政令、图纸提前、外交）
}

void DecideGovernor(const FXWWorld& World, const FCityObservation& Observation, TArray<FXWCommand>& OutOrders)
{
	// c1：骨架，不做决定（c3 填：排产、购买、项目、买地、动荡下令、开商路）
}

void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines)
{
	if (!World.AIParams.bRuleAI)
	{
		OutLines.Add(TEXT("规则兜底：关着"));
		return;
	}
	OutLines.Add(FString::Printf(TEXT("规则兜底：跑了 %d 回合，观察层平均每回合 %.1f 毫秒"),
		World.RuleTurns, World.RuleTurns > 0 ? World.RuleObserveSeconds * 1000.0 / World.RuleTurns : 0.0));
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FRuleStats* Stats = World.RuleStats.Find(Civ);
		FString Verbs;
		if (Stats)
		{
			for (int32 V = 0; V < Stats->ByVerb.Num(); ++V)
			{
				if (Stats->ByVerb[V] > 0) { Verbs += FString::Printf(TEXT(" %s %d"), GetCommandVerbName((ECommandVerb)V), Stats->ByVerb[V]); }
			}
		}
		OutLines.Add(FString::Printf(TEXT("规则兜底「%s」：下令 %d 条，成 %d 条%s%s"), C ? *C->Name : TEXT("?"),
			Stats ? Stats->Issued : 0, Stats ? Stats->Succeeded : 0, Verbs.IsEmpty() ? TEXT("") : TEXT("｜"), *Verbs));
	}
}

} // namespace XWRules
