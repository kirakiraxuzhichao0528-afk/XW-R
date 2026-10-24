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
 * 体制（重做落地第 5 步 5b，2026-10-21；系统卡 LAND.Government 政体、YOG.Religion 宗教体制）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 是什么 | 政体与宗教体制共用一套框架：一张体制表（`Regimes.csv`）、职位表（`RegimeOffices.csv`）、方略 / 教义表（`RegimeMethods.csv`） |
 * | 一个文明 | 有一个政体（可以空着）；取代原来的政体与政令、神令。宗教不走体制框架（5e 拆掉宗教体制，改成教会与教派，见 `World/Church`） |
 * | 规则在哪 | `World/Regime.h`（能不能换、换、AI 怎么挑、整体效果的提供方）；君主与城主的加成由 `World/Governor` 登记成效果骨架的提供方（5d-1） |
 */

/** 体制的种类：现在只有政体（5e 拆掉宗教体制；留成枚举，表、存档、界面都按种类写） */
enum class ERegimeKind : uint8
{
	Polity = 0,   // 政体

	Num
};

XWCORE_API const TCHAR* GetRegimeKindId(ERegimeKind Kind);     // 英文 Id（表里写这个）
XWCORE_API const TCHAR* GetRegimeKindName(ERegimeKind Kind);   // 显示名（文字表 `Enum.ERegimeKind.<Id>`）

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
	EEra Era = EEra::Ancient;

	/** 脉：同一脉直接换，换到另一脉先换成那一脉的入口 */
	FName Line;

	/** 这一脉在这个时代的入口 */
	bool bEntry = false;

	/** 采用时建的组织种类（元老院 Senate、王庭 Court……）；NAME_None = 不另立 */
	FName Organization;

	ESuccessionRule Succession = ESuccessionRule::HighestIntellectPlusStrength;

	/** 整体效果（效果骨架条目，给本国的格、城、文明、人；5d-1）；换体制冷却期间不给 */
	TArray<FModifierEntry> Effects;

	/** 建新城时直接建上的楼（长老议事制：旧日方尖碑；本国主神有替换的建替换的那栋；开国建首都不送）；NAME_None = 不送 */
	FName NewCityBuilding;

	/** 除开国首都外不能新建城（禅让制；换体制冷却里照样不能） */
	bool bNoNewCity = false;

	/** 领地国策：每位家主给自己的领地立表里 `Territory = Yes` 的国策，只作用于他的领地（世袭贵族制，5i 用户定；L3d-2 起读国策表） */
	bool bCityMethods = false;

	/** 倒戈投票（5k 用户定）：城主占的比例（< 0 = 用 Params 的默认）、主信本国主神的市民一票算几票、同一片领地合起来投 */
	float DefectGovernorShare = -1.0f;
	float DefectFaithWeight = 1.0f;
	bool bDefectTerritory = false;
	/** 审议（政体维度，第一版落地 L3b-2）：None 王独断 · Council 议事（二级职位的人审，被谏可强行）· Vote 投票（二级职位的人投，驳回可强行）· ChurchVeto 教会否决（国教各派一级，过半反对就否决） */
	FName Review;
	/** 政体维度（第一版落地 L3d-1）：国策槽几个、谋划同时能开几个、集权（0 ~ 1）、许诺换票的意愿（< 0 = 用 Params 的默认） */
	int32 PolicySlots = 0;
	int32 Schemes = 1;
	float Centralization = 1.0f;
	float PromiseWill = -1.0f;

	/** 显示名（文字表 `Regimes.<Id>.Name`）与一句话说明（`Regimes.<Id>.Summary`） */
	FString DisplayName;
	FString Summary;
};

/** 职位管不管城（5f）：一级管首都，二级里管城的那几种管派给他的城 */
enum class EOfficeGoverns : uint8
{
	None = 0,   // 不管城
	Capital,    // 首都（一级）
	City,       // 派给他的那座城

	Num
};

XWCORE_API const TCHAR* GetOfficeGovernsId(EOfficeGoverns Governs);

