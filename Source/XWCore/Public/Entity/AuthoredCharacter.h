// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/AttributeTypes.h"
#include "Entity/PersonalityTypes.h"

struct FPerson;

/**
 * ============================================================================
 * 捏好的角色（WS.3，2026-09-19）
 * ============================================================================
 *
 * 【⭐⭐ 它存的是**出生参数**，不是一个 `FPerson`】
 *
 *   ⚠️⚠️ 拿 `FPerson` 直接存下来是很自然但**错的**做法：
 *      ⭐ 那个结构体上混着三类东西 —— 出生天赋、**运行时状态**、履历。
 *      ⚠️ 存下来的话，文件里会躺着「当前血量 0」「本回合剩余移动力 0」
 *         「失控标记 false」这种**对一个还没出生的人毫无意义**的字段；
 *      ⚠️⚠️ 而且 `FPerson` 每加一个运行时字段，存档格式就跟着脏一次。
 *
 *   ⭐ 所以这里只收**捏人界面真的能改的那些**，与人物模板的口径一致。
 *
 * 【⭐ 它必须是 `XWCore` 读得懂的】（用户 2026-09-19 定）
 *   ⚠️ 捏好的角色将来要**进游戏世界**（被 AI 文明生出来），
 *      ⭐ 而生人是在 `XWCore` 里发生的 —— 定义放这儿，读写在 `XW` 侧。
 *   ⏳ 接进世界那一步**本轮没做**（用户定：这轮只做到能捏、能存、能读回来看）。
 *
 * 【⚠️ 外观为什么在这里而不在 `FPerson` 上】
 *   ⭐ 模拟层一次都不读外观，所以它在世界里是一张**旁表**（`FXWWorld::Appearances`）。
 *   ⚠️ 但一个"捏好的角色"**必须连脸一起存** —— 不然读回来是个没脸的人。
 * ============================================================================
 */
struct XWCORE_API FAuthoredCharacter
{
	/** ⭐ 存档里的键。⚠️ 同名会覆盖 —— 捏了三版不该留下三条 */
	FString Id;

	FString Name;

	// --- 身体 ---
	EGender Gender = EGender::Male;
	int32 Age = 16;
	float Height = 0.0f;
	float Weight = 0.0f;

	// --- 天赋 ---
	/** ⭐ 理性容量 = 容纳神性的盒子（2026-09-19 语义反转后的含义） */
	float ReasonCapacity = 0.0f;

	/** ⭐ 四维**成长** —— ⚠️ 初始值由它算出来，不单独存（存了就会有第二份真相） */
	float AttributeGrowth[(int32)EAttribute::Num] = {};

	FPersonality Personality;

	// --- 外观 ---
	FAppearance Appearance;

	/** 存下来的时间，列表按它排序 */
	FDateTime SavedAt;

	/**
	 * ⭐⭐ 存档算子 —— ⚠️ **出生池要进存档**（2026-09-20）。
	 *
	 * ⚠️⚠️ 不存的话：读档之后池子是空的，
	 *    ⭐ 亚当剩下没生完的那些人**直接消失**，后面全变成随机滚的 ——
	 *    ⭐⭐ 而这件事**不会报错**，只表现为"我捏的角色怎么没出现"。
	 *
	 * ⚠️ 与 JSON 那条路各存各的：⭐ JSON 是**工坊的作品库**（玩家的资产），
	 *    这里是**这一局还没生出来的那部分**（局内状态）。两者不是一回事。
	 */
	friend FArchive& operator<<(FArchive& Ar, FAuthoredCharacter& C)
	{
		Ar << C.Id;
		Ar << C.Name;
		Ar << C.Gender;
		Ar << C.Age;
		Ar << C.Height;
		Ar << C.Weight;
		Ar << C.ReasonCapacity;
		for (float& G : C.AttributeGrowth) { Ar << G; }
		Ar << C.Personality;
		Ar << C.Appearance;
		Ar << C.SavedAt;
		return Ar;
	}

	/**
	 * ⭐⭐ 造一个人出来。
	 *
	 * ⚠️ 出生固定项在这里补齐（凡人、神性 0、履历空）——
	 *    ⭐ 与 `XWPersonTemplates::Roll` 是**同一套约定**，
	 *    ⚠️ 两边对不上的话，"捏出来的人"和"生出来的人"会是两种东西。
	 *
	 * @param AttributeBase 四维基准值（初始值 = 基准 × 成长）
	 * @param MortalMovement 凡人移动力
	 */
	FPerson ToPerson(float AttributeBase, float MortalMovement) const;

	/** ⭐ 从捏人界面的现场状态收一份 */
	static FAuthoredCharacter FromPerson(const FPerson& Person,
		const FAppearance& InAppearance, const FString& InName);

	/** ⭐ 自检 —— ⚠️ 读回来的文件可能是手改过的 */
	bool Validate(FString& OutWhy) const;
};
