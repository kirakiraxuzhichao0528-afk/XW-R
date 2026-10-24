// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/AIRules.h"
#include "World/Modifiers.h"

class FXWWorld;

/**
 * ============================================================================
 * 国策（第一版落地 L3d-2，2026-10-25 用户定；系统卡 LAND.Government 政体「国策」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 表 | `Policies.csv`：原方略、王的方针、方略的倾向并成一张；圣训留在 `RegimeMethods.csv` |
 * | 槽 | 一国同时能立几条看政体（`XWRegime::GetPolicySlots`：政体表 + 王庭楼）；在推的那一条也占槽 |
 * | 解锁 | 政体专属的跟着政体（换政体作废、空出槽）；通用的挂星（`EUnlockType::Policy`），时代不卡 |
 * | 互斥 | 同组只能立一条 |
 * | 立 | 规则兜底、大模型当场立；玩家（主角下的敕令「立国策」）分阶段推：每回合按政体的审议重算票，过了进一格、三格成；被挡三次就失败；没人审（王独断）当场立 |
 * | 撤 | 立满最短年限才能撤（敕令「撤国策」）；在推的那一条撤了就是不推了 |
 * | 加成 | 立着的那几条的 `Effects` 登记成效果骨架的提供方；`Leans` 交给规则兜底调权重与阈值（`XWAIRules`） |
 * | 方针 | `Direction = Yes` 的几条：大模型当王时用「定方针」一次换掉（不看最短年限），规则兜底不立 |
 * | 领地 | 世袭贵族：家主每年给自己的领地补 `Territory = Yes` 的（同组一条，AIWeight 高的先），只作用于他的领地（`XWOffices::TickYear` 补，这里给加成） |
 */

/** 国策表的一行 */
struct FPolicyDef
{
	FName Id;
	/** 同组互斥；NAME_None = 不互斥 */
	FName Group;
	/** 只给这个政体；NAME_None = 通用（挂星） */
	FName Regime;
	/** 世袭贵族的家主能给领地立 */
	bool bTerritory = false;
	/** 方针（大模型当王时挑） */
	bool bDirection = false;
	float AIWeight = 0.0f;
	float MinYears = 2.0f;
	TArray<FModifierEntry> Effects;
	/** 调规则兜底的权重与阈值（Id = 国策 Id，Name = 显示名，Note = 给大模型看的一句） */
	XWAIRules::FDirectionDef Leans;

	/** 文字表 `Policies.<Id>.Name` / `Description` */
	FString DisplayName;
	FString Description;
};

/** 立、撤国策的结果 */
enum class EPolicyResult : uint8
{
	Ok = 0,
	Unknown,      // 没有这一条
	Locked,       // 解锁它的星没点亮
	WrongRegime,  // 只给别的政体
	Enacted,      // 已经立着（或正在推）
	GroupTaken,   // 同组立了别的
	SlotsFull,    // 槽满了
	Pushing,      // 已经在推别的一条
	NotEnacted,   // 没立这一条
	TooSoon,      // 还没满最短年限
	Num
};

XWCORE_API const TCHAR* GetPolicyResultId(EPolicyResult Result);
XWCORE_API const TCHAR* GetPolicyResultName(EPolicyResult Result);

namespace XWPolicies
{
	// --- 表 ---
	XWCORE_API const TArray<FPolicyDef>& GetAll();
	XWCORE_API const FPolicyDef* Find(FName Id);

	// --- 读 ---
	/** 这一条在本国能不能立：政体对得上、星点亮了 */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FPolicyDef& Def);
	/** 现在立着的（换了政体作废的不算），立的先后序 */
	XWCORE_API void GetEnacted(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FPolicyDef*>& Out);
	/** 占了几个槽（立着的 + 在推的） */
	XWCORE_API int32 CountUsed(const FXWWorld& World, FCivilizationHandle Civ);
	/** 正在推的那一条与推到第几格、被挡了几次；没有返回 NAME_None */
	XWCORE_API FName GetPushing(const FXWWorld& World, FCivilizationHandle Civ, int32* OutStage = nullptr, int32* OutBlocked = nullptr);
	/** 立着的方针（观察层、大模型读） */
	XWCORE_API void GetDirections(const FXWWorld& World, FCivilizationHandle Civ, TArray<FName>& Out);

	// --- 立与撤 ---
	XWCORE_API EPolicyResult CanEnact(const FXWWorld& World, FCivilizationHandle Civ, FName Id);
	/** 立：bStaged = 玩家下的敕令，分阶段推（没人审照样当场立）；否则当场立 */
	XWCORE_API EPolicyResult Enact(FXWWorld& World, FCivilizationHandle Civ, FName Id, bool bStaged);
	XWCORE_API EPolicyResult CanRevoke(const FXWWorld& World, FCivilizationHandle Civ, FName Id);
	XWCORE_API EPolicyResult Revoke(FXWWorld& World, FCivilizationHandle Civ, FName Id);

	/** 定方针（大模型，原 `SetDirection`）：这几条都是方针、不重复、解锁了，换掉以后不超槽 */
	XWCORE_API EPolicyResult CanSetDirections(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FName>& Ids);
	XWCORE_API void SetDirections(FXWWorld& World, FCivilizationHandle Civ, const TArray<FName>& Ids);

	// --- 每回合 ---
	/** 回合结束：分阶段推的那一条重算票；换了政体作废的撤掉、超槽的从最后立的撤（世袭贵族家主的领地国策由职位模块年头补） */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 分阶段推的那一票由敕令登记（照「立国策」那一行过审；国策不回头调敕令）：返回过没过，bOutAnyReviewer = 有没有人审 */
	using FPushReview = bool (*)(const FXWWorld& World, FCivilizationHandle Civ, bool& bOutAnyReviewer);
	XWCORE_API void SetPushReview(FPushReview Review);
}

/** 在 .cpp 里用：`static FXWPolicyReviewRegistrar GReg(&Review);` */
struct XWCORE_API FXWPolicyReviewRegistrar
{
	explicit FXWPolicyReviewRegistrar(XWPolicies::FPushReview Review) { XWPolicies::SetPushReview(Review); }
};
