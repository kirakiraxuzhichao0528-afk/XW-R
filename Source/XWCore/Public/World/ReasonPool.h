// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/PersonTypes.h"

class FCityRegistry;
class FEntityRegistry;
class FGodRegistry;
class FItemRegistry;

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

	/** 已被人类占用的比例 [0,1]。越高犹格越疯 */
	float GetDrainedRatio() const
	{
		return TotalReason > 0.0 ? static_cast<float>(1.0 - Available / TotalReason) : 0.0f;
	}

	/**
	 * 从池中取走理性。
	 * @return 实际取到多少 —— **池不够时只给剩下的那些**，不会透支
	 */
	float Withdraw(float Amount);

	/** 把理性还给犹格（人死、失控外泄、献祭） */
	void Deposit(float Amount);

	/**
	 * 守恒审计：|池中可用 + 所有被持有的 − 总量|，正常应恒为 0。
	 *
	 * "被持有的"包括四类：
	 *   · 活人当前的理性
	 *   · 绑定在神性上的理性
	 *   · ⭐ **凝固在安抚物里的理性**（随身携带的 + 城市库存的）
	 *   · ⭐⭐ **神持有的理性**（M6.2-3 起）
	 *
	 * ⚠️⚠️ 最后一类：神身上可能有理性（`FGod::Reason`）——
	 *    ⭐ 账本漏掉这一栏的话，症状看上去会像是"承载算错了"，
	 *       其实是**账本少了一栏**。
	 *    ⚠️ 目前**没有任何东西给神加理性**（🔗 H-5），
	 *       ⭐ 但陨落分化出的新神会继承一笔，所以这一栏仍要数。
	 *
	 * @param Cities 没有城市注册表时显式传 nullptr。
	 *        ⚠️ **刻意不给默认值**：漏传它会静默地漏算城市库存里的理性，
	 *           表现为"守恒莫名其妙差了几点"。这个坑已经咬过一次，
	 *           所以强制每个调用点显式表态。
	 * @param Gods 没有神注册表时显式传 nullptr。⚠️ 同上，也不给默认值。
	 */
	/**
	 * ⚠️ @param Items ⭐⭐ **全局道具表**（M7.6）—— 没有就显式传 nullptr。
	 *
	 *   ⚠️⚠️ 道具里凝固的理性同样占着犹格的池子。⭐ M7.6 之前这一份是靠
	 *      **手工枚举每一个容器**算出来的，⚠️ 而漏掉一处不报错 ——
	 *      ⭐⭐ 实测后果：一个人带着安抚物死掉，守恒误差 0 → 50。
	 */
	float AuditConservation(const FEntityRegistry& Entities,
		const FCityRegistry* Cities, const FGodRegistry* Gods,
		const FItemRegistry* Items = nullptr) const;

	/**
	 * ⭐ 守恒审计该用多大的容差。
	 *
	 * ⚠️ **不要用固定的绝对值。** 池子每回合被取走/归还几十次，
	 *    每次都带一点浮点舍入。误差随**总量**和**回合数**一起长 ——
	 *    实测 300 回合、总量 5000 时漂到 0.0105，相对量 2.09e-06。
	 *
	 *    写死 0.01 的话，等世界大一倍或跑久一点就会误报"守恒被破坏"，
	 *    而那时人会先去找根本不存在的漏账。
	 *
	 *    所以容差按总量取比例。**真正的漏账是按游戏量级（整点）跳的**，
	 *    永远远大于这条线，不会被它盖住。
	 */
	float GetConservationTolerance() const
	{
		return FMath::Max(0.01f, static_cast<float>(TotalReason) * 1e-4f);
	}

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


/**
 * 理性天赋的生成参数。
 *
 * ⚠️⚠️ **数值全是占位的。** 真实的天赋分布待设计 ——
 *    它直接决定"多稀有的人才配承载神性"，是核心平衡参数之一。
 */
