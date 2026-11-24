// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;

/**
 * ============================================================================
 * 派系（系统卡 LAND.Governor 王与城主「派系」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 记在哪 | 关系网络组织种类 `Faction`（隶属 `OrganOf` → 文明），成员 `Member`、头领 `Head`（各种组织通用）；不满是派系自己的状态 `FFactionState::Discontent`（关系网络九类里没有组织对国的数值） |
 * | 谁会入 | 每年年头：本国二级职位与城主里，对王的恨 ≥ 20 或意愿 < −10 的人；怕王（威）≥ 他的胆量（50 ×（2 − 顺从））的不入；和某个成员是结义、配偶、恋人、挚友的，恨 ≥ 10 就入 |
 * | 实力 | 成员管的城人口 + 每人 1，比王那边（首都人口 + 不在派系里的二级职位管的城人口）；过 0.8 才攒不满 |
 * | 不满 | 过线每回合 +5 ×（1.5 − 集权），低于线 −5；满 100 递联名上书 |
 * | 要求 | 求宽：撤一条立满年限的国策；没有可撤的就拥立：立头领为储君（王死时有储君先由储君接位） |
 * | 联名上书 | 主角的国：一本急的请愿奏章（提议就是要求）；别国：派系实力 ≥ 1 王就准 |
 * | 准了 | 照要求办，派系解散，成员对王感恩 +5；王向派系让步：本国人对王畏惧 −3 |
 * | 驳了或过期 | 反扑：成员 2 年内对王的敕令一律抗旨；拥立派系的头领可能去刺杀主角 |
 * | 扶植代理人 | 敕令「扶植代理人」办成：在别国以他为头领起一个拥立派系，他的亲友里对他们王不满的入 |
 */

/** 派系的记账（组织本身、成员、不满都在关系网络里，这里只记要求与反扑） */
struct FFactionState
{
	/** 派系组织 Id */
	int32 Org = INDEX_NONE;
	FCivilizationHandle Civ;
	/** 拥立的人（扶植代理人起的派系是他；本国自己结的到递上书时才定） */
	FPersonHandle Claimant;
	/** 反扑到哪回合（INDEX_NONE = 没在反扑） */
	int32 BacklashUntil = INDEX_NONE;
	/** 联名上书递上去还没批：递的回合（INDEX_NONE = 没有）；批完奏章那边调 `OnPetitionAnswered` */
	int32 Petition = INDEX_NONE;
	/** 不满 0 ~ 100：势力过线、头领对王不满时每回合攒，满了递联名上书 */
	float Discontent = 0.0f;

	friend FArchive& operator<<(FArchive& Ar, FFactionState& S)
	{
		Ar << S.Org << S.Civ << S.Claimant << S.BacklashUntil << S.Petition << S.Discontent;
		return Ar;
	}
};

/** 全世界的派系（存档一段） */
struct FWorldFactions
{
	TArray<FFactionState> List;

	friend FArchive& operator<<(FArchive& Ar, FWorldFactions& F)
	{
		Ar << F.List;
		return Ar;
	}
};

/** 参数（`Params.csv` 的 Factions 段） */
struct FFactionParams
{
	float HateLine = 20.0f;
	float WillLine = -10.0f;
	/** 黏合剂：和成员是结义、配偶、恋人、挚友的，恨到这个就入 */
	float GlueHate = 10.0f;
	/** 胆量 = 它 ×（2 − 顺从） */
	float CourageBase = 50.0f;
	float PowerLine = 0.8f;
	float DiscontentStep = 5.0f;
	/** 别国的王：派系实力到这个就准联名上书 */
	float AIGrantPower = 1.0f;
	float GrantGratitude = 5.0f;
	float ConcessionFear = 3.0f;
	float BacklashYears = 2.0f;
	/** 联名上书递上去这么多回合还没批（被中间层压下了、奏章没了）就当驳了 */
	int32 PetitionWaitTurns = 6;
	/** 扶植代理人办成：他对犹格（下令的王）感恩 + */
	float ProxyGratitude = 15.0f;
	/** 派系不满：势力过线时每回合 + DiscontentStep × (这个 − 中央集权度) */
	float CentralizationBase = 1.5f;
	/** 朋党：和核心有师门、同乡、姻亲、同期之一又好感到这个就入；少于这么多人的党散掉 */
	float JoinAffection = 30.0f;
	int32 MinMembers = 3;
};

namespace XWFactions
{
	/** 这个人在哪个派系里（组织 Id）；不在返回 INDEX_NONE */
	XWCORE_API int32 FindFactionOf(const FXWWorld& World, FPersonHandle Person);
	/** 派系的成员（活着的，名单序）与头领 */
	XWCORE_API void GetMembers(const FXWWorld& World, int32 Org, TArray<FPersonHandle>& Out);
	XWCORE_API FPersonHandle GetHead(const FXWWorld& World, int32 Org);
	/** 实力（成员一方 ÷ 王那边）与不满（0 ~ 100） */
	XWCORE_API float GetPower(const FXWWorld& World, int32 Org);
	XWCORE_API float GetDiscontent(const FXWWorld& World, int32 Org);
	/** 直接写不满（夹在 0 ~ 100；开发命令、场景用） */
	XWCORE_API void SetDiscontent(FXWWorld& World, int32 Org, float Value);
	XWCORE_API const FFactionState* Find(const FXWWorld& World, int32 Org);

	/** 他在反扑里（派系的联名上书被驳了）：对王的敕令一律抗旨 */
	XWCORE_API bool IsInBacklash(const FXWWorld& World, FPersonHandle Person);

	/** 起一个派系：头领是他（扶植代理人传拥立的人）；返回组织 Id */
	XWCORE_API int32 Found(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Head, FPersonHandle Claimant, FName Reason);
	/** 把他拉进派系 */
	XWCORE_API void Join(FXWWorld& World, int32 Org, FPersonHandle Person, FName Reason);

	/** 扶植代理人：他的亲友（父母子女、配偶、恋人、挚友、结义、好感 ≥ 40）里对他们王不满的入派系 */
	XWCORE_API void RecruitAround(FXWWorld& World, int32 Org, FPersonHandle Center);

	/** 联名上书批了（奏章那边调）：准 = 照办过了，派系散；驳、过期 = 反扑 */
	XWCORE_API void OnPetitionAnswered(FXWWorld& World, int32 Org, bool bGranted);

	/** 回合结束：实力过线攒不满，满了递联名上书；反扑到期 */
	XWCORE_API void TickTurn(FXWWorld& World);
	/** 年头：谁入派系、头领换人、空了的散 */
	XWCORE_API void TickYear(FXWWorld& World);
}
