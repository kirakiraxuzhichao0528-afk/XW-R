// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

/**
 * ============================================================================
 * 姓名表：各神话里的人类名字
 * ============================================================================
 *
 * 不用音节拼接生成器：拼出来的名字**全都像同一个地方来的**。
 *
 * 【为什么是「神话里的人类」而不是神】
 *   这个世界里神是一等实体、另有名字（`FGod::Name`）。
 *   人名取自各神话中的**凡人英雄与凡人**，
 *      混进神名会让「这个市民叫宙斯」这种事发生。
 *
 * 【会重名】
 *   一局里的人可能有几百个，而池子是有限的 —— **重名一定会发生**。
 *   池子里不处理；显示时由 `XWFamily::GetDisplayName` 加括号区分。
 * ============================================================================
 */

namespace XWNames
{
	/**
	 * 名字池（`Content/XW/Data/Names.csv`）。按神话出处分组排列（表里的 Group 栏），
	 *    但**不带出处字段** —— 初始角色都是没身份的，
	 *       出处一旦存下来就会变成一种身份。
	 */
	XWCORE_API const TArray<FString>& GetAll();

	/** 抽一个名字。走传入的流 —— 同种子必出同一串 */
	XWCORE_API FString Roll(FRandomStream& Stream);

	/** 新城名池（`Content/XW/Data/CityNames.csv`，表序，当前语言）：建城时取第一个没被占的 */
	XWCORE_API const TArray<FString>& GetCityNames();

	/**
	 * 存下来的名字换成当前语言：是名字表（或亚当、夏娃）在任一语言里的写法，就给当前语言的写法；
	 * 玩家自己起的名字照原样。出生池的名字是捏人那一刻的语言，开局投放和工坊显示时用
	 */
	XWCORE_API FString Localize(const FString& Name);
}