struct FReasonTraitParams
{
	/** 理性容量的取值范围 */
	// ⏳⏳ **2026-09-08 调参**（用户要求：先把神性与理性提上去，
	//    ⭐ 好让天使之王出得来、猎神打得动）。
	//
	//   ⚠️⚠️ 改之前：3 ~ 12 —— ⭐ 而晋升要求是
	//      圣徒 25 理性｜天使 50｜天使之王 100。
	//      ⭐⭐ **12 < 25：一个凡人在数学上永远当不上圣徒**，
	//         除非带安抚物（`EItemEffect::ReasonCapacity`）把容量顶上去。
	//
	//   ⚠️ 而长跑里写着「AI 还不会主动派人采集安抚物」——
	//      ⭐ 那是 M8.4 的欠账，也是当初列的「卡住靶子 3/3/3 的主嫌」。
	//
	//   ⭐ 所以这次先把**天赋容量**抬上去。
	//      ⚠️ 安抚物那条路仍然成立 —— ⭐ 它从「唯一出路」变成「锦上添花」，
	//      🔗 M8.4 接上采集之后，这两个数应当再回调一次。
	// ⏳⏳ **2026-09-08 回调**（M8.4-6：回调到「不带安抚物就当不上天使之王」）。
	//
	//   ⚠️⚠️ 之前一路抬到 500 —— ⭐ 那是**绕过安抚物**的补偿（AI 当时不会采集）。
	//   ⭐⭐ M8.4 把采集接上了，⚠️ 并补上了那条断掉的最后一环
	//      （安抚物给的容量加成**以前没有任何地方读**）。
	//
	//   ⭐ 结论：**靠天赋绝无可能**够到天使之王要的容量，
	//      ⭐⭐ 必须靠安抚物把容量堆上去。
	float MinCapacity = 5.0f;
	//   ⚠️⚠️ **当年那几次抬档的算术已作废** —— ⭐ 它算的是
	//      「承载 N 神性要 N×1.25 理性」那一套，⚠️ 而 2026-09-19 语义反转后
	//      理性是盒子、不再被烧，门槛也换成了神性阶梯。
	//      ⏳ 这两个数**没有按新尺子重新标定过**。🔗 H-59。
	float MaxCapacity = 90.0f;   // ⏳ M8.4-6 回调：500 → 90（⭐ 见下）

	/**
	 * 容量分布的偏斜。>1 时低天赋的人更多 ——
	 * 高理性者应当是稀缺的，否则"谁值得培养"就不成其为决策。
	 *
	 * ⏳⏳ **2026-09-08 试过 1.3，⚠️ 又改回 2.0** ——
	 *   ⭐ 1.3 让高天赋者不再稀缺，⚠️⚠️ 当场撞红两条**设计护栏**：
	 *   ①「高天赋者应少于两成」②「加压长跑里必须真的发生过失控」
	 *   ⭐⭐ 两条都拦得对：⚠️ 稀缺与失控是这个世界的**题目本身**，不该被调没。
	 */
	float CapacitySkew = 2.0f;

	/**
	 * 恢复速度相对容量的比例范围。
	 *
	 * ⏳⏳ **2026-09-09 调参**：0.08–0.25 → **0.15–0.40**。
	 *
	 *   ⚠️⚠️ 当年的卡点是**恢复速度**而不是容量：⭐ 理性要先流过这个人，
	 *      而流量由恢复速度决定 —— 容量再大也没用。
	 *      ⚠️ **那套算术已作废**（理性不再被烧、门槛换成神性阶梯）。🔗 H-59。
	 * ⚠️ 比例是**相对容量**的，⭐ 所以高天赋者仍然快得多，稀缺没被调没。
	 */
	float MinRecoveryRatio = 0.15f;
	float MaxRecoveryRatio = 0.40f;

	/** 新生儿是否一出生就装满理性池 */
	bool bBornWithFullPool = true;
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

	// 🗑️ 待删（2026-09-19 重构）—— 理性天赋现在由**人物模板**滚
	//    （`XWPersonTemplates::Roll`），⭐ 而恢复速度这个概念已经没有了。
	/** 🗑️ 滚一份理性天赋，写进 Person。已废弃 */
	XWCORE_API void RollReasonTraits(FPerson& Person, FRandomStream& Stream,
		const FReasonTraitParams& Params);

	// 🗑️ 待删（2026-09-19 重构）—— ⚠️ 理性不再"恢复"：
	//    ⭐ 出生时一次划走（`DrawCapacityFromPool`），中间不增不减。
	//    ⚠️ 每回合那次调用已经摘掉了。
	/**
	 * 🗑️ 让一个人从全局池里把理性池填到容量上限。已废弃。
	 *
	 * @return 实际汲取到多少
	 */
	/**
	 * @param ExtraCapacity ⭐⭐ 安抚物给的**理性容量加成**（M8.4）。
	 *
	 * ⚠️⚠️ 在 M8.4 之前这条链的最后一环是断的：
	 *    `GetEffectiveReasonCapacity` 定义了、⭐ 生产代码一次都没调过 ——
	 *    ⚠️ 采了、带在身上、加成算出来了，⭐⭐ 而真正卡住上限的这里**不读它**。
	 */
	XWCORE_API float ReplenishFromPool(FPerson& Person, FReasonPool& Pool,
		float MaxAmount, float ExtraCapacity = 0.0f);

	/**
	 * 一个人死了 / 献祭了 —— 他持有与绑定的理性**全部回归犹格**。
	 *
	 * ⚠️ 必须在把人从注册表里移除**之前**调用，否则那份理性就永远丢了，
	 *    守恒会悄悄破掉。
	 */
	XWCORE_API void ReturnAllReason(FPerson& Person, FReasonPool& Pool);
}