/** 职位怎么产生（5f 立名目，5g 起按体制落实） */
enum class EOfficePick : uint8
{
	Legacy = 0,   // 沿用旧规则：城里智力 + 力量最高的人（古典政体 5i 前）
	Capital,      // 首都城主就是（一级）
	Election,     // 选举（长老）
	Abdication,   // 禅让（君王）
	Monarch,      // 君主任命（武将、谋臣）
	Superior,     // 上级自己挑（三级）
	Hereditary,   // 世袭：上一任最年长的成年子女（封建君王，5i）
	Enfeoff,      // 分封：攻下的城由君王封给一位诸侯王（封建，5i）
	Church,       // 教会选（神授君主，5i 用户定；5j 接上教会前照世袭）
	ConsulElection, // 元老院推举执政官，每几年改选（选举议会，5i）
	Lineage,      // 家主世袭：最年长的成年子女，没有就家族里最年长的成年人（世袭贵族，5i）
	King,         // 王点名（近臣、监察，第一版落地 L3d-3）：规则兜底的王每年自己补，玩家下敕令点名

	Num
};

XWCORE_API const TCHAR* GetOfficePickId(EOfficePick Pick);

/** 职位表的一行（`RegimeOffices.csv`；5f 改成主从三级） */
struct FRegimeOfficeDef
{
	FName Regime;
	FName Office;
	/** 第几级：一级一国一人（君主），二级是一级的直属，三级是某位一级或二级各自的下属 */
	int32 Tier = 1;
	/** 上级可以是哪些职位（三级填；一级、二级空着，二级的上级就是君主） */
	TArray<FName> Under;
	/** 每位上级最多几人（三级用，用户定 3）；0 = 不限 */
	int32 PerSuperior = 0;
	EOfficeGoverns Governs = EOfficeGoverns::None;
	/** 加成（效果骨架条目，可带 `~四维`）：城的条目作用到他办事的城（管城的 = 他管的城，三级 = 上级管的城），人的条目给他自己 */
	TArray<FModifierEntry> Effects;
	EOfficePick Pick = EOfficePick::Legacy;
	/** 职能（第一版落地 L3d-3）：Governor 城主 · General 将领 · Envoy 使节 · Intimate 近臣 · Censor 监察 · Advisor 谋士 · Council 审议 */
	TArray<FName> Functions;
	/** 一国最多几人（0 = 不限）；解锁它的星（星位图 type Other 的 id，NAME_None = 不卡） */
	int32 Max = 0;
	FName Unlock;

	/** 文字表 `Offices.<Office>.Name` */
	FString DisplayName;
};

/** 方略表里一行是哪一种（5e） */
enum class EMethodKind : uint8
{
	Policy = 0,   // 方略：要先有政体
	Precept,      // 圣训：跟着神走，要先立了国教（5c 的「神的特色教义」改名，用户定）

	Num
};

XWCORE_API const TCHAR* GetMethodKindId(EMethodKind Kind);     // 英文 Id（表里写这个）
XWCORE_API const TCHAR* GetMethodKindName(EMethodKind Kind);   // 显示名（文字表 `Enum.EMethodKind.<Id>`）

/** 方略 / 圣训表的一行（`RegimeMethods.csv`） */
struct FRegimeMethodDef
{
	FName Id;
	EMethodKind Kind = EMethodKind::Policy;
	EEra Era = EEra::Ancient;
	FName Group;

	/** 只有这个体制能选；NAME_None = 公共池 */
	FName Regime;

	/** 只有主神是这条途径的文明能选（圣训）；NAME_None = 不限 */
	FName Pathway;

	float AIWeight = 0.0f;

	/** 选了以后给本文明的加成（效果骨架条目，`C0-14`） */
	TArray<FModifierEntry> Effects;

	/** 文字表 `RegimeMethods.<Id>.Name` / `Description` */
	FString DisplayName;
	FString Description;
};

