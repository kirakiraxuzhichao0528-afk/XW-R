// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityGrowth.h"

#include "World/CityYields.h"

#include "Entity/PersonTemplate.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonFactory.h"
#include "World/Diplomacy.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

namespace XWCityGrowth
{

float GetFoodRequiredForNextPop(int32 CurrentPopulation, const FCityGrowthParams& Params, float FoodPercent)
{
	// 文明6 式的「基础 + 增量」曲线：越往后越慢，但起步不至于高不可攀。
	//
	// ⚠️ 早先是 `Base × 人口^指数`，人口 3 就要 78 食物 ——
	//    三人建城起步就是人口 3，于是新城**第一个门槛**就是文明6 的五倍高。
	//    乘法曲线在"从 1 开始长"时没问题，在"从 3 开始长"时就崩了。
	const float Steps = static_cast<float>(FMath::Max(0, CurrentPopulation - 1));
	return (Params.BaseFoodToGrow
		+ Params.FoodPerPopStep * FMath::Pow(Steps, Params.FoodGrowthExponent)) * FMath::Max(0.0f, 1.0f + FoodPercent / 100.0f);
}

float GetHousingGrowthMultiplier(int32 Population, float Housing,
	const FCityGrowthParams& Params)
{
	const float Headroom = Housing - static_cast<float>(Population);

	// ⭐ 文明6 的真实规则是**阶梯**，不是线性衰减：
	//
	//      住房 − 人口 >= 2   →  100%
	//      住房 − 人口 == 1   →   50%
	//      住房 − 人口 == 0   →   25%   ⚠️ 不是 0
	//      住房 <  人口       →    0%
	//
	// ⚠️ 曾把余量 0 写成完全停滞，那让城市一顶到住房上限就**彻底不长**，
	//    而文明6 还能以四分之一的速度继续爬。差别不报错，只是节奏偏慢。
	if (Headroom < 0.0f)
	{
		return 0.0f;
	}
	if (Headroom < 1.0f)
	{
		return Params.bHardStopAtHousing ? Params.GrowthAtHousingCap : 0.0f;
	}
	if (Headroom < 2.0f)
	{
		return Params.GrowthAtOneHeadroom;
	}
	return 1.0f;
}

bool TickCityGrowth(FCityHandle CityHandle, const FYields& CityYields,
	FCityRegistry& Cities, FEntityRegistry& Entities, FReasonPool& ReasonPool,
	FRandomStream& Stream, const FCityGrowthParams& GrowthParams,
	const FReasonTraitParams& ReasonParams,
	float ExternalGrowthMultiplier,
	float GrowthFoodPercent,
	FTakeAuthoredPerson TakeAuthored, FTakeImmigrant TakeImmigrant,
	FPersonHandle& OutNewborn, FAppearance& OutAppearance, bool& bOutFromPool,
	bool& bOutImmigrant)
{
	OutNewborn = FPersonHandle();
	bOutFromPool = false;
	bOutImmigrant = false;

	FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return false;
	}

	const int32 Population = City->GetPopulation();

	// --- 食物收支 ---
	//
	// ⚠️ 消耗只算**没在罢工的人**（M2.7）。罢工者不工作、也不吃粮。
	//    ⭐ 这一条是整套机制能自我修复的唯一原因：罢工会让产出下降，
	//       若消耗一点不减，缺口只会越来越大、一个接一个罢工且永远回不来 ——
	//       那是单向死亡螺旋，只是没人死。
	int32 ActivePopulation = 0;
	for (FPersonHandle Citizen : City->Citizens)
	{
		const FPerson* Person = Entities.FindPerson(Citizen);
		if (Person && !Person->bOnStrike)
		{
			++ActivePopulation;
		}
	}

	const float FoodProduced = CityYields.Get(EYieldType::Food);
	const float FoodConsumed = ActivePopulation * GrowthParams.FoodPerCitizen;
	float FoodSurplus = FoodProduced - FoodConsumed;

	// 住房只压制**增长**，不压制罢工。
	if (FoodSurplus > 0.0f)
	{
		FoodSurplus *= GetHousingGrowthMultiplier(Population, City->Housing, GrowthParams);

		// ⭐⭐ 外部的增长修正 —— ⚠️ **安宁度 × 忠诚度**（旧 H-98 步骤 2b / 5）。
		//
		//   ⚠️ 与产出修正**是两件事**：⭐ 安宁度那边扣的是**非食物**产出，
		//      ⭐⭐ 食物这一侧由这里管 —— 合成一个数一定会把其中一边算错。
		//   ⚠️ 同样只压制**增长**，不管饿死（饿死看的是存粮见底）。
		FoodSurplus *= ExternalGrowthMultiplier;
	}

	City->FoodStockpile += FoodSurplus;

