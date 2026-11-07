// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"
#include "Core/XWArchive.h"

class FXWWorld;
struct FPerson;
struct FXWCommand;
enum class ECommandVerb : uint8;

/**
 * 王的精力与威望（第一版落地 L3a，卡 `DevDocs/2-Systems/COURT/王的精力与威望.md`）。
 *
 * - 精力（L3a-1）：只有主角有，分四类；每回合开头补满、不能存；用完能透支（每类最多 `Authority.OverdraftMax` 点），
 *   透支攒劳累、折寿，劳累到档疲惫、病、可能累死。王下的指令按 `EnergyCosts.csv` 花精力，经指令层的关卡扣
 * - 威望（L3a-2）：不另存，按关系网络里每个人对王的情感读（恩、威、恨）；名分记在关系网络 `Legitimacy`（王 → 他的国家）
 * - 传颂（L3a-3）：吟游诗台攒传颂点数（效果 `Acclaim`），王下「传颂」换名分或某人的声望（大家对他的尊敬）
 */

/** 王的状态（存档一段）：各国攒的传颂点数（精力、透支 2026-11-07 删，D1-4） */
struct FWorldAuthority
{
	/** 各国攒的传颂点数（L3a-3） */
	TMap<FCivilizationHandle, float> Acclaim;

	friend FArchive& operator<<(FArchive& Ar, FWorldAuthority& A)
	{
		XWArchive::SerializeSorted(Ar, A.Acclaim);   // 按键排好再写：存档确定
		return Ar;
	}
};

/** 参数（`Params.csv` 的 Authority 段） */
struct FAuthorityParams
{

	// --- 威望与名分（L3a-2）---
	/** 恩 = 尊敬、好感、感恩按这几个权重加起来，和爱慕取大 */
	float GraceRespect = 0.4f;
	float GraceAffection = 0.3f;
	float GraceGratitude = 0.3f;
	/** 威 = 畏惧 − 轻蔑 × 它 */
	float DreadContempt = 0.5f;
	/** 即位时的名分：开国、血亲继位、别人继位 */
	float LegitimacyFounding = 60.0f;
	float LegitimacyKin = 55.0f;
	float LegitimacyOther = 35.0f;
	/** 主线神谕办成、到期没办：每一档加减多少（第一版落地 L5b：按档位，一 ~ 四档 ±4 ~ ±16）；献上给本国的神（祭祀） */
	float LegitimacyOraclePerTier = 4.0f;
	/** 凶兆（神罚 = 神谕反噬）掉多少；欺瞒神谕败露掉多少（L5b） */
	float LegitimacyOmen = 3.0f;
	float LegitimacyDeceitExposed = 5.0f;
	/** 每年：名分离 50 每这么多点，本国人对王的尊敬（高于 50）或轻蔑（低于 50）+1 */
	float LegitimacyYearStep = 25.0f;

	// --- 传颂（L3a-3）---
	/** 传颂一次花几点 */
	float AcclaimCost = 50.0f;
	/** 传颂王：名分 + */
	float AcclaimLegitimacy = 5.0f;
	/** 传颂某人：本国每个人对他尊敬 + */
	float AcclaimRespect = 5.0f;
	/** AI 的王名分低于这个就自动传颂自己 */
	float AcclaimAILegitimacyBelow = 80.0f;

	// --- 意愿（第一版落地 L3d-4；听令、过审、派系同一套）---
	float WillDread = 0.5f;
	float WillLegitimacy = 0.3f;
	float WillLoyalty = 0.2f;
	float WillLoyaltyBase = 30.0f;
	float WillFaith = 0.2f;
	float WillFaithBase = 50.0f;
	/** 王握他的把柄 + ；王每欠他一次人情 − */
	float WillLeverage = 20.0f;
	float WillFavorOwed = 5.0f;
	/** 欠饷：每欠一回合意愿 −、最多 −（第一版落地 L4-5） */
	float WillArrears = 2.0f;
	float WillArrearsMax = 10.0f;
	/** 以情为质（第一版落地 L6）：王扣着他最在乎的人，意愿 + */
	float WillHostage = 30.0f;
	/** 教会（第一版落地 L8c6-9）：所在教派首领对王的（恩 − 恨）乘这个进意愿 */
	float WillChurch = 0.2f;
};

