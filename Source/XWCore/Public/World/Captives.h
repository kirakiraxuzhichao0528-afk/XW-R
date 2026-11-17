// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 俘获、下狱与城破处置（第一版落地 L7b；卡片 LAND.Combat「补战斗」、LAND.CityDefense；方案 `Plans/方案草稿/L7b-战斗补充.md`，用户定 4 甲 · 5 甲 · 6 甲）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 俘获 | 同一格倒下的敌人、身边（≤ 1 格）投降的敌人、身边本国的逃犯：多一个选择「俘获」（指令 `CaptureFallen`）；押进俘获方离那一格最近的本国城 |
 * | 囚 | 关系网络身份「囚」`Captive`（人 → 城）：人撤下地图、不进城的市民名单 —— 不算人口、不占住房、不耕地、不派工作、不吃粮（用户定 4 甲）、不配对；神性回到至少 1、站着；国籍不变 |
 * | 处置（敕令） | 释放（放回原国最近的城，他对王感恩 +）· 赎回（对方是规则兜底的国：按估价当场答，钱从原国国库给关押国国库）· 招降（对本国认同 ≥ 线或对原国王忠诚 < 线时入本国籍）· 处死 · 献上（神谕的献上认关在圣堂区城里的囚） |
 * | 下狱 | 敕令：本国的人关进首都；在乎他的人怨恨王 +；放出来（释放）他对王怨恨 + |
 * | 关多久 | 没处置就一直关着；每年原国对关押国关系值 −（「扣着我的人」） |
 * | 逃犯 | 被献上的本国人不心甘情愿、又在地图上或城里：一定几率逃（`Fugitive` 人 → 原国），往国境外走；出了国境就成了无归属的人；本国的人追上（身边）可以俘获，押回来照样能献 |
 * | 城破 | 攻下城那一刻倒下的守军（凡人以外、或民兵首领）不跟着城换主，成了攻方的囚；攻方当回合可以再下「劫掠」或「屠城」（焚城照旧）；规则兜底按王的性格与嗜杀的神挑 |
 * | 劫掠 | 城里每人个人持有的一半归攻方国库；城里的人愤怒 +；原主对攻方关系值 −；城的改良各几成被破坏（城库在占城那一刻已照 70 / 30 分了） |
 * | 屠城 | 囚里这座城的守军处决；城里凡人里三成死（凶手是攻下城的人）；剩下的人恐惧 +、对攻方认同 −；原主关系值 −、认识攻方的国 −；爱杀戮、恐惧的神对攻方的王注视度 +（用户定 5 甲） |
 * ============================================================================
 */

/** 俘获与城破的数值（`Params.csv` 的 Captives 段，数都是占位） */
struct FCaptiveParams
{
	/** 释放：他对王感恩 + */
	float ReleaseGratitude = 10.0f;
	/** 招降：对本国认同 ≥ 这个，或对原国的王忠诚 < 这个 */
	float RecruitIdentity = 30.0f;
	float RecruitLoyalty = 20.0f;
	/** 赎回的估价：底数 + 序列 × 每阶（金币）；规则兜底的原国国库够、关系值 ≥ 线才肯出 */
	float RansomBase = 20.0f;
	float RansomPerRank = 40.0f;
	float RansomOpinionLine = -60.0f;
	/** 下狱：在乎他的人（好感 ≥ 线）怨恨王 +；放出来他对王怨恨 + */
	float ImprisonResentment = 20.0f;
	float ImprisonReleaseResentment = 10.0f;
	float CherishedLine = 40.0f;
	/** 每年原国对关押国关系值（每关一个人） */
	float HeldOpinionPerYear = -5.0f;
	/** 被献的人不心甘情愿时逃的几率（百分数） */
	float FleeChance = 50.0f;
	/** 劫掠：城里每人个人持有拿走多少；城里的人愤怒 +；原主关系值；每处改良被破坏的几率 */
	float PillagePersonalShare = 0.5f;
	float PillageAnger = 30.0f;
	float PillageOpinion = -20.0f;
	float PillageImprovementChance = 0.3f;
	/** 屠城：凡人死几成；剩下的人恐惧 +、对攻方认同 +（负数）；原主、认识攻方的国关系值（注视 L9c 起读这些关系变化，不再单加） */
	float MassacreShare = 0.3f;
	float MassacreTerror = 50.0f;
	float MassacreIdentity = -30.0f;
	float MassacreOpinion = -40.0f;
	float MassacreWitnessOpinion = -10.0f;
	/** 规则兜底挑屠城：王「记仇」性格系数 ≥ 这个且主神爱杀戮或恐惧；挑劫掠：王「贪」≥ 这个 */
	float AIMassacreGrudge = 1.1f;
	float AIPillageGreed = 1.1f;
};