	// --- 缺粮：饿死一个人（玩家介入 B-d，用户 2026-10-10 定，全部文明）---
	//
	// 文明6 存粮见底就掉一级人口。本作的人是具体的人：这里只记「要饿死一个」，
	// 挑谁、杀人在 `FXWWorld` 里做（AI 的城当场按 `PickStarveVictim`，犹格的城等玩家选）；
	// 死的人理性回犹格（`KillPerson`）。存粮归零，这一回合的代价就是这个人。
	// 以前罢工的人（`bOnStrike`）不再新出现，下面复工那一段照旧让留下来的回来。
	if (City->FoodStockpile < 0.0f)
	{
		City->bStarving = true;
		City->FoodStockpile = 0.0f;
	}
	else if (FoodSurplus >= GrowthParams.FoodPerCitizen)
	{
		// ⭐ 盈余够养活一个人才复工 —— 只要求「转正」的话，
		//    复工者一回来就把盈余吃回负数，会在罢工与复工之间来回抖。
		//    ⭐ 复工顺序与罢工相反：序列最高的先回来。
		FPersonHandle Strongest;
		ESequenceRank StrongestRank = ESequenceRank::Mortal;

		for (FPersonHandle Citizen : City->Citizens)   // 数组序 —— 确定性
		{
			const FPerson* Person = Entities.FindPerson(Citizen);
			if (!Person || !Person->bOnStrike)
			{
				continue;
			}
			if (!Strongest.IsSet() || Person->Rank > StrongestRank)
			{
				Strongest = Citizen;
				StrongestRank = Person->Rank;
			}
		}

		if (Strongest.IsSet())
		{
			if (FPerson* Person = Entities.FindPerson(Strongest))
			{
				Person->bOnStrike = false;
			}
			// ⭐ 不在这里派工 —— 下一次 AutoAssignCitizens 会捡起他。
		}
	}

	// --- 人口增长 ---
	const float Required = GetFoodRequiredForNextPop(Population, GrowthParams, GrowthFoodPercent);
	if (City->FoodStockpile < Required)
	{
		return false;
	}

	City->FoodStockpile -= Required;

	// --- ⭐⭐⭐ 先看**排队名单**（XY-9，2026-09-21 用户定：优先于出生池）---
	//
	//   ⚠️⚠️ 入城是**转移**，不是出生 —— 下面出生那条路上的三件事**一件都不做**：
	//      ⭐ 不 `AddPerson`（他早就存在）、⚠️⚠️ 不 `DrawCapacityFromPool`
	//      （他出生时已经划过一次，再划理性守恒当场就破）、不耗出生池。
	//   ⭐ 他已经从地图上撤下了（入队时撤的），这里只改归属、编进市民。
	{
		FPersonHandle Immigrant;
		if (TakeImmigrant(Immigrant))
		{
			if (FPerson* Person = Entities.FindPerson(Immigrant))
			{
				Entities.ReassignPerson(Immigrant, City->Civilization);
				Cities.AddCitizen(CityHandle, Immigrant, Entities);
				OutNewborn = Immigrant;
				bOutImmigrant = true;
				return true;
			}
		}
	}

	// ⭐ 真的诞生一个人 —— 有姓名、人格、四维、理性容量。
	//    他从此刻起就是一个可以被派出去、被培养、被献祭的具体的人。
	// ⭐⭐ 造人现在只有**一个入口**（2026-09-19）——
	//    ⚠️ 以前是 `RollMortal` + `RollReasonTraits` 两个命名空间各管一半，
	//       ⭐ 漏调一个就出一个天赋全 0 的人，而那不报错。
	// --- ⭐⭐ 先从**出生池**取（2026-09-20）---
	//
	//   ⭐ 用户定：「剩下所有的角色都是通过城市的人口增长投放的」——
	//      工坊里做好的那批人是在这里进世界的。
	//   ⚠️ 取不到（池子空了 / 从来没灌过）就退回随机滚，
	//      ⭐ 池子那边会出一次声说明是哪种情况。
	FPerson Newborn;
	bOutFromPool = TakeAuthored(Newborn, OutAppearance);

	if (!bOutFromPool)
	{
		Newborn = XWPersonTemplates::RollDefault(Stream);
	}
	Newborn.State = EPersonState::InCity;
	Newborn.TileIndex = INDEX_NONE;

	const FPersonHandle Handle = Entities.AddPerson(City->Civilization, MoveTemp(Newborn));
	if (!Handle.IsSet())
	{
		return false;
	}

	Cities.AddCitizen(CityHandle, Handle, Entities);

	// ⭐⭐ 从犹格的全局池里**划走他的理性容量**（2026-09-19 新模型）。
	//
	//   ⭐ 这就是「文明越繁盛，犹格越疯」的全部机制 ——
	//     不需要额外的惩罚规则，活人越多、犹格残余的理性就越少。
	//   ⚠️⚠️ 而新模型里还多一层：池子快干了的时候，
	//     ⭐⭐ 后来出生的人**盒子就真的小** —— ⚠️ 接不住神性。
	if (FPerson* NewbornPerson = Entities.FindPerson(Handle))
	{
		XWReason::DrawCapacityFromPool(*NewbornPerson, ReasonPool);
	}

	OutNewborn = Handle;
	return true;
}


bool CanStarve(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle Person)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !Person.IsSet() || !City->Citizens.Contains(Person)) { return false; }
	return Person != World.GetCities().GetKingOf(City->Civilization);   // 王不挨饿（犹格文明里就是主角）
}

FPersonHandle PickStarveVictim(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FPersonHandle(); }
	FPersonHandle Weakest;
	ESequenceRank WeakestRank = ESequenceRank::Num;
	for (FPersonHandle Citizen : City->Citizens)   // 数组序 —— 确定性；序列最低的先
	{
		const FPerson* Person = World.GetEntities().FindPerson(Citizen);
		if (!Person || !CanStarve(World, CityHandle, Citizen)) { continue; }
		if (!Weakest.IsSet() || Person->Rank < WeakestRank)
		{
			Weakest = Citizen;
			WeakestRank = Person->Rank;
		}
	}
	return Weakest;
}
} // namespace XWCityGrowth