/** 选方略 / 圣训失败的原因 */
enum class ERegimeMethodResult : uint8
{
	Ok = 0,
	Unknown,       // 没有这一条
	NoRegime,      // 方略：还没有政体
	NoChurch,      // 圣训：还没立国教（5e，用户定甲）
	WrongRegime,   // 只给别的体制
	WrongGod,      // 只给主神是别的途径的文明
	EraNotReached, // 世界还没到它的时代
	Chosen,        // 已经选了它，或这一组这个时代选过了（到下一个时代才能改）

	Num
};

XWCORE_API const TCHAR* GetRegimeMethodResultId(ERegimeMethodResult Result);
XWCORE_API const TCHAR* GetRegimeMethodResultName(ERegimeMethodResult Result);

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

/** 一个文明现在的体制 */
struct FCivilizationRegimes
{
	/** 现在的政体；NAME_None = 还没有 */
	FName Current[(int32)ERegimeKind::Num];

	/** 上一次换体制的回合（初次采用不算）；INDEX_NONE = 没换过。冷却与「加成停掉」都从这里算 */
	int32 SwitchedTurn[(int32)ERegimeKind::Num] = { INDEX_NONE };

	/** 选了的圣训（表序无关，按选的先后；方略 L3d-2 起并进国策） */
	TArray<FName> Methods;

	/** 立着的国策（第一版落地 L3d-2，`World/Policies`），立的先后序 */
	TArray<FPolicyHold> Policies;
	/** 玩家分阶段推的那一条、推到第几格、被挡了几次；NAME_None = 没在推 */
	FName PushPolicy;
	int32 PushStage = 0;
	int32 PushBlocked = 0;

	FName Get(ERegimeKind Kind) const { return Current[(int32)Kind]; }

	friend FArchive& operator<<(FArchive& Ar, FCivilizationRegimes& R)
	{
		for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K) { Ar << R.Current[K] << R.SwitchedTurn[K]; }
		Ar << R.Methods;
		Ar << R.Policies << R.PushPolicy << R.PushStage << R.PushBlocked;
		return Ar;
	}
};

/** 换体制失败的原因 */
enum class ERegimeChangeResult : uint8
{
	Ok = 0,
	Unknown,     // 没有这个体制
	Locked,      // 还没解锁（节点没研完，或世界还没到那个时代）
	Same,        // 已经是它了
	Cooldown,    // 上次换体制还没满冷却
	NeedEntry,   // 换到另一脉要先换成那一脉的入口

	Num
};

XWCORE_API const TCHAR* GetRegimeChangeResultId(ERegimeChangeResult Result);
XWCORE_API const TCHAR* GetRegimeChangeResultName(ERegimeChangeResult Result);

/** 体制的数值（`Params.csv` 的 Regime 段） */
struct FRegimeParams
{
	/** 换体制后的冷却回合：这期间不能再换、这一种体制的加成停掉（初次采用不算） */
	int32 SwitchCooldownTurns;
	/** 禅让：君王到这个岁数、而且储君当满 AbdicateHeirYears 年，就让位（5g 用户定 60 / 3） */
	int32 AbdicateAge;
	int32 AbdicateHeirYears;
	/** 选举议会制：执政官每几年改选一次（5i 用户定 5） */
	int32 ConsulTermYears;
	/** 丢城（L3d-7）：本国二级职位的人对守城的城主轻蔑 +；王亲自守的对王 + */
	float LostCityContempt = 10.0f;
	float LostCityKingContempt = 5.0f;
	/** 推恩：分到城的子女与长子对王感恩 +（第一版落地 L3d-2） */
	float PartitionGratitude = 5.0f;
	/** 主角的文明：执政官改选改成信任投票，没过掉几点名分（不换人，第一版落地 L3d-1） */
	float ConfidenceLegitimacy = 10.0f;
	/** 没有政体时的国策槽、谋划数、集权（L3d-1） */
	int32 NoPolityPolicySlots = 0;
	int32 NoPolitySchemes = 1;
	float NoPolityCentralization = 1.0f;
};
