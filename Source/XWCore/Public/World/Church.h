// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 教会与教派（系统卡 YOG.Religion「教会」；第 5 步 5e 立入口，5j 落地，2026-10-21 用户定）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 教会 | 一位神一个教会（关系网络的组织，种类 Church，`Pathway` 记神的途径），跨国；文明立的教会是它的国教（`StateChurchOf` 教会 → 文明） |
 * | 立教会 | 每年年头：研完「盟约」、本国人对主神的信仰度合计 ≥ `FoundFaith`、这位神还没有教会 |
 * | 成员 | 主信是这位神的人都入这个教会（`ChurchMember`） |
 * | 教派 | 成员按四种教义的倾向分（守眠 · 窥星 · 迎归 · 蜕变，2026-10-22 用户精简）（`DoctrineAffinity.csv`，只读关系网络已有的数）挑最高的，过门槛才算倾向；同一教会倾向同一教义的满 `SectMinMembers` 人成派（组织种类 Sect，`Doctrine` 记教义），不足就散；别的教义高出 `SwitchMargin` 才改投 |
 * | 两级 | 每派一级（`SectHead`）、二级（`SectAide`），怎么产生看教义表 `Doctrines.csv` |
 * | 最强的派 | 成员信仰度合计最高；它的一级是教会首领，它的教义是教会的教义（`FNetOrganization::Doctrine`），国教的加成看它 |
 */

/** 教会的数值（`Params.csv` 的 Church 段） */
struct FChurchParams
{
	/** 立教会：本国人对主神的信仰度合计至少这么多（用户定 50） */
	float FoundFaith;
	/** 教义倾向分过这条线才算倾向（用户定 30） */
	float AffinityThreshold;
	/** 已在派里的人，别的教义高出这么多才改投（用户定 15） */
	float SwitchMargin;
	/** 一派至少几人，不足就散（用户定 3） */
	int32 SectMinMembers;
	/** 二级按条件的几条线：窥星的智力、迎归的读数 */
	float Tier2IntelligenceLine;
	float Tier2ReadingLine;
	/** 教义建筑改建要几回合（5j 用户定 2，不花金币） */
	int32 SiteConvertTurns;
};

/** 一个教派给界面看的样子（5l 教会页） */
struct FSectView
{
	int32 Sect = INDEX_NONE;
	FName Doctrine;
	FString Name;
	TArray<FPersonHandle> Members;
	float FaithSum = 0.0f;
	FPersonHandle Head;
	TArray<FPersonHandle> Aides;
	bool bStrongest = false;
};

namespace XWChurch
{
	/** 这个文明的国教（关系网络的组织 Id）；还没立返回 INDEX_NONE */
	XWCORE_API int32 GetStateChurch(const FXWWorld& World, FCivilizationHandle Civ);

	/** 这个文明能不能教化（攻下的城，5k）：有主神，国教的教义不是「不传教」的（守眠）；没有国教也能 */
	XWCORE_API bool AllowsEdify(const FXWWorld& World, FCivilizationHandle Civ);

	/** 教会的名字（组织名）；没有返回空 */
	XWCORE_API FString GetChurchName(const FXWWorld& World, int32 Church);

	/** 教义的显示名 */
	XWCORE_API FString GetDoctrineName(FName Doctrine);

	/** 教会的各派（教义表序），给界面看（5l） */
	XWCORE_API void GetSects(const FXWWorld& World, int32 Church, TArray<FSectView>& Out);

	/** 教会的成员人数 */
	XWCORE_API int32 CountMembers(const FXWWorld& World, int32 Church);

	/** 这是不是 `Doctrines.csv` 里的一种教义 */
	XWCORE_API bool IsDoctrine(FName Id);

	/** 这个文明国教现在的教义（最强那一派的教义）；没有国教或还没有派返回 NAME_None */
	XWCORE_API FName GetStateDoctrine(const FXWWorld& World, FCivilizationHandle Civ);

	/** 某人所在的教派（组织 Id）；不在任何派返回 INDEX_NONE */
	XWCORE_API int32 GetSect(const FXWWorld& World, FPersonHandle Person);

	/** 教会首领：最强那一派的一级；神授君主制下国教的首领是君王（集权，用户定）。没有返回空 */
	XWCORE_API FPersonHandle GetChurchHead(const FXWWorld& World, int32 Church);
	/** 一个教派的一级（首领；第一版落地 L8c6-9）；没有返回空 */
	XWCORE_API FPersonHandle GetSectHead(const FXWWorld& World, int32 Sect);

	/** 这个人能不能传教（5j 用户定）：看他所在教派的教义——守眠不传、迎归全派都传、窥星与蜕变只有一级二级传；不在派里的不传 */
	XWCORE_API bool MayPreach(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 这个人做某类工作的倾向倍数（`AI/DoctrineLeans.csv`，用户定）：他所在教派的教义给这类工作一个倍数，
	 * 再按他对本国君主的忠诚与对神的信仰度加权（倍数 ^ 信仰 ÷ (信仰 + 忠诚)）；神授君主制下两头是一个人，按满算。没有教派返回 1
	 */
	XWCORE_API float GetJobLean(const FXWWorld& World, FPersonHandle Person, FName Job);

	/** 神授君主制的君王死了：国教在本国的各派一级投票（候选人是先王的成年子女和武将、谋臣，按看法投）；没有国教或选不出返回空 */
	XWCORE_API FPersonHandle ElectKing(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle OldKing, const TArray<FPersonHandle>& Candidates);

	/** 欲望读数由神注视登记（教会不回头调神注视，免得绕成环） */
	using FReadingSource = float (*)(const FXWWorld& World, FPersonHandle Person, FName Reading);
	XWCORE_API void SetReadingSource(FReadingSource Source);

	/** 神授君主制的判断由职位模块登记（教会不回头读政体，免得政体与教会互相调用） */
	using FTheocracyCheck = bool (*)(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API void SetTheocracyCheck(FTheocracyCheck Check);

	/** 立这个文明的国教（主神的教会，没有就建），不看盟约和信仰度（场景、开发命令用；年头的立教会也走它）；没有主神返回 INDEX_NONE */
	XWCORE_API int32 FoundStateChurch(FXWWorld& World, FCivilizationHandle Civ);

	/**
	 * 直接把一个人放进他主神教会的某一派（场景、开发命令用，5m）：教会、派没有就建；可以当一级。
	 * 同时打开 `DebugFreezeChurch`，年头不再重算派别。成功返回 true
	 */
	XWCORE_API bool JoinSectForDev(FXWWorld& World, FPersonHandle Person, FName Doctrine, bool bHead);

	/** 开发命令 `XW.Church.Affinity`（5m 调倾向表用）：每个教会的成员，各教义的平均分、过线人数、当最高的人数，和各项读数的平均 */
	XWCORE_API void DescribeAffinity(const FXWWorld& World, TArray<FString>& OutLines);

	/** 每年年头：立教会、入会、算倾向、教派成散与改投、两级、最强的派 */
	XWCORE_API void TickYear(FXWWorld& World);
}