/** 一个人心里的王：恩、威、恨（0~100） */
struct FKingRegard
{
	float Grace = 0.0f;
	float Dread = 0.0f;
	float Hate = 0.0f;
};

/** 意愿拆成几项（L3d-4；听令的理由取最拖后腿的那一项） */
struct FWillParts
{
	float Grace = 0.0f, Dread = 0.0f, Hate = 0.0f, Legitimacy = 0.0f, Loyalty = 0.0f, Faith = 0.0f, Leverage = 0.0f, Favor = 0.0f, Arrears = 0.0f, Hostage = 0.0f;
	/** 教会（第一版落地 L8c6-9）：他所在教派的首领对王的看法（恩 − 恨）× WillChurch；信首领胜过信王时 × 2 */
	float Church = 0.0f;
	float Sum() const { return Grace + Dread - Hate + Legitimacy + Loyalty + Faith + Leverage - Favor - Arrears + Hostage + Church; }
};

namespace XWAuthority
{
	// --- 精力（L3a-1）---
	/** 回合结束：名分补初值；传颂点数入账、AI 传颂（精力、劳累 2026-11-07 删，D1-4） */
	XWCORE_API void TickTurn(FXWWorld& World);

	// --- 威望与名分（L3a-2）---
	/** Who 心里的王 King：恩、威、恨 */
	XWCORE_API FKingRegard GetRegard(const FXWWorld& World, FPersonHandle Who, FPersonHandle King);
	/** 本国所有人（王自己除外）心里的王的平均（界面的总读数） */
	XWCORE_API FKingRegard GetAverageRegard(const FXWWorld& World, FCivilizationHandle Civ);
	/** 这国现在的王（律令前是领头人）的名分 0~100；还没记过按开国算 */
	XWCORE_API float GetLegitimacy(const FXWWorld& World, FCivilizationHandle Civ);
	/** 给这国的王的名分加减（凶兆、强行颁布、谋划成事等以后从这里写）；没有王不写 */
	XWCORE_API void AddLegitimacy(FXWWorld& World, FCivilizationHandle Civ, float Amount, FName Reason);
	/**
	 * 意愿（第一版落地 L3d-4，用户定问题 4 乙）：Who 肯不肯替 Civ 的王办事 =
	 * 恩 + 0.5 威 − 恨 + 0.3 ×（名分 − 50）+ 0.2 ×（对王忠诚 − 30）+ 0.2 ×（对本国主神信仰 − 50）+ 王握他把柄 20 − 王欠他人情 5 / 次。
	 * 听令（再乘顺从、减危险度）、过审（再减利害）、派系（意愿太低算不满）都读它；他就是王返回 0
	 */
	XWCORE_API FWillParts GetWillParts(const FXWWorld& World, FPersonHandle Who, FCivilizationHandle Civ);
	XWCORE_API float GetWill(const FXWWorld& World, FPersonHandle Who, FCivilizationHandle Civ);
	/** 每年：按名分给本国人写对王的尊敬或轻蔑（`XWWorld` 年结算里、立场算忠诚之前） */
	XWCORE_API void TickYear(FXWWorld& World);

	// --- 传颂（L3a-3）---
	XWCORE_API float GetAcclaim(const FXWWorld& World, FCivilizationHandle Civ);
	/** 这座城每回合攒几点（效果 `Acclaim`：吟游诗台） */
	XWCORE_API float GetCityAcclaim(const FXWWorld& World, FCityHandle City);
	/** 王传颂一个人（自己或本国的人）：查点数够不够、人对不对 */
	XWCORE_API bool CanAcclaim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Target, FString* OutWhy = nullptr);
	XWCORE_API bool Acclaim(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Target);
}
