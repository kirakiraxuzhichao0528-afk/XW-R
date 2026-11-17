// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FBuildingDef;

/**
 * ============================================================================
 * 官职（2.0 落地 B7，2026-11-09；取代政体的主从三级职位；系统卡 COURT/官爵与朋党）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 官职表 | `Offices.csv`：属哪个机构、品（一品最高）、从品、名额、主事、文武；俸按品（`OfficeGrades.csv`） |
 * | 怎么存 | 关系网络组织关系「官的 Id → 机构的组织」（`XWInstitutions`）；不挂机构的官（武官、总督、使节）→ 本国朝廷的组织。兼官就是几种都有 |
 * | 谁任免 | 品 ≤ `Regime.KingGradeLine`（三品以上）与城主归王；其余归内政部的主事（没立就是王）。犹格之国王一级的事等临世（汇总第 31 条），托管时由规则替主角办 |
 * | 主事空缺 | 同机构品最高的官照办例行事务（不算任命，用户 11-08） |
 * | 告老 | 到 `Regime.RetireAge` 岁、或四维和降到一生最高的 `Regime.RetireAttrShare` 就告老（世界构造第七节的衰老） |
 */
/** 换人当一个官（玩家手动任命，第 5 步 5l） */
enum class EReplaceOfficerResult : uint8
{
	Ok = 0,
	NoOffice,      // 被换的人没有官职
	BadPerson,     // 换上的人不是本国的成年凡人，或是君主，或就是他自己
	NotInCity,     // （保留枚举值，现在不用）
	Num
};

XWCORE_API const TCHAR* GetReplaceOfficerResultName(EReplaceOfficerResult Result);

/** 王任命一个官 */
enum class EAppointOfficeResult : uint8
{
	Ok = 0,
	NoOffice,      // 没有这个官
	Locked,        // 它的机构还没立
	Full,          // 人满了
	BadPerson,     // 不是本国的成年凡人、是王，或已经是这个官
	NotInCapital,  // （保留枚举值，现在不用）
	Num
};

XWCORE_API const TCHAR* GetAppointOfficeResultName(EAppointOfficeResult Result);

/** 文武（`Offices.csv` 的 Line） */
enum class EOfficeLine : uint8
{
	Civil = 0,
	Military,
	Governor,
	Envoy,
	Num
};

XWCORE_API const TCHAR* GetOfficeLineId(EOfficeLine Line);

/** 官职表的一行 */
struct FOfficeDef
{
	FName Id;
	/** 属哪个机构；NAME_None = 不挂机构（武官、总督、使节） */
	FName Institution;
	/** 品：一品最高、数字越小越高；10 = 未入流 */
	int32 Grade = 9;
	bool bJunior = false;
	/** 最多几人；`SeatsPerCity` 每座非首都非封地的城一人；`SeatsPerCiv` 每个认识了、没在打仗的国一人；0 = 不开 */
	int32 Seats = 1;
	bool bHead = false;
	EOfficeLine Line = EOfficeLine::Civil;
	/** 文字表 `Offices.<Id>.Name` */
	FString DisplayName;

	static constexpr int32 SeatsPerCity = -1;
	static constexpr int32 SeatsPerCiv = -2;
};

/** 五等爵（`Peerages.csv`，2.0 落地 B7-5） */
struct FPeerageDef
{
	FName Id;
	int32 Rank = 1;
	float SharePct = 10.0f;
	float ObedienceBonus = 0.0f;
	int32 MaxFiefs = 1;
	float ExecuteRespect = 0.0f;
};

/** 品级俸（`OfficeGrades.csv`，每年） */
struct FOfficeGradeDef
{
	int32 Grade = 0;
	float Gold = 0.0f;
	float Divinity = 0.0f;
};

namespace XWOffices
{
	// --- 表 ---

	XWCORE_API const TArray<FOfficeDef>& GetAll();
	XWCORE_API const FOfficeDef* Find(FName Office);
	XWCORE_API const FOfficeGradeDef* FindGrade(int32 Grade);   // 官俸按品（2.0 落地 B7-6，`XWRevenue::GetSalary` 读）

	// --- 谁当什么 ---

