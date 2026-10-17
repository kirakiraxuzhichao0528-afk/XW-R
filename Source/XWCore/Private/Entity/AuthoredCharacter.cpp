// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/AuthoredCharacter.h"

#include "Entity/NameTable.h"

FPerson FAuthoredCharacter::ToPerson(float AttributeBase, float MortalMovement) const
{
	FPerson Person;

	Person.Name = XWNames::Localize(Name);   // 存的是捏人那一刻的语言，生出来用当前语言
	Person.Gender = Gender;
	Person.Age = Age;
	Person.Height = Height;
	Person.Weight = Weight;
	Person.Personality = Personality;
	Person.ReasonCapacity = ReasonCapacity;

	// --- ⭐ 出生固定项 ---
	//
	//   ⚠️⚠️ 这几条必须与 `XWPersonTemplates::Roll` **完全一致** ——
	//      ⭐ 否则「捏出来的人」和「生出来的人」会是两种东西，
	//      ⚠️ 而那种不一致不会报错，只会表现为"捏的角色进游戏后怪怪的"。
	Person.Rank = ESequenceRank::Mortal;
	Person.State = EPersonState::InCity;
	// ⭐⭐⭐ **出生带神性**（2026-09-20 定 10 点，2026-09-26 改 1~99 随机）。
	//
	//   ⚠️⚠️ 这一个数解掉了一串东西：
	//     ① 🔗 旧 H-49「没人拿得到神性」不再让战斗空转 —— ⭐ 人人有兵
	//     ② 🔗 旧 H-52 可以做了 —— ⭐ 兵力终于能真的读神性，`CurrentHealth` 删掉
	//     ③ 「属性基础伤害」那块补丁可以删 —— ⭐ 回到闭式版原文
	//     ④ `XW.Core.DivinityWithinCapacity` 不再空转（它原来恒等于「0 人有神性」）
	//
	//   ⭐ 它不破守恒：**神性来自阿撒托斯，整个不守恒**（决策记录 CB-2 / CB-3）；
	//      ⚠️ 守恒的是理性，而这里一点理性都不动。
	//
	//   ⭐⭐ 用户原话：「神性就等同于率土的兵力」—— 凡人上限 100（神性阶梯的第一档）。
	//   ⚠️ 2026-09-26 改成 1~99 随机：这里没有随机流，**由取人的一方滚**
	//      （`FXWWorld::TakeFromBirthPool` 调 `XWPersonTemplates::RollMortalDivinity`）。
	//      这里先放中位数，工坊预览用。
	Person.BoundReason = 50.0f;
	Person.MaxMovement = MortalMovement;
	Person.MovementLeft = Person.MaxMovement;

	// --- ⭐ 四维：成长先铺，初始值由成长算 ---
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		Person.Attributes.Growth[Index] = AttributeGrowth[Index];
	}
	Person.Attributes.InitFromGrowth(AttributeBase);

	return Person;
}


FAuthoredCharacter FAuthoredCharacter::FromPerson(const FPerson& Person,
	const FAppearance& InAppearance, const FString& InName)
{
	FAuthoredCharacter Out;

	Out.Id = InName;
	Out.Name = InName;
	Out.Gender = Person.Gender;
	Out.Age = Person.Age;
	Out.Height = Person.Height;
	Out.Weight = Person.Weight;
	Out.ReasonCapacity = Person.ReasonCapacity;
	Out.Personality = Person.Personality;
	Out.Appearance = InAppearance;
	Out.SavedAt = FDateTime::Now();

	// ⚠️ 只收**成长**，不收初始值 —— ⭐ 初始值 = 基准 × 成长 是算出来的，
	//    存第二份就会有对不上的那一天。
	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		Out.AttributeGrowth[Index] = Person.Attributes.Growth[Index];
	}

	return Out;
}


bool FAuthoredCharacter::Validate(FString& OutWhy) const
{
	// ⚠️ 读回来的文件可能被手改过 —— ⭐ 坏数据要当场说清楚，
	//    别让一个 0 容量的角色静悄悄进到世界里。
	if (Name.IsEmpty())
	{
		OutWhy = TEXT("no name");
		return false;
	}

	if (ReasonCapacity < 0.0f)
	{
		OutWhy = FString::Printf(TEXT("%s has negative reason capacity (%.1f)"), *Name, ReasonCapacity);
		return false;
	}

	for (int32 Index = 0; Index < (int32)EAttribute::Num; ++Index)
	{
		if (AttributeGrowth[Index] <= 0.0f)
		{
			OutWhy = FString::Printf(
				TEXT("%s growth of %s is %.2f; must be positive or that attribute stays 0"),
				*Name, GetAttributeName((EAttribute)Index), AttributeGrowth[Index]);
			return false;
		}
	}

	if (Age <= 0)
	{
		OutWhy = FString::Printf(TEXT("%s age is %d"), *Name, Age);
		return false;
	}

	OutWhy.Reset();
	return true;
}
