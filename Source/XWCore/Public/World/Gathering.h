// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 采集安抚物（M5.1）
 * ============================================================================
 *
 * 【⭐⭐ 安抚物是"搬回来的东西"，不是"接入的状态"】（2026-09-01 用户定）
 *
 *   文明6：改良地块 → 全国永久接入 → 一个布尔值
 *   本作：  有人走过去 → 掷出一件实物 → **背回城市** → 存进城市库存
 *
 *   ⭐ 这条链上**每一节都可能断**，而那正是它值钱的地方：
 *
 *       走过去   路上被杀
 *       拾取     地块在冷却
 *       ⭐ 背回来 **人死在半路，安抚物跟着没了**
 *
 *   ⚠️ 于是「垄断某种安抚物」这个概念不成立了（L0-4 已推翻），
 *      取而代之的是**掐断运输线** —— 门槛低得多，也在玩家能力范围内。
 *
 * 【⭐ 三道门槛】
 *
 *       技能   ⚠️ 要有「采集」技能。与「建造」分开（用户定）
 *       位置   人要**站在那一格上**
 *       冷却   ⚠️ 采完的地块要等 N 回合才再生（用户定：丙）
 *
 * 【⚠️⚠️ 守恒】
 *   掷出来的安抚物凝固了理性，**这份理性要当场从犹格池里扣掉**。
 *   扣不出来（池子空了）就采不到 —— ⭐ 这是设定的必然结果：
 *   世界上已经没有多余的理性可以凝固了。
 * ============================================================================
 */

/** 采集失败的原因 —— ⭐ 每一条都要能说出人话 */
enum class EGatherResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NotOnMap,          // 人不在地图上（还在城里当市民）
	NoResourceHere,    // 这一格没有资源
	NotGatherable,     // 有资源，但不是安抚物采集点
	OnCooldown,        // ⚠️ 采过了，还在冷却
	NotUnlocked,       // ⚠️ 这个**文明**还没研出「采集」（市政树·手工业）
	CarryFull,         // 身上装不下了
	PoolExhausted,     // ⭐ 犹格池里没有理性可凝固了

	Num
};

XWCORE_API const TCHAR* GetGatherResultName(EGatherResult Result);


/** 采集的可调参数。⏳ 全是占位数值 */
struct FGatheringParams
{
	/** ⭐ 采完之后地块要等多少回合才再生（用户定：有冷却） */
	int32 CooldownTurns = 25;

	/** 一个人最多同时背几件安抚物 */
	// ⏳⏳ **2026-09-09 用户定**：3 → **6** —— ⭐「每个单位需要给六个背包储物格」。
	//
	//   ⚠️ 名字里写着「采集」，⭐ 但它其实是**背包格数** ——
	//      `XWItems::GetCapacity(Person)` 用的就是它，⭐⭐ 所以安抚物、
	//      特质（未容纳的）**共用这六格**（用户定：都可以进背包）。
	//   ⚠️⚠️ 而背包格是「一个人能堆多少容量加成」的硬闸 ——
	//      ⭐ 天使之王缺约 45 点容量，一件普通安抚物给 6 点，
	//      ⭐⭐ 三格根本不够；六格 × 更高的单件容量才够得着。
	// 🔗 ⏳「背包」将来该有自己的名字与规则（重量/体积/装备位）——
	//    ⚠️ 现在先精简做：一个数，两类东西共用。
	int32 CarryLimit = 6;

	/**
	 * ⚠️ 「采集」的**解锁 id**（市政树·手工业）。
	 *
	 * ⚠️⚠️ 2026-09-01 用户修订：通用技能是**文明级解锁**，
	 *    不是"这个人会不会"。所以这里是解锁 id，不是技能 id。
	 */
	FName GatherUnlock = TEXT("Gather");
};


namespace XWGather
{
	/** 能不能在这里采 —— ⭐ 失败时说得出**具体**哪一条不满足 */
	XWCORE_API EGatherResult CanGather(FPersonHandle Person, const FXWWorld& World);

	/**
	 * ⭐ 采一次。成功时：
	 *   1. 掷出一件安抚物（品级 + 词条）
	 *   2. ⚠️ 从犹格池里扣掉它凝固的理性
	 *   3. 造进全局道具表，位置记在这个人身上（`FItemLocation::OnPerson`）
	 *   4. 给地块记上冷却
	 */
	XWCORE_API EGatherResult Gather(FPersonHandle Person, FXWWorld& World);

	/**
	 * ⭐ 把身上背的安抚物卸进城市库存。
	 *
	 * ⚠️ 人必须**在这座城的领土内**。
	 * @return 卸下了几件
	 */
	XWCORE_API int32 DepositTo(FPersonHandle Person, FCityHandle City, FXWWorld& World);

}