	/** 这个人品最高的官（活着、有国籍）；没有返回 nullptr */
	XWCORE_API const FOfficeDef* GetOffice(const FXWWorld& World, FPersonHandle Person);
	/** 这个人的全部官（兼官），表序 */
	XWCORE_API void GetOffices(const FXWWorld& World, FPersonHandle Person, TArray<const FOfficeDef*>& Out);
	XWCORE_API bool HoldsOffice(const FXWWorld& World, FPersonHandle Person, FName Office);
	/** 他在不在这个机构当官（任一个官） */
	XWCORE_API bool ServesIn(const FXWWorld& World, FPersonHandle Person, FName Institution);
	/** 品 ≤ `Regime.KingGradeLine` 的官（王任免的那几级） */
	XWCORE_API bool IsHighOfficial(const FXWWorld& World, FPersonHandle Person);
	/** 这个文明里现在当某个官的人（活着），名单序 */
	XWCORE_API void GetHolders(const FXWWorld& World, FCivilizationHandle Civ, FName Office, TArray<FPersonHandle>& Out);
	/** 某机构现在办事的人：主事；主事空缺时同机构品最高的官（用户 11-08）；机构没立或没人返回空 */
	XWCORE_API FPersonHandle GetHead(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	/** 这个官在本国最多几人（City、Civ 名额按现在的城、国算） */
	XWCORE_API int32 GetSeatLimit(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& Office);
	/** 这个官在本国开了没有：它的机构立了（不挂机构的一直开着） */
	XWCORE_API bool IsOfficeOpen(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& Office);
	/** 这个官归不归王任免（品 ≤ 线、总督） */
	XWCORE_API bool IsKingLevel(const FOfficeDef& Office);
	/** 使节名额：认识了、没在打仗的国有几个（外交那边登记；官职不回头调外交，2.0 落地 B8-5） */
	using FEnvoySeatCounter = int32 (*)(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API void SetEnvoySeatCounter(FEnvoySeatCounter Counter);
	/** 在任的官（总督不算）还没到成年人的 `Regime.OfficialShare`：补缺、派使节都看这一条 */
	XWCORE_API bool HasOfficialRoom(const FXWWorld& World, FCivilizationHandle Civ);
	/** 圣职：在任的官（总督不算）与上限（成年人 × `Regime.OfficialShare`），同 HasOfficialRoom 的算法（只读，C3 第 14 步教廷页头） */
	XWCORE_API void GetOfficialCount(const FXWWorld& World, FCivilizationHandle Civ, int32& OutUsed, int32& OutCap);
	/** 从本国首都给这个官挑一个人（补缺同一挑法：Picker 对他的看法 + 合不合适；成年凡人、没官、不是王与主角、不管城、没被关、不该告老）；挑不到返回空 */
	XWCORE_API FPersonHandle PickForOffice(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& Office, FPersonHandle Picker);
	/** 王一级的决定现在能不能当场做：别国的王每年当场定；犹格之国要等临世（汇总第 31 条），托管时由规则替主角办 */
	XWCORE_API bool KingDecidesNow(const FXWWorld& World, FCivilizationHandle Civ);

	// --- 任免 ---

	/** 任命一个官（兼官：不撤他原来的）：机构立了、名额没满、本国成年凡人、不是王 */
	XWCORE_API bool Appoint(FXWWorld& World, FPersonHandle Person, FName Office, FName Reason);
	/** 撤掉他的全部官 */
	XWCORE_API void Dismiss(FXWWorld& World, FPersonHandle Person, FName Reason);
	/** 撤掉他的某一个官 */
	XWCORE_API void DismissFrom(FXWWorld& World, FPersonHandle Person, FName Office, FName Reason);
	/** 贬斥（敕令「降职」、准了的弹劾）：撤他品最高的那个官；是总督的连城主之位一起撤 */
	XWCORE_API void Demote(FXWWorld& World, FPersonHandle Person, FName Reason);

	/** 玩家手动任命：New 接过 Old 品最高的那个官（Old 是总督的，New 迁进去当城主） */
	XWCORE_API EReplaceOfficerResult CanReplace(const FXWWorld& World, FPersonHandle Old, FPersonHandle New);
	XWCORE_API EReplaceOfficerResult Replace(FXWWorld& World, FPersonHandle Old, FPersonHandle New);

	/** 王任命一个官（敕令「任命」） */
	XWCORE_API EAppointOfficeResult CanAppointOffice(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office);
	XWCORE_API EAppointOfficeResult AppointOffice(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office);

	// --- 封地（B7-5 换成爵） ---

	/** 敕令「封爵与封地」：王把本国一座城（不是首都、不在封地里）封给本国一个成年人（不是王、还没有封地），他迁进去当城主 */
	/** 分封：这座城封给他。他还没有封地就建一块、他当主城城主；已经有封地、城数没到爵位的上限（`Peerages.csv` 的 MaxFiefs）就并进去，这座城挑他的家臣当城主（袭爵与封地上限，用户 11-11） */
	XWCORE_API bool CanEnfeoffTo(const FXWWorld& World, FCityHandle City, FPersonHandle Lord);
	XWCORE_API bool EnfeoffTo(FXWWorld& World, FCityHandle City, FPersonHandle Lord);
	/** 这座城是不是封地主城：领主城堡只建在这里（楼表 Only = FiefSeat，2.0 落地 B5） */
	XWCORE_API bool IsFiefSeat(const FXWWorld& World, FCityHandle City);
	/** 爵表的一等（1 男 ~ 5 公）；没有返回空 */
	XWCORE_API const FPeerageDef* FindPeerage(int32 Rank);
	/** 他的爵（关系网络计数「PeerRank」，封君 → 他的封地）；有封地没记数的算男爵；没封地 0 */
	XWCORE_API int32 GetPeerRank(const FXWWorld& World, FPersonHandle Person);
	/** 这座城所在封地的封君；不在封地里返回空 */
	XWCORE_API FPersonHandle GetFiefLord(const FXWWorld& World, FCityHandle City);
	/** 他是哪几座城的封地领主（遍历城，不存；C3 第 12 步人物面板「官与爵」） */
	XWCORE_API void GetFiefsOf(const FXWWorld& World, FPersonHandle Lord, TArray<FCityHandle>& Out);
	/** 晋爵 / 削爵（敕令，王下；2.0 落地 B7-5，用户 11-11 定甲）：Delta +1 晋一等（到公为止）、−1 削一等，男爵再削就除爵（封地撤掉）；他得是本国有封地的人 */
	XWCORE_API bool CanChangePeerage(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, int32 Delta);
	/** 世袭（袭爵与封地上限，用户 11-11）：封爵、晋爵时勾上的才世袭；不世袭的封君死了封地就撤 */
	XWCORE_API void SetHereditary(FXWWorld& World, FPersonHandle Lord, bool bHereditary);
	XWCORE_API bool IsHereditary(const FXWWorld& World, FPersonHandle Lord);
	/** 袭爵（袭爵与封地上限，用户 11-11）：Seat 是封君死了、还没人接的封地主城；Heir 是本国成年凡人、自己没封地。爵与世袭随之承袭 */
	XWCORE_API bool CanInheritFief(const FXWWorld& World, FCityHandle Seat, FPersonHandle Heir);
	XWCORE_API bool InheritFief(FXWWorld& World, FCityHandle Seat, FPersonHandle Heir);
	XWCORE_API bool ChangePeerage(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, int32 Delta);

	// --- 内容审核第 1 批（2026-11-12）：改封、没有封地的爵、削过几等 ---

	/** 改封：封君的封地主城换成本国一座王领的城（不是首都、不在封地里），他迁过去当城主，原来的主城回到王领；返回两城一年产出合计之差（新 − 旧）。不能改返回 false */
	XWCORE_API bool CanMoveFief(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Lord, FCityHandle To);
	XWCORE_API bool MoveFief(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Lord, FCityHandle To, float& OutYieldDiff);
	/** 没有封地的爵（追授勾世袭的继承人、削到除爵又复爵的人）：关系网络计数「TitleRank」（人 → 本国）；以后封给他封地时照这一等起 */
	XWCORE_API int32 GetTitleRank(const FXWWorld& World, FPersonHandle Person);
	XWCORE_API void GrantTitle(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, int32 Rank);
	/** 他最高的爵：有封地看封地的爵，否则看没有封地的爵 */
	XWCORE_API int32 GetHighestRank(const FXWWorld& World, FPersonHandle Person);
	/** 削爵记下削了几等（计数「PeerLost」，人 → 本国），复爵最多还到这么多 */
	XWCORE_API int32 GetPeerLost(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);
	/** 恢复爵位一等：有封地晋一等，没有封地记成没有封地的爵；削过的数减一 */
	XWCORE_API bool RestorePeerage(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);
	/** 他的继承人（世袭用）：最年长的成年、活着、本国的子女 */
	XWCORE_API FPersonHandle GetEldestChild(const FXWWorld& World, FPersonHandle Parent, FCivilizationHandle Civ);

	/** 王位怎么接（主信的神的途径表 `Succession`）：Hereditary · Abdication · Election · Divine · Protagonist；没有主神照选举 */
	XWCORE_API FName GetSuccessionRule(const FXWWorld& World, FCivilizationHandle Civ);
	/** 王指定的继承人（世袭用；职守「储君」，一国一位）。别的继承方式指定了也不读 */
	XWCORE_API bool CanNameHeir(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);
	XWCORE_API bool NameHeir(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);

	// --- 每回合、每年 ---

	/** 每回合（立机构之后）：被接替的旧机构的官转到新机构；在任的非首都城主没有总督之职的补上（封君除外）；不再管城的总督撤职 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 每年：告老；补空缺（王一级的由王，其余由内政部；犹格之国王一级的等临世） */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 城要被攻下之前调：管这座城的总督回本国首都、撤职；这座城从封地里拿掉 */
	XWCORE_API void OnCityLost(FXWWorld& World, FCityHandle City);

	/** 当官的人（一人一事：当官就是他今年的工作，不耕地，世界构造第十一节第 4 条）；总督不算（住在他管的城里照旧干活，B7 实现时定） */
	XWCORE_API void GetSeated(const FXWWorld& World, TSet<FPersonHandle>& Out);

	/** 城刚被攻下之后调：封君攻下的城归他的封地 */
	XWCORE_API void OnCityCaptured(FXWWorld& World, FCityHandle City, FPersonHandle Attacker);
}
