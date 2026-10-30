// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/RegimeTypes.h"

class FXWWorld;
struct FBuildingDef;

/**
 * ============================================================================
 * 政体的职位（主从三级；第 5 步 5f，2026-10-21 用户定；系统卡 LAND.Governor 王与城主、LAND.Government 政体）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 三级 | 一级一国一人（君主，关系网络的职守「君主」）；二级是一级的直属；三级是某位一级或二级各自的下属，每位上级最多几人看职位表 |
 * | 怎么存 | 二、三级：关系网络组织关系「职位种类 → 本国政体的组织」（种类 Id 就是职位 Id）；三级另有身份「侍奉」（下属 → 上级） |
 * | 城主 | 是交给某人的差事（职守「城主」）；一座城的政体加成看当城主那人的职位 |
 * | 加成 | 职位表的 `Effects`：城的条目给他办事的城（管城的 = 他管的城，三级 = 上级管的城），人的条目给他自己；每条按 `~四维` 乘他那一项；换政体冷却里停掉 |
 */
/** 换人当二、三级职位（玩家手动任命，第 5 步 5l） */
enum class EReplaceOfficerResult : uint8
{
	Ok = 0,
	NoOffice,      // 被换的人没有二、三级职位
	BadPerson,     // 换上的人不是本国的成年凡人，或是君主，或就是他自己
	NotInCity,     // 三级只能从上级所在的城里挑
	Num
};

XWCORE_API const TCHAR* GetReplaceOfficerResultName(EReplaceOfficerResult Result);

/** 王点名近臣、监察（第一版落地 L3d-3） */
enum class EAppointOfficeResult : uint8
{
	Ok = 0,
	NoOffice,      // 现在的政体没有这个王点名的职位
	Locked,        // 解锁它的星还没点亮
	Full,          // 人满了
	BadPerson,     // 不是本国的成年凡人、是王，或已经是这个职位
	NotInCapital,  // 近臣只能是首都里的人
	Num
};

XWCORE_API const TCHAR* GetAppointOfficeResultName(EAppointOfficeResult Result);

namespace XWOffices
{
	/** 王位没人接（没有储君、本国没有成年子女与兄弟姐妹）时找别国的联姻血脉（外交的盟约登记，职位不回头调它，第一版落地 L7a）；找到的人已入了这一国的籍 */
	using FForeignHeirPicker = FPersonHandle (*)(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle OldKing);
	XWCORE_API void SetForeignHeirPicker(FForeignHeirPicker Picker);
}

namespace XWOffices
{
	/** 这个人现在的职位（只认现在的政体；君主是一级）；没有返回 nullptr */
	XWCORE_API const FRegimeOfficeDef* GetOffice(const FXWWorld& World, FPersonHandle Person);

	/** 三级的上级；不是三级返回空 */
	XWCORE_API FPersonHandle GetSuperior(const FXWWorld& World, FPersonHandle Person);

	/** 某人的三级下属（活着、同一文明、本国现在政体的职位），名单序 */
	XWCORE_API void GetSubordinates(const FXWWorld& World, FPersonHandle Superior, TArray<FPersonHandle>& Out);

	/** 这个文明里现在当某个二、三级职位的人，名单序 */
	XWCORE_API void GetHolders(const FXWWorld& World, FCivilizationHandle Civ, FName Office, TArray<FPersonHandle>& Out);

	/**
	 * 任命现在政体的一个二、三级职位：撤掉他原来的职位；三级要给上级（上级要是那几种职位之一，人数没满）。
	 * 失败（不是现在政体的职位、没有组织、上级不对或满了）返回 false
	 */
	XWCORE_API bool Appoint(FXWWorld& World, FPersonHandle Person, FName Office, FPersonHandle Superior, FName Reason);

	/**
	 * 玩家手动任命（5l，用户定不设限制）：New 接过 Old 的二、三级职位——同一个上级；二级的下属、诸侯国一起交给他；
	 * Old 管着城的，New 迁进去当城主。Old 撤职留在城里。三级只能从上级所在的城里挑
	 */
	XWCORE_API EReplaceOfficerResult CanReplace(const FXWWorld& World, FPersonHandle Old, FPersonHandle New);
	XWCORE_API EReplaceOfficerResult Replace(FXWWorld& World, FPersonHandle Old, FPersonHandle New);

