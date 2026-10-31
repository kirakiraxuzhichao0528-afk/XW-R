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

/** 精力的四类（数据表、存档里写英文 Id；显示名在文字表 Enum.EEnergyKind.*） */
enum class EEnergyKind : uint8
{
	Admin = 0,   // 内政
	Diplomacy,   // 外交
	Military,    // 军事
	Divine,      // 神事
	Num
};
XWCORE_API const TCHAR* GetEnergyKindId(EEnergyKind Kind);
XWCORE_API const TCHAR* GetEnergyKindName(EEnergyKind Kind);

/** 王的状态（存档一段）：主角这回合每类花了多少、透支开关；别国的王这回合花了多少（L8c5）；各国攒的传颂点数 */
struct FWorldAuthority
{
	/** 这回合每类已经花了几点（剩下 = 上限 − 它，可以到负的透支上限）；回合结束清零 */
	int32 Spent[(int32)EEnergyKind::Num] = {};
	/** 这回合透支过（没透支的回合劳累才退） */
	bool bOverdrewThisTurn = false;
	/** 允许透支（顶栏的开关，玩家的选择；默认关） */
	bool bAllowOverdraft = false;
	/** 各国攒的传颂点数（L3a-3） */
	TMap<FCivilizationHandle, float> Acclaim;
	/** 别国的王这回合每类已经花了几点（第一版落地 L8c5：别国的王照主角的算法有精力，不透支）；回合结束清空 */
	TMap<FPersonHandle, TArray<int32>> KingSpent;

	friend FArchive& operator<<(FArchive& Ar, FWorldAuthority& A)
	{
		for (int32& S : A.Spent) { Ar << S; }
		Ar << A.bOverdrewThisTurn;
		Ar << A.bAllowOverdraft;
		XWArchive::SerializeSorted(Ar, A.Acclaim);   // 按键排好再写：存档确定
		XWArchive::SerializeSorted(Ar, A.KingSpent);
		return Ar;
	}
};

/** 参数（`Params.csv` 的 Authority 段） */
struct FAuthorityParams
{
	// --- 精力（L3a-1）---
	/** 四维每这么多点给那一类 +1 */
	float AttributeStep = 25.0f;
	/** 四维、神性给的加成最多几点 */
	int32 AttributeBonusMax = 2;
	/** 神事看持有的神性：到上限的这个比例 +1，满了 +2 */
	float DivinityHalf = 0.5f;
	/** 主导功能所在那一类 +几 */
	int32 DominantBonus = 1;
	/** 每类最多透支几点 */
	int32 OverdraftMax = 2;
	/** 每透支 1 点劳累 + */
	float StrainPerOverdraft = 10.0f;
	/** 每透支 1 点折寿几年 */
	float LifePerOverdraft = 0.25f;
	/** 没透支的回合劳累 − */
	float StrainRecover = 5.0f;
	/** 劳累三档的线：疲惫（每类上限 −1）、病（每回合折寿）、累死档（每回合有几率累死） */
	float TiredStrain = 30.0f;
	float SickStrain = 60.0f;
	float DeadlyStrain = 90.0f;
	/** 病档每回合折寿几年 */
	float SickLifePerTurn = 0.25f;
	/** 累死档每回合累死的几率 */
	float OverworkDeathChance = 0.1f;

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
	/** 主角这一类这回合的上限：序列底数 + 四维（神事看神性）+ 主导功能 − 疲惫；没有主角返回 0 */
	XWCORE_API int32 GetMax(const FXWWorld& World, EEnergyKind Kind);
	/** 这回合还剩几点（透支了是负数） */
	XWCORE_API int32 GetLeft(const FXWWorld& World, EEnergyKind Kind);
	/** 同上，任何一位王（第一版落地 L8c5：别国的王照主角的算法；主角就是 `GetMax` / `GetLeft`） */
	XWCORE_API int32 GetMaxOf(const FXWWorld& World, FPersonHandle King, EEnergyKind Kind);
	XWCORE_API int32 GetLeftOf(const FXWWorld& World, FPersonHandle King, EEnergyKind Kind);

	/** 长跑诊断（L9c 派遣树 P5，精力模型用）：一国的王上一次取数以来四类精力各用了几点、几回合用满、过了几回合；取一次清零 */
	struct FEnergyDiag
	{
		int32 Spent[(int32)EEnergyKind::Num] = {};
		int32 Full[(int32)EEnergyKind::Num] = {};
		int32 Turns = 0;
	};
	XWCORE_API FEnergyDiag TakeEnergyDiag(FCivilizationHandle Civ);
	/** 这条指令谁的精力来付：主角（来源玩家或场景）、别国的王（来源规则兜底或大模型、下令的就是本国的王）；不付返回空 */
	XWCORE_API FPersonHandle GetPayer(const FXWWorld& World, const FXWCommand& Command);
	/** 这条指令花哪一类、几点（`EnergyCosts.csv`）；不花返回 false */
	XWCORE_API bool GetCost(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind, int32& OutAmount);
	/** 别的系统登记「这条指令花哪一类」（朱批按奏章的事由，第一版落地 L3c）：返回 true 就用 OutKind；精力不回头调它们 */
	using FEnergyKindLookup = bool (*)(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind);
	XWCORE_API void AddEnergyKindLookup(FEnergyKindLookup Lookup);
	/** 别的系统登记「这条指令花哪一类、几点」（不在 `EnergyCosts.csv` 里的：犹格·索托斯的能力按能力表花，第一版落地 L5f）；返回 true 就用它 */
	using FEnergyCostLookup = bool (*)(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind, int32& OutAmount);
	XWCORE_API void AddEnergyCostLookup(FEnergyCostLookup Lookup);
	/** 劳累的档：0 没事 · 1 疲惫 · 2 病 · 3 累死档 */
	XWCORE_API int32 GetStrainTier(const FPerson& Person);
	/** 顶栏的「允许透支」 */
	XWCORE_API void SetAllowOverdraft(FXWWorld& World, bool bAllow);
	/** 回合结束：退劳累、病档折寿、累死判定、精力补满；名分补初值；传颂点数入账、AI 传颂 */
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

/** 在 .cpp 里用：`static FXWEnergyKindRegistrar GReg(&Lookup);` */
struct XWCORE_API FXWEnergyKindRegistrar
{
	explicit FXWEnergyKindRegistrar(XWAuthority::FEnergyKindLookup Lookup) { XWAuthority::AddEnergyKindLookup(Lookup); }
};

/** 在 .cpp 里用：`static FXWEnergyCostRegistrar GReg(&Lookup);` */
struct XWCORE_API FXWEnergyCostRegistrar
{
	explicit FXWEnergyCostRegistrar(XWAuthority::FEnergyCostLookup Lookup) { XWAuthority::AddEnergyCostLookup(Lookup); }
};
