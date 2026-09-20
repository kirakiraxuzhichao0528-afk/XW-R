// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinitySuppression.h"

#include "World/Items.h"
#include "World/XWWorld.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/DivinityLeak.h"

namespace XWSuppression
{

void ResolveAppeasement(const FXWWorld& World,
	TMap<FPersonHandle, FAppeasementEffect>& OutEffects, FSuppressionReport& OutReport)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCityRegistry& Cities = World.GetCities();
	OutEffects.Reset();
	OutReport = FSuppressionReport();

	// --- ① 随身携带的先算：它跟着人走，不受位置影响 ---------------------
	struct FCandidate
	{
		FPersonHandle Person;
		float HeldDivinity = 0.0f;
	};

	// ⚠️ 用 TMap 归堆，但**不遍历 TMap** —— 哈希序会让模拟不可复现。
	//    下面按 Cities.GetAllCities() 的注册表顺序取。
	TMap<FCityHandle, TArray<FCandidate>> ByCity;

	Entities.ForEachPerson(
		[&](FPersonHandle Handle, const FPerson& Person)
		{
			if (!Person.bRogue)
			{
				return;
			}

			OutReport.RogueCount += 1;

			// ⭐ 随身携带的安抚物无条件生效 ——
			//    "带上它再离开城区"就是靠这一条成立的。
			//
			// ⚠️ M7.6 起走道具系统 —— ⭐ 效果按**项**求和，
			//    而不是读物品结构上的具名字段。
			{
				const float Absorb = XWItems::SumEffectOn(
					World, Handle, EItemEffect::DivinityAbsorption);
				const float Recovery = XWItems::SumEffectOn(
					World, Handle, EItemEffect::ReasonRecovery);
				const float Capacity = XWItems::SumEffectOn(
					World, Handle, EItemEffect::ReasonCapacity);

				if (Absorb > 0.0f || Recovery > 0.0f || Capacity > 0.0f)
				{
					OutEffects.FindOrAdd(Handle).Add(Absorb, Recovery, Capacity);
				}
			}

			// 城市库存只服务于领土内的人
			const int32 TileIndex =
				XWDivinityLeak::GetPersonEffectiveTile(Handle, Entities, Cities);
			if (TileIndex == INDEX_NONE)
			{
				return;
			}

			const FCityHandle Owner = Cities.GetTileOwner(TileIndex);
			if (!Owner.IsSet())
			{
				return;   // 在荒野 —— 只能靠自己带的
			}

			ByCity.FindOrAdd(Owner).Add({ Handle, Person.GetHeldDivinity() });
		});

	// --- ② 城市库存按优先级发放 ----------------------------------------
	TArray<FCityHandle> AllCities;
	Cities.GetAllCities(AllCities);

	for (FCityHandle CityHandle : AllCities)
	{
		TArray<FCandidate>* Candidates = ByCity.Find(CityHandle);
		if (!Candidates || Candidates->Num() == 0)
		{
			continue;
		}

		const FCity* City = Cities.Find(CityHandle);
		if (!City)
		{
			continue;
		}

		// 体内神性多的排前面 —— 先救最危险的。
		// 同量按句柄槽位打破平局，保证可复现。
		Candidates->Sort([](const FCandidate& A, const FCandidate& B)
		{
			if (A.HeldDivinity != B.HeldDivinity)
			{
				return A.HeldDivinity > B.HeldDivinity;
			}
			return A.Person.Index < B.Person.Index;
		});

		// ⭐ 城市国库里的安抚物 —— ⚠️ 按注册表槽位序，确定
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, CityHandle, Stock);

		int32 NextItem = 0;
		for (const FCandidate& Candidate : *Candidates)
		{
			if (!Stock.IsValidIndex(NextItem))
			{
				// 库存发完了，剩下的人只能靠自己（或自己带的）
				OutReport.UnappeasedInTerritory += 1;
				continue;
			}

			const FItemHandle Item = Stock[NextItem];
			OutEffects.FindOrAdd(Candidate.Person).Add(
				XWItems::GetEffect(World, Item, EItemEffect::DivinityAbsorption),
				XWItems::GetEffect(World, Item, EItemEffect::ReasonRecovery),
				XWItems::GetEffect(World, Item, EItemEffect::ReasonCapacity));
			++NextItem;
		}
	}

	// 统计真正享受到效果的人数
	for (const TPair<FPersonHandle, FAppeasementEffect>& Pair : OutEffects)
	{
		if (Pair.Value.IsAnything())
		{
			OutReport.AppeasedCount += 1;
		}
	}
}

} // namespace XWSuppression
