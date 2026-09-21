// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Governor.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/XWWorld.h"

namespace XWGovernor
{

FPersonHandle PickSuccessor(FCityHandle CityHandle, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FPersonHandle(); }

	// ⏳⏳ **这里将来要按政体分叉**（用户定：继承规则由政体决定）。
	//    ⭐ 现在走的是最初那个政体「**无冠**」的规则：
	//       **城里序列最高者接任，同级取先入城的**。
	//    ⚠️ 「无冠」本身还没落代码（那是步骤 4），⭐ 所以这里先硬编码它的规则 ——
	//       ⚠️⚠️ 等政体上线，这一段要改成查政体，别忘了。
	FPersonHandle Best;
	ESequenceRank BestRank = ESequenceRank::Num;

	// ⚠️ 按 `Citizens` 数组序遍历 —— ⭐ 这既是确定性，也正好是
	//    「同级取**先入城的**」那条规则本身（先入城的排在前面）。
	for (FPersonHandle Citizen : City->Citizens)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Citizen);
		if (!Person) { continue; }

		// ⏳ 现在**不排除**任何人（失控者、罢工的都算）——
		//    ⚠️ 用户 2026-09-21 明确说「不需要门槛」。
		//    ⭐ 将来若要排除，是政体规则的一部分，不是这里的硬规定。
		if (Best.IsSet() && Person->Rank <= BestRank)
		{
			continue;   // ⭐ 同级不换人 —— 先遇到的胜出
		}

		Best = Citizen;
		BestRank = Person->Rank;
	}

	return Best;
}

int32 TickSuccession(FXWWorld& World)
{
	int32 Filled = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// ⚠️ 按注册表槽位顺序 —— ⭐ 确定性，不按哈希
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* Reader = World.GetCities().Find(CityHandle);
		if (!Reader) { continue; }

		// ⭐ 已经有城主就不动。⚠️ 注意这里要判**句柄还有效**：
		//    ⭐⭐ 空缺是在 `RemoveCitizen` 里清掉的，所以正常不会有悬空句柄，
		//    ⚠️ 但多一道判断，是因为"城主还在不在"这件事错了不会报错。
		if (Reader->Governor.IsSet()
			&& World.GetEntities().FindPerson(Reader->Governor) != nullptr)
		{
			continue;
		}

		const FPersonHandle Successor = PickSuccessor(CityHandle, World);
		if (!Successor.IsSet()) { continue; }   // ⭐ 城里没人，继续空缺

		if (FCity* City = World.GetCities().Find(CityHandle))
		{
			City->Governor = Successor;
			++Filled;
		}
	}

	return Filled;
}

} // namespace XWGovernor
