// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WorldAppearance.h"
#include "World/XWWorld.h"
#include "Entity/AppearanceTypes.h"

const FAppearance& XWAppearance::GetOrRollAppearance(FXWWorld& World, FPersonHandle Person)
{
	if (const FAppearance* Found = World.Appearances.Find(Person))
	{
		return *Found;
	}

	// ⭐⭐ 用「世界种子 + 人的句柄」播种 —— ⚠️ **不要用主模拟流**：
	//    那会让"谁先被显示"改变后续所有随机数，⭐ 而外观是表现层触发的，
	//    ⚠️⚠️ 于是"看了一眼某个人"就会改变整局游戏的走向。
	const int32 Seed = HashCombine(
		GetTypeHash(World.GetWorldSeed()), GetTypeHash(Person));

	FRandomStream Stream(Seed);

	// ⚠️⚠️ 性别要**按这个人真实的性别**传 —— ⭐ 否则女性会长胡子。
	//    ⚠️ 查不到人时退回男性：⭐ 那是"这个句柄已经失效"的情况，
	//       此处不该因此崩，但外观本身也就无所谓了。
	const FPerson* Who = World.GetEntities().FindPerson(Person);
	const EGender Gender = Who ? Who->Gender : EGender::Male;

	return World.Appearances.Add(Person, XWAppearance::Roll(Stream, Gender));
}
