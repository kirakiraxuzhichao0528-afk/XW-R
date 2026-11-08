// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 入门（2.0 落地 B3-5 ~ B3-7，世界构造第七节「入门」；卡片 SOCIETY 人）：人一出来就落进几张网——
 *   师门  满 12 岁开始工作的那一年，在同城、做同一种工作（同一栋楼的岗位、同耕地、同一种外派差事）的成年人里拜一位师父，
 *         写关系网络「师父」`Mentor`（人 → 人，排他）；挑那一行熟练最高的，一样看他对那人的好感，再一样按登记序；找不到就不入门、以后也不补。
 *   同乡  出生的城相同（`FPerson::BirthCity`），现算不存。
 *   同期  同一年第一次当官，现算；官职在 B7，这里只留读口。
 * 只读别的系统的状态（岗位、耕地、差事、熟练），写的只有关系网络里的「师父」与拜师那一下的好感。
 */
namespace XWEntry
{
	/** 这个人的师父（没有返回空） */
	XWCORE_API FPersonHandle GetMentor(const FXWWorld& World, FPersonHandle Person);

	/** 同乡：出生的城相同（都有出生的城才算；B3-6） */
	XWCORE_API bool AreTownsfolk(const FXWWorld& World, FPersonHandle A, FPersonHandle B);   // 保留：B7 朋党读它

	/** 同期：同一年第一次当官（B3-7 只留读口；官职在 B7，接上以前一律 false） */
	XWCORE_API bool AreCohort(const FXWWorld& World, FPersonHandle A, FPersonHandle B);   // 保留：B7 官职接上

	/** 年头调（在长岁之前：去年满 12 岁、今年刚开始工作的人这一年拜师） */
	XWCORE_API void TickYear(FXWWorld& World);
}
