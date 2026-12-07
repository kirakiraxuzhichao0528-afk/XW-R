// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 机构（世界构造第十一节；系统卡 COURT/制度）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 机构表 | `Institutions.csv`：12 阶（四部同一阶）；星上的机构解锁点亮了，下一回合（一年）首都的衙门建成、机构立起来；建国当场先立一遍（犹格文明建国时开局已解锁的就立起来，第一次临世就有官可任） |
 * | 衙门 | 不占格、不排产，随星自动建成 |
 * | 怎么存 | 一个机构一个关系网络的组织（种类 = 机构 Id，「隶属」本国）；官职是人对这个组织的组织关系（`XWOffices`）。不另存 |
 * | 新旧交替 | 立起来时接替表里 `Replaces` 的旧机构，旧组织结束；旧机构的官由官职那边转到新机构（`XWOffices::TickTurn`，机构不回头调官职） |
 * | 每年办事 | `InstitutionDuties.csv` |
 * | 国策槽、集权 | 立过的机构（含被接替的）各加一份（`PolicySlots`、`CentralizationAdd`）；开局的底数在 Params 的 Regime 段 |
 */
struct FInstitutionDef
{
	FName Id;
	int32 Tier = 1;
	/** 星上的机构解锁 Id（`ProgressTree.json` 里 type Institution） */
	FName Unlock;
	FName Line;
	TArray<FName> Replaces;
	int32 PolicySlots = 0;
	float CentralizationAdd = 0.0f;
	TArray<FName> CourtSegments;
	/** 文字表 `Institutions.<Id>.Name` */
	FString DisplayName;
};

namespace XWInstitutions
{
	XWCORE_API const TArray<FInstitutionDef>& GetAll();
	XWCORE_API const FInstitutionDef* Find(FName Id);

	/** 这个机构在本国的组织（关系网络组织 Id）；没立返回 INDEX_NONE */
	XWCORE_API int32 GetOrganization(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	XWCORE_API bool IsFounded(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	/** 立过（现在立着，或被一个立着的机构接替了） */
	XWCORE_API bool WasFounded(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	/** 星上的解锁点亮了没有 */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FInstitutionDef& Def);

	/** 立一个机构（建组织、接替旧机构、记编年史）；已经立了或被接替了返回 false */
	XWCORE_API bool Found(FXWWorld& World, FCivilizationHandle Civ, FName Institution, FName Reason);

	/** 本国的集权：Params 的底数 + 立过的机构各加的 */
	XWCORE_API float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ);
	/** 立过的机构加的国策槽（底数另算） */
	XWCORE_API int32 GetExtraPolicySlots(const FXWWorld& World, FCivilizationHandle Civ);

	/** 一国：解锁了、没立、没被接替的机构立起来；本国朝廷的组织补上（每回合与犹格建国时用） */
	XWCORE_API void FoundUnlocked(FXWWorld& World, FCivilizationHandle Civ, FName Reason);
	/** 每回合：有首都的国家各走一遍 `FoundUnlocked`（衙门随星建成） */
	XWCORE_API void TickTurn(FXWWorld& World);

	// --- 每年办事（`InstitutionDuties.csv`） ---

	/** 办一件事：Doer 是机构办事的人，Count 是表里一年办几件 */
	using FDutyHandler = void (*)(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 Count);
	/** 机构办事的人是谁（官职那边登记：主事，空缺时品最高的官；机构不回头调官职） */
	using FDoerResolver = FPersonHandle (*)(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	XWCORE_API void RegisterDuty(FName Duty, FDutyHandler Handler);
	/** 这一国这件事已经由机构接手（表里有不是 Assignee 的一行、那个机构立着而且有人办：主事，空缺时品最高的官）；
	 *  立了没人时不算，原来指派的人照办、也还能指派。「指派专人」、驻守读它 */
	XWCORE_API bool IsDutyTakenOver(const FXWWorld& World, FCivilizationHandle Civ, FName Duty);
	XWCORE_API void SetDoerResolver(FDoerResolver Resolver);
	/** 这件事指派给了谁（关系网络职守 `Duty.*`，人 → 本国）；没有返回空 */
	XWCORE_API FPersonHandle GetAssignee(const FXWWorld& World, FCivilizationHandle Civ, FName Duty);
	/** 这一国今年这件事有没有人办：接手的机构有人，或指派了专人 */
	XWCORE_API bool HasDutyDoer(const FXWWorld& World, FCivilizationHandle Civ, FName Duty);
	/** 这一国这件事现在由谁办（和每年办事同一套：没被接手时是指派专人，接手了是那个机构的主事）；OutCount 给表里那一行的 Count。没人返回空（两个入口梳理 T9：派人树那几件在回合里办） */
	XWCORE_API FPersonHandle GetDutyDoer(const FXWWorld& World, FCivilizationHandle Civ, FName Duty, int32* OutCount = nullptr);
	/** 机构现在办事的人（登记的那套挑法：主事，空缺时品最高的官）；没登记、没人返回空（只读，教廷面板用） */
	XWCORE_API FPersonHandle GetDoer(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	/** 表里这个机构每年办的事（`InstitutionDuties.csv` 那几行的 Duty，表序；Institution 填 Assignee = 没立机构时由指派专人办的几件） */
	XWCORE_API void GetDuties(FName Institution, TArray<FName>& Out);

	/** 每年：各国立着的机构把表里的事办了（只办登记了办法的；没人办就不办） */
	XWCORE_API void TickYear(FXWWorld& World);
}
