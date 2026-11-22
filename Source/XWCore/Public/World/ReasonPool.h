// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/PersonTypes.h"

class FCityRegistry;
class FEntityRegistry;
class FGodRegistry;
class FItemRegistry;
class FXWWorld;

/**
 * ============================================================================
 * FReasonPool —— 犹格·索托斯的理性储备
 * ============================================================================
 *
 * 【设定】
 *   理性自犹格分化给亚当，再由亚当分化给人类，
 *   随人类的繁衍与文明的扩张不断稀释扩散，再在古神的神躯内重聚。
 *
 *   **理性的总量是守恒的。**
 *
 * 【账目】
 *
 *     全局池 = 理性总量
 *            − Σ 所有活人当前持有的理性
 *            − Σ 所有绑定在神性上的理性
 *
 *   ⭐ 这就是「文明越繁盛，犹格越疯」的全部机制。
 *      不需要额外的惩罚规则 —— **活人越多，犹格残余的理性越少**，就这么直接。
 *
 *   而且它是**双向**的：人死了，账就还回去了。
 *   于是「献祭一个人 = 强制让他的理性回归犹格」有了精确的数值含义，
 *   玩家的核心循环第一次落在了机制上，而不是靠文本渲染。
 *
 * 【池空之后】
 *   人再也无法恢复理性 —— 犹格疯到极点，人类承载不住任何神性了。
 *   这是一条自然浮现的死亡螺旋，不是硬塞的失败条件。
 * ============================================================================
 */
class XWCORE_API FReasonPool
{
public:
	/** 按理性总量初始化。开局时全部在犹格手里 */
	void Initialize(float InTotalReason);

	/** 理性总量（守恒，永不改变） */
	float GetTotalReason() const { return static_cast<float>(TotalReason); }

	/** 犹格此刻还剩多少 */
	float GetAvailable() const { return static_cast<float>(Available); }

	/**
	 * 从池中取走理性。
	 * @return 实际取到多少 —— **池不够时只给剩下的那些**，不会透支。
	 *   给的是 float 能精确表示的数，池子按同一个数扣（2026-10-05：原先按 double 扣、给出去时再转 float，零头从账上消失）
	 */
	float Withdraw(float Amount);

	/** 把理性还给犹格（人死、失控外泄、献祭） */
	void Deposit(float Amount);

	/** 同上，按 double 还（拆开的两份里回池的那份：盒子 − 给神的，float 装不下零头） */
	void DepositExact(double Amount);

	/**
	 * 往一个存理性的 float 字段（人的理性容量、道具凝固的理性）里加 Amount（负数 = 扣）。
	 * 字段取不超过精确结果的最大 float，舍入差额（≥ 0）退回池子——float 加减会丢末位，直接 `+=` 那一点就从账上消失了（2026-10-05）。
	 * Amount 从哪来、扣掉的去哪，调用方照旧自己管（比如扣容量后再 `Deposit` 那一份）
	 */
	void MoveIntoField(float& Field, double Amount);

	/**
	 * 守恒审计：|池中可用 + 所有被持有的 − 总量|，正常应恒为 0。
	 * 被持有的三类：活人的理性容量（`ReasonCapacity`）、道具里凝固的理性（全局道具表）、犹格以外的神持有的理性（`FGod::Reason`，灵魂上天与陨落分化都会给神加）。
	 * Gods、Items 没有注册表时显式传 nullptr（刻意不给默认值，漏传会静默漏算）。
	 */
	float AuditConservation(const FEntityRegistry& Entities, const FGodRegistry* Gods, const FItemRegistry* Items) const;


	friend FArchive& operator<<(FArchive& Ar, FReasonPool& Pool)
	{
		Ar << Pool.TotalReason;
		Ar << Pool.Available;
		return Ar;
	}

private:
	// ⚠️ 用 double 而不是 float：这是**全局守恒量**，每回合被取走/归还几十次。
	//    float 在 5000 量级上每次运算就带 3e-4 的舍入，300 回合累积到 0.01。
	//    公开接口仍是 float（调用方都用 float），只有存储和审计走 double。
	double TotalReason = 0.0;
	double Available = 0.0;
};


