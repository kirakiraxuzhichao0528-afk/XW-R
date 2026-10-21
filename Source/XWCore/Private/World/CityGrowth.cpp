// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityGrowth.h"
#include "World/Governor.h"

#include "World/CityYields.h"

#include "Entity/PersonTemplate.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonFactory.h"
#include "World/Bonds.h"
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
	float GrowthFoodKeepPercent,
	FBearChild BearChild, FTakeImmigrant TakeImmigrant,
	FPersonHandle& OutNewborn, bool& bOutBorn,
	bool& bOutImmigrant)
{
	OutNewborn = FPersonHandle();
	bOutBorn = false;
	bOutImmigrant = false;

	FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return false;
	}

	const int32 Population = City->GetPopulation();

	// --- 食物收支：每个市民吃一份（罢工 2026-10-10 起不再出现，重做落地 2e 删了残余）---
	int32 ActivePopulation = 0;
	for (FPersonHandle Citizen : City->Citizens)
	{
		if (Entities.FindPerson(Citizen)) { ++ActivePopulation; }
	}

	const float FoodProduced = CityYields.Get(EYieldType::Food);
	const float FoodConsumed = ActivePopulation * GrowthParams.FoodPerCitizen;
	float FoodSurplus = FoodProduced - FoodConsumed;

	// 住房只压制**增长**，不管饿死。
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
	if (City->FoodStockpile < 0.0f)
	{
		City->bStarving = true;
		City->FoodStockpile = 0.0f;
	}

	// --- 人口增长 ---
	const float Required = GetFoodRequiredForNextPop(Population, GrowthParams, GrowthFoodPercent);
	if (City->FoodStockpile < Required)
	{
		return false;
	}

	City->FoodStockpile -= Required * (1.0f - FMath::Clamp(GrowthFoodKeepPercent, 0.0f, 100.0f) / 100.0f);   // 留一部分（3d-7）

	// --- 先看城里能生的夫妻（重做落地 2c）：生下一个 0 岁的孩子 ---
	// --- 没有就看**排队名单**（XY-9）：入城是**转移**，不是出生 —— 不 `AddPerson`、不划理性（他出生时划过）、不耗出生池 ---
	// --- 再没有就随机生成一个成年外来者（2c 用户定乙，保留原来的兜底；出生池只给亚当投放与亚当之子）---
	FPerson Newborn;
	bOutBorn = BearChild(Newborn);
	if (!bOutBorn)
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
	return Person != World.GetKingOf(City->Civilization);   // 王不挨饿（犹格文明里就是主角）
}

FPersonHandle PickStarveVictim(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FPersonHandle(); }
	const FEntityRegistry& Entities = World.GetEntities();
	FPersonHandle Chooser = Entities.FindPerson(XWGovernor::GetGovernor(World, *City)) ? XWGovernor::GetGovernor(World, *City) : World.GetKingOf(City->Civilization);
	if (!Entities.FindPerson(Chooser)) { Chooser = FPersonHandle(); }

	struct FStarveScore { bool bChooser = false; float Care = 0.0f; float Grudge = 0.0f; int32 Rank = 0; };
	auto Before = [](const FStarveScore& A, const FStarveScore& B)   // A 比 B 先挨饿
	{
		if (A.bChooser != B.bChooser) { return !A.bChooser; }
		if (A.Care != B.Care) { return A.Care < B.Care; }
		if (A.Grudge != B.Grudge) { return A.Grudge > B.Grudge; }
		return A.Rank < B.Rank;
	};
	FPersonHandle Victim;
	FStarveScore Best;
	for (FPersonHandle Citizen : City->Citizens)   // 数组序 —— 确定性
	{
		const FPerson* Person = Entities.FindPerson(Citizen);
		if (!Person || !CanStarve(World, CityHandle, Citizen)) { continue; }
		FStarveScore Score;
		Score.bChooser = Citizen == Chooser;
		if (Chooser.IsSet() && !Score.bChooser)
		{
			Score.Care = XWBonds::GetCare(World, Chooser, Citizen);
			Score.Grudge = XWBonds::GetGrudge(World, Chooser, Citizen);
		}
		Score.Rank = (int32)Person->Rank;
		if (!Victim.IsSet() || Before(Score, Best)) { Victim = Citizen; Best = Score; }
	}
	return Victim;
}
} // namespace XWCityGrowth
