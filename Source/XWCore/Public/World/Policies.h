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
 * | 表 | `Policies.csv`：原方略、方略的倾向并成一张（方针、圣训 2026-11-08 删，D2-1、D2-2） |
 * | 槽 | 一国同时能立几条看政体（`XWRegime::GetPolicySlots`：政体表 + 王庭楼）；在推的那一条也占槽 |
 * | 解锁 | 政体专属的跟着政体（换政体作废、空出槽）；通用的挂星（`EUnlockType::Policy`），时代不卡 |
 * | 互斥 | 同组只能立一条 |
 * | 立 | 规则兜底、大模型当场立；玩家（主角下的敕令「立国策」）分阶段推：每回合按政体的审议重算票，过了进一格、三格成；被挡三次就失败；没人审（王独断）当场立 |
 * | 撤 | 立满最短年限才能撤（敕令「撤国策」）；在推的那一条撤了就是不推了 |
 * | 加成 | 立着的那几条的 `Effects` 登记成效果骨架的提供方；`Leans` 交给规则兜底调权重与阈值（`XWAIRules`） |
 * | 方针 | 2026-11-08 删（D2-2）：下面的人照立着的国策的倾向办（`Leans`），规则兜底读权重、阈值时传文明进来 |
 * | 得利与记恨 | 表里 `Gainers`、`Losers`（2.0 落地 B7 国策重做）：立的时候得利的人对王好感 +、记恨的人对王恨 +，撤的时候反过来；谁是这些人由官职那边登记（`SetStakeholderWriter`，国策不回头调官职） |
 */

/** 国策表的一行 */
struct FPolicyDef
{
	FName Id;
	/** 同组互斥；NAME_None = 不互斥 */
	FName Group;
	float AIWeight = 0.0f;
	float MinYears = 2.0f;
	TArray<FModifierEntry> Effects;
	/** 调规则兜底的权重与阈值（Id = 国策 Id，Name = 显示名，Note = 给大模型看的一句） */
	XWAIRules::FDirectionDef Leans;
	/** 立的时候得利、记恨的人（记号：King · Governor · People · Official · Peer · Inst.<机构> · General · Warrior · Commoner · Clerk · LowRank · HighRank · ConqueredPeople……；见制度卡「国策」） */
	TArray<FName> Gainers;
	TArray<FName> Losers;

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
	/** 立、撤国策时写得利与记恨（官职那边登记；bEnacted = false 是撤） */
	using FStakeholderWriter = void (*)(FXWWorld& World, FCivilizationHandle Civ, const FPolicyDef& Def, bool bEnacted);
	XWCORE_API void SetStakeholderWriter(FStakeholderWriter Writer);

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

	// --- 立与撤 ---
	XWCORE_API EPolicyResult CanEnact(const FXWWorld& World, FCivilizationHandle Civ, FName Id);
	/** 立：bStaged = 玩家下的敕令，分阶段推（没人审照样当场立）；否则当场立 */
	XWCORE_API EPolicyResult Enact(FXWWorld& World, FCivilizationHandle Civ, FName Id, bool bStaged);
	XWCORE_API EPolicyResult CanRevoke(const FXWWorld& World, FCivilizationHandle Civ, FName Id);
	XWCORE_API EPolicyResult Revoke(FXWWorld& World, FCivilizationHandle Civ, FName Id);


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