/** 理性池（参数表 Reason 段，2026-10-30 用户定） */
struct FReasonPoolParams
{
	/** 理性总量（开局全在犹格池里） */
	float Total = 2000000.0f;
	/** 人死了理性进主信的神的比例（灵魂上天，其余回犹格池）；主信犹格、没有主信、神已陨落的全额回池；献上不打折 */
	float SoulToGodShare = 0.5f;
	/** 理智线：神的理性到这里就有理智（旧日成古神；犹格低于它就失智），所有神一样（2026-11-07 用户定，暂定 1 万） */
	float SanityLine = 100000.0f;
	/** 内层屏障第几年撤去、外层开一道口（2.0 落地 B0-6，世界构造第四节第二轮；回合 = 年，占位 1000） */
	int32 InnerBarrierLiftYear = 600;
	/** 同时活在地上的外神（不算古神、陨落的）到这么多位，阿撒托斯苏醒，一局结束（B0-7） */
	int32 WakeCount = 4;
};


namespace XWReason
{
	/**
	 * ⭐⭐ **把这个人的理性容量从犹格池里划走**（2026-09-19 新模型）。
	 *
	 * ```
	 * 出生时一次性划走，人死了整份归还。⚠️ 中间不增不减。
	 * ```
	 *
	 * ⚠️⚠️ **池子给不出那么多时，盒子就只有那么大** —— ⭐ 不透支。
	 *    ⭐⭐ 于是「文明越繁盛，犹格越疯」第一次有了直接的机制形态：
	 *       人越多，池子越干，⚠️ 后来出生的人盒子越小、越接不住神性。
	 *
	 * ⚠️ 调用方必须在**人已经进了世界之后**调它（在那之前划账没有归还路径）。
	 *
	 * @return 实际划到的容量（= 调用后的 `Person.ReasonCapacity`）
	 */
	XWCORE_API float DrawCapacityFromPool(FPerson& Person, FReasonPool& Pool);

	// ⚠️⚠️ 2026-09-22：`ReplenishFromPool` **删除**（零调用方）。
	//
	//   ⭐ 它是旧模型的填池函数 —— ⚠️ 2026-09-19 之后理性不再"恢复"：
	//      出生时一次划走（`DrawCapacityFromPool`），中间不增不减。
	//   ⭐⭐ 它的 `ExtraCapacity` 参数（安抚物给的理性容量加成）一并没了 ——
	//      ⚠️ 而且**从来没有任何调用方传过它**，默认值 0 一路到底。

	/**
	 * 一个人死了 / 献祭了 —— 他持有与绑定的理性**全部回归犹格**。
	 *
	 * ⚠️ 必须在把人从注册表里移除**之前**调用，否则那份理性就永远丢了，
	 *    守恒会悄悄破掉。
	 */
	XWCORE_API void ReturnAllReason(FPerson& Person, FReasonPool& Pool, float* ToGodReason = nullptr, float ToGodShare = 1.0f);   // ToGodReason：有主信的神时交给那位神的理性（第一版落地 L5a-1），空 = 回池；ToGodShare：交给神的比例，其余回池（灵魂上天；献上传 1）

	/**
	 * ⭐⭐⭐ 把犹格的 `FGod::Reason` 同步成**理性池余额**（2026-09-20）。
	 *
	 * > 用户：「尤格的理性要**远超神性**要不他很容易就疯了」
	 *
	 * 【⚠️⚠️ 为什么非同步不可】
	 *
	 *   ⭐ 有没有理智看理性到没到理智线（`FGod::IsLucid`，2026-11-07 起），
	 *      而犹格的 `Reason` 原来一直写死是 0，读数就错了。
	 *
	 * 【⭐ 为什么是同步，不是特判】
	 *
	 *   ⭐⭐ 「犹格的理性**就是池子**」这句话本来只写在注释里 ——
	 *      ⚠️ 让字段真的等于池子，读它的地方**一处都不用特判**。
	 *   ⚠️ 不会双重记账：`FReasonPool::Audit` **本来就跳过犹格**
	 *      （`ReasonPool.cpp`，理由就是这一条）。
	 *
	 * 【⭐⭐ 一条设定就此变成真机制】
	 *
	 *   `ReasonPool.h` 开头写着「文明越繁盛，犹格越疯」——
	 *   ⭐ 现在它有数了：人越多、池子划走得越多，余额跌破理智线
	 *      （`Reason.SanityLine`）犹格就失智。
	 *
	 *   ⚠️ 池子总量读参数表 `Reason.Total`，不按需要自动扩容 ——
	 *      自动扩容会把上面这条设定**掐死**（永远疯不了）。
	 */
	XWCORE_API void SyncPlayerGodReason(FXWWorld& World);
}