	// --- 职能（第一版落地 L3d-3）---

	/** 他现在的职位有没有这种职能（Governor / General / Envoy / Intimate / Censor / Advisor / Council） */
	XWCORE_API bool HasFunction(const FXWWorld& World, FPersonHandle Person, FName Function);

	/** 这个职位在本国开了没有（解锁它的星点亮了；没写解锁的一直开着） */
	XWCORE_API bool IsOfficeOpen(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeOfficeDef& Office);

	/** 王点名近臣、监察：政体有这个王点名的职位、解锁了、没满，他是本国成年凡人（近臣要在首都） */
	XWCORE_API EAppointOfficeResult CanAppointOffice(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office);
	XWCORE_API EAppointOfficeResult AppointOffice(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office);

	/** 敕令「分封」（第一版落地 L3d-2）：封建政体下，王点名把本国一座城（不是首都、不在诸侯国里）封给本国一个成年人（不是王、还没有诸侯国），建诸侯国、他迁进去当城主 */
	XWCORE_API bool CanEnfeoffTo(const FXWWorld& World, FCityHandle City, FPersonHandle Lord);
	XWCORE_API bool EnfeoffTo(FXWWorld& World, FCityHandle City, FPersonHandle Lord);

	/** 立储（第一版落地 L3d-5，用户定 N4 甲）：王立本国一个成年人为储君（一国一位，前任撤掉）；各政体有储君先由储君接位 */
	XWCORE_API bool CanNameHeir(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);
	XWCORE_API bool NameHeir(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);

	/** 撤掉他的二、三级职位（含侍奉关系） */
	XWCORE_API void Dismiss(FXWWorld& World, FPersonHandle Person, FName Reason);
	/** 贬斥（敕令「贬斥」、准了的弹劾）：撤职位；长老、元老、家主这几种管城的一并撤城主之位，城里按政体重新挑（L9c 朝政节奏） */
	XWCORE_API void Demote(FXWWorld& World, FPersonHandle Person, FName Reason);

	/** 一座城的某个效果里，职位给的那一份（点数；只给照料里「政体」一项分开显示，合计照常读骨架） */
	XWCORE_API float GetSeatEffect(FCityHandle City, FName Effect, const FXWWorld& World);

	// --- 产生方式（5g，远古两个政体；古典的 5i）---

	/**
	 * 每回合（补城主之后）：城主的职位对上——长老议事制的城主没有长老职位就补上；禅让制首都以外的城由君王派武将或谋臣去当城主
	 * （攻下的、从别的政体换过来的都算，原来的城主留在城里当普通人）；不再管城的武将、谋臣撤职
	 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 每年年头：禅让制定储君、到岁数让位；三级按上级补满 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 城要被攻下之前调：管这座城的武将、谋臣回本国首都，不跟着城走（二级撤职）；这座城从诸侯国里拿掉（5g、5i） */
	XWCORE_API void OnCityLost(FXWWorld& World, FCityHandle City);

	/** 专属格的楼能不能在这座城建（5h、5i）：政体格要本国现在是那个政体；领地格还要这座城是领地的主城（城主是诸侯王或贵族家主）；宗教格 5j 前不能建；不是专属格的一律可以 */
	XWCORE_API bool AllowsSlotBuilding(const FXWWorld& World, FCityHandle City, const FBuildingDef& Def);

	/** 世袭贵族制：派去建城的人从这座城家主的成年子女里挑（建好后他当新城的家主，5i 用户定）；不是世袭贵族制或没有合适的返回空 */
	XWCORE_API FPersonHandle PickSettler(const FXWWorld& World, FCityHandle From);

	/** 城刚被攻下之后调：封建里诸侯王（或他的武将谋臣）攻下的城归他的诸侯国（5i） */
	XWCORE_API void OnCityCaptured(FXWWorld& World, FCityHandle City, FPersonHandle Attacker);
}
