// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 兴趣的类别（重做落地 3c-2a；神和人共用一张清单，用户 2026-10-19 定） */
enum class EInterestCategory : uint8
{
	Luxury = 0,     // 奇珍种类
	Appeasement,    // 安抚物种类
	Activity,       // 活动（狩猎、读书、祈祷……）
	Matter,         // 事情与状态（远行、名声……）
	PrimalDesire,   // 原始欲望（色欲、杀戮、痛苦……；神的兴趣在这一类）
	Craft,          // 技艺（守卫、学问、祭祀……；人在建筑岗位上攒熟练，3d-2）

	Num
};

XWCORE_API const TCHAR* GetInterestCategoryId(EInterestCategory Category);

/** 兴趣清单 `Interests.csv` 的一行：关系网络里「兴趣」节点的目录（节点编号 = 行号，表只能往后加，`C0-10`） */
struct FInterestDef
{
	FName Id;
	EInterestCategory Category = EInterestCategory::Matter;
	/** 怎么从人身上读出「发生了多少」（原始欲望用；读法在 `World/Gaze` 里登记） */
	FName Reading;
	/** 显示名（文字表 `Interests.<Id>.Name`） */
	FString Name;
};

/** 兴趣清单（卡片 BASE.Network：兴趣节点的目录） */
namespace XWInterests
{
	XWCORE_API const TArray<FInterestDef>& GetAll();
	/** 按行号取；不在表里返回 nullptr */
	XWCORE_API const FInterestDef* Get(int32 Index);
	/** 按 Id 找行号；没有返回 INDEX_NONE */
	XWCORE_API int32 Find(FName Id);

	// ---- 技艺熟练（3d-2）：关系网络「人 → 技艺」这条关系上的计数「熟练」，跟着人走 ----

	/** 给这个人这门技艺加熟练（在岗一回合 +1）；Craft 不是技艺类返回 false */
	// 保留：3d-4（建筑岗位每回合记熟练）
	XWCORE_API bool AddProficiency(FXWWorld& World, FPersonHandle Person, FName Craft, int32 Delta = 1);
	/** 这个人这门技艺的熟练 */
	// 保留：3d-4
	XWCORE_API int32 GetProficiency(const FXWWorld& World, FPersonHandle Person, FName Craft);
	/** 熟练到 `Network.AdeptTurns` 算熟手 */
	// 保留：3d-4（岗位的特色功能看熟手）
	XWCORE_API bool IsAdept(const FXWWorld& World, FPersonHandle Person, FName Craft);
}
