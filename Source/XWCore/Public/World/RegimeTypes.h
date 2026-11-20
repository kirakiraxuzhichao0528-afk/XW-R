// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/AttributeTypes.h"
#include "World/Era.h"
#include "World/Modifiers.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 体制（重做落地第 5 步 5b；2.0 落地 D2-7 起各国固定一套；系统卡 LAND.Government 制度）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 是什么 | 体制表 `Regimes.csv` 只有一行，各国共用、看不到、换不了：王庭组织、城主继承规则、谋划名额、倒戈的投票参数；没有整体效果 |
 * | 规则在哪 | `World/Regime.h`（取这一行、建王庭、国策槽、谋划名额、集权）；国策槽与集权按立过的机构算（`World/Institutions`） |
 */

/** 体制的种类：现在只有政体（5e 拆掉宗教体制；留成枚举，表、存档、界面都按种类写） */
enum class ERegimeKind : uint8
{
	Polity = 0,   // 政体

	Num
};

XWCORE_API const TCHAR* GetRegimeKindId(ERegimeKind Kind);     // 英文 Id（表里写这个）

/** 城主空缺时谁来接（政体才有） */
enum class ESuccessionRule : uint8
{
	/** 城里智力 + 力量（实际值）最高的人，同分取先入城的 */
	HighestIntellectPlusStrength = 0,

	Num
};

XWCORE_API const TCHAR* GetSuccessionRuleId(ESuccessionRule Rule);

/** 体制表的一行（`Regimes.csv`） */
struct FRegimeDef
{
	FName Id;
	ERegimeKind Kind = ERegimeKind::Polity;

	/** 采用时建的组织种类（元老院 Senate、王庭 Court……）；NAME_None = 不另立 */
	FName Organization;

	ESuccessionRule Succession = ESuccessionRule::HighestIntellectPlusStrength;

	/** 倒戈投票（5k 用户定）：城主占的比例（< 0 = 用 Params 的默认）、主信本国主神的市民一票算几票、同一片领地合起来投 */
	float DefectGovernorShare = -1.0f;
	float DefectFaithWeight = 1.0f;
	bool bDefectTerritory = false;
	/** 谋划同时能开几个（第一版落地 L3d-1；再加效果 `SchemeSlots`） */
	int32 Schemes = 1;

	/** 显示名（文字表 `Regimes.<Id>.Name`） */
	FString DisplayName;
};



/** 立着的一条国策（第一版落地 L3d-2）：Id 与立的回合（撤要满最短年限） */
struct FPolicyHold
{
	FName Id;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FPolicyHold& H)
	{
		Ar << H.Id << H.Turn;
		return Ar;
	}
};

/** 一个文明的国策（政体 2026-11-08 起固定一套、不存，D2-7） */
struct FCivilizationRegimes
{
	/** 立着的国策（第一版落地 L3d-2，`World/Policies`），立的先后序 */
	TArray<FPolicyHold> Policies;
	/** 玩家分阶段推的那一条、推到第几格、被挡了几次；NAME_None = 没在推 */
	FName PushPolicy;
	int32 PushStage = 0;
	int32 PushBlocked = 0;

	friend FArchive& operator<<(FArchive& Ar, FCivilizationRegimes& R)
	{
		Ar << R.Policies << R.PushPolicy << R.PushStage << R.PushBlocked;
		return Ar;
	}
};

/** 体制的数值（`Params.csv` 的 Regime 段） */
struct FRegimeParams
{
	/** 降等袭爵制（内容审核第 5 批）：每次袭爵继承的人对王恨加多少（占位） */
	float InheritDropHatred = 5.0f;
	/** 「新占的城」算几年（异族归化令不许世袭；占位） */
	int32 NewCityYears = 20;
	/** 禅让（王位按禅让接的国）：王到这个岁数就把王位传给最信任的成年人，主角不让（`XWOffices`；5g 用户定 60） */
	int32 AbdicateAge;
	/** 丢城（L3d-7）：本国二级职位的人对守城的城主轻蔑 +；王亲自守的对王 + */
	float LostCityContempt = 10.0f;
	float LostCityKingContempt = 5.0f;
	/** 推恩：分到城的子女与长子对王感恩 +（第一版落地 L3d-2） */
	float PartitionGratitude = 5.0f;
	/** 官职与机构（2.0 落地 B7）：品 ≤ 这个由王任免；岁数到寿命的这么多就告老；一个机构都没立时的集权；开局几个国策槽 */
	int32 KingGradeLine;
	float RetireLifeShare;
	float BaseCentralization;
	int32 PolicyBaseSlots;
	/** 补缺的上限：本国在任的官（总督不算）不超过本国成年人的这么多（人少的时候不把干活的人都拉去当官；占位） */
	float OfficialShare;
	/** 国策（2.0 落地 B7 国策重做）：立的时候得利的人对王好感 +、记恨的人对王恨 +；撤的时候反过来 */
	float PolicyGainerAffection;
	float PolicyLoserHatred;
};