/** 城破处置记录（进存档）：哪座城在哪一回合处置过（同一回合只处置一次）、这一回合攻下的城第一个进城的人 */
struct FWorldCaptives
{
	TMap<FCityHandle, int32> Disposed;
	TMap<FCityHandle, FPersonHandle> Entrants;

	friend FArchive& operator<<(FArchive& Ar, FWorldCaptives& C)
	{
		XWArchive::SerializeSorted(Ar, C.Disposed);
		XWArchive::SerializeSorted(Ar, C.Entrants);
		return Ar;
	}
};

/** 俘获的检查结果 */
enum class ECaptureResult : uint8
{
	Ok = 0,
	NoPerson,
	NotStanding,     // 俘获的人站不住
	NotCapturable,   // 对方没倒下、没投降、也不是本国的逃犯
	TooFar,          // 倒下的要同一格，投降的、逃犯要身边
	NotHostile,      // 不是敌人（逃犯除外）
	NoCity,          // 本国没有城可关
	NoAttacks,       // 这回合出过手了
	Num
};
XWCORE_API const TCHAR* GetCaptureResultId(ECaptureResult R);
XWCORE_API const TCHAR* GetCaptureResultName(ECaptureResult R);

namespace XWCaptives
{
	/** 规则兜底挑劫掠、屠城时读这一国的进攻倾向（L8c8-3，规则兜底登记；没登记时为 1） */
	using FAggressionReader = float (*)(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API void SetAggressionReader(FAggressionReader Reader);

	/** 他是囚：关在哪座城（不是返回空） */
	XWCORE_API FCityHandle GetPrison(const FXWWorld& World, FPersonHandle Person);
	XWCORE_API bool IsCaptive(const FXWWorld& World, FPersonHandle Person);
	/** 关着他的国（城的主人；不是囚返回空） */
	XWCORE_API FCivilizationHandle GetCaptor(const FXWWorld& World, FPersonHandle Person);
	/** 关在这座城里的囚（句柄序） */
	XWCORE_API void GetCaptivesIn(const FXWWorld& World, FCityHandle City, TArray<FPersonHandle>& Out);
	/** 他被关进来的那一笔（关系网络「囚」最近一次写上的来源）：哪回合、谁擒的、缘由；不是囚返回 false（C3 第 13 步城市面板） */
	XWCORE_API bool GetCaptureRecord(const FXWWorld& World, FPersonHandle Person, int32& OutTurn, FPersonHandle& OutBy, FName& OutReason);
	/** 他是本国的逃犯 */
	XWCORE_API bool IsFugitive(const FXWWorld& World, FPersonHandle Person);

	/** 俘获（指令 `CaptureFallen`）的检查与执行；成了 OutCity = 关进哪座城 */
	XWCORE_API ECaptureResult CanCapture(const FXWWorld& World, FPersonHandle Captor, FPersonHandle Target);
	XWCORE_API ECaptureResult Capture(FXWWorld& World, FPersonHandle Captor, FPersonHandle Target, FCityHandle* OutCity = nullptr);
	/** 直接关进某座城（城破的守军、下狱）：撤下地图或离开城、记「囚」 */
	XWCORE_API void Imprison(FXWWorld& World, FPersonHandle Person, FCityHandle Prison, FName Reason, FPersonHandle By = FPersonHandle());
	/** 放出来：去掉「囚」，进 City（空 = 他本国离关他的城最近的城；没城就站到关他的城旁边） */
	XWCORE_API void Free(FXWWorld& World, FPersonHandle Person, FName Reason, FCityHandle City = FCityHandle());

	/** 被献的人逃（神谕的献上叫）：几率按 `FleeChance`；逃了返回 true */
	XWCORE_API bool TryFlee(FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ);

	/** 赎回的估价（金币） */
	XWCORE_API float GetRansom(const FXWWorld& World, FPersonHandle Person);

	/** 敕令：释放、赎回、招降、处死囚、下狱、劫掠、屠城 */
	XWCORE_API bool Handles(FName EdictId);
	XWCORE_API FCommandResult Check(const FXWWorld& World, FName EdictId, const FXWCommand& C, FCivilizationHandle Civ);
	XWCORE_API int32 Execute(FXWWorld& World, FName EdictId, const FXWCommand& C, FCivilizationHandle Civ);

	/** 劫掠、屠城（敕令与规则兜底共用）：这座城这回合刚被 Civ 攻下、还没处置过 */
	XWCORE_API bool CanSack(const FXWWorld& World, FCityHandle City, FCivilizationHandle Civ);
	XWCORE_API void Pillage(FXWWorld& World, FCityHandle City, FPersonHandle By);
	XWCORE_API void Massacre(FXWWorld& World, FCityHandle City, FPersonHandle By);

	/** 每年：扣着别国的人，原国关系值 −；规则兜底的国招降能招的囚 */
	XWCORE_API void TickYear(FXWWorld& World);
	/** 每回合：逃犯接着往国境外走，出了国境就脱籍 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
