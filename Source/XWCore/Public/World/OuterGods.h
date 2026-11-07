// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/GodTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 外神逼近与降临（L1-4 / L5-3，M6.6）
 * ============================================================================
 *
 * 【⭐⭐ 这一步真正的形状：**降临不是终点，是一场谈判的开始**】
 *
 *   2026-09-05 用户定的流程：
 *
 * ```
 * 场外逼近  →  到达
 *           →  ⭐⭐ 犹格出面**交涉**
 *               ├─ 谈成 → ⭐ 挂在天空，以**星辰**寄居 → ⚠️ 响动打折
 *               │         → 被信仰 → 清醒度追上 → 古神 → ⭐ 行走于大地
 *               └─ 谈崩 → ⚠️ 直接落地，⭐ 响动全额 → 只能动手
 * ```
 *
 * 【⭐ 「减少响动」给了交涉一个**硬理由**】
 *
 *   不是"和平比较好"，是**它站在地上就一直在吵**。
 *   ⭐ 谈成 = 把它请到天上去 = 立刻降水位。
 *   ⚠️ 没有这一条的话，交涉只是一句设定；有了它，交涉是一个**数值决策**。
 *
 * 【⚠️⚠️ 驱逐 / 消灭 / 拦截是**随实力解锁的三档**，不是三个并列选项】
 *
 * ```
 * 准神 0 位   →  ⚠️ **只能驱逐**
 * 准神 ≥ 2    →  ⭐ 可以**消灭**（落地之后）
 * 准神 ≥ 3    →  ⭐⭐ 可以**拦截**（还在场外时，在地球外解决）
 * ```
 *
 *   ⭐⭐ 前期「只能驱逐、次数有限、还造响动、⚠️ 而且它还会回来」——
 *      **这意味着前期放进来的外神几乎赶不走，你只能想办法谈。**
 *
 * 【⚠️ 逼近**不另造距离**】
 *
 *   M6.1 明确钉过：星空谱就是「地图之外」，
 *   「离我们多远」与「还有多久到」是同一个量。
 *   ⭐ 于是逼近落地成**星图坐标朝原点（犹格）移动** ——
 *      ⚠️ 另开一个 `ApproachProgress` 的话，它与星图距离迟早会对不上，
 *         而对不上的症状是"星图上明明很远，它却到了"。
 * ============================================================================
 */

/**
 * ⭐⭐ **犹格的屏障**（M6.6-R，2026-09-05 用户新设定）。
 *
 * > 用户原话：「让尤格索托斯用神力来建立个屏障吧，**把外神阻拦在天空**，
 * >   算是新手保护期」
 * > 「**不是顶开的，是尤格撤去了屏障**，因为有了更好的应对方式，**堵不如疏**」
 *
 * 【⭐⭐ 「撤去」不是「破碎」】
 *
 *   ⚠️ 这是犹格的一次**主动决策**，不是被外力打垮 ——
 *   ⭐ 措辞要一致，`Lift` 不是 `Break`；日志里也写「撤去」。
 *
 *   ⭐ 而它正好把世界观文档那句「**犹格默许**极少数外神降临地球」机制化了：
 *      **撤屏障就是"默许"。**
 *
 * 【⭐ 屏障立着的时候】
 *
 * ```
 * 到达的外神  →  ⚠️ 落不了地，一律强制进 `Star`（挂天上）
 *             →  ⭐ **不走交涉**
 * ```
 *
 *   ⭐⭐ 这顺带解决了一个实测出来的问题：刚到的外神清醒度**恒为 0**
 *      （从没人信过它），占位判定算出来只有 20% 成功率 ——
 *      ⚠️ 八成降临都会谈崩，诺登斯那份"善意"根本没机会体现。
 *      ⭐ 屏障期不谈判，这个问题在前期自动消失；
 *         撤屏障之后神已经被信仰过、有理性了，比值不再恒为 0。
 *
 * 【⚠️⚠️ 为什么必须有兜底时代】
 *
 *   主触发是「首位古神诞生」（用户定：这时地面扛得住了 ——
 *   犹格 + 古神 + 即将到来的准神）。
 *
 *   ⚠️ 但只认这一条的话：一局里要是没有任何神被养到古神，
 *      **屏障永不撤、外神永远进不来** —— ⭐ 局面卡死，
 *      而且**不会报任何错**，看上去只是"这一局很太平"。
 */
struct FYogBarrier
{
	/** 内层还立着吗（2.0 落地 B0-6：两层屏障；内层挡着外神落地，到 `Reason.InnerBarrierLiftYear` 年撤去） */
	bool bActive = true;

	/** 内层撤过了（撤了就不会再立） */
	bool bLifted = false;

	/** 内层哪一回合撤的（-1 = 还没撤） */
	int32 LiftedTurn = -1;

	/** 外层：开了一道口（内层撤的那一刻同时开；外神一个个从这里进来，B9） */
	bool bOuterOpen = false;

	/** 外层整个撤了（只有犹格失智才会） */
	bool bOuterLifted = false;

	void Reset()
	{
		bActive = true;
		bLifted = false;
		LiftedTurn = -1;
		bOuterOpen = false;
		bOuterLifted = false;
	}

	friend FArchive& operator<<(FArchive& Ar, FYogBarrier& Barrier)
	{
		Ar << Barrier.bActive;
		Ar << Barrier.bLifted;
		Ar << Barrier.LiftedTurn;
		Ar << Barrier.bOuterOpen;
		Ar << Barrier.bOuterLifted;

		return Ar;
	}
};

/** ⭐ 屏障为什么被撤 —— ⚠️ 面板要看得出是哪一条触发的 */
enum class EBarrierLiftReason : uint8
{
	/** 还没撤 */
	None = 0,

	/** 到时间：第 `Reason.InnerBarrierLiftYear` 年内层撤去、外层开口（2.0 落地 B0-6；原「首位准神诞生」删了：主角开局就是准神） */
	Time,

	/** 犹格失智：两层一起撤（B0-5） */
	YogMadness,

	Num
};

XWCORE_API const TCHAR* GetBarrierLiftReasonName(EBarrierLiftReason Reason);
XWCORE_API const TCHAR* GetBarrierLiftReasonId(EBarrierLiftReason Reason);   // 英文 Id（日志用，日语版 T-5d）



/** ⏳ 外神逼近与降临的可调参数 —— 全是占位数值 */
struct FOuterGodParams
{
	// --- 逼近 -----------------------------------------------------------

	/** ⭐ 星图距离小于它就算**到达** */
	float ArrivalDistance = 25.0f;

	/** 每回合朝原点走多远（⏳ 占位） */
	float BaseApproachPerTurn = 0.6f;


	/** ⭐ 场外外神开局撒在这个距离区间里（⏳ 占位；⚠️ 每局随机 → 到达顺序不同） */
	float OffstageMinStartDistance = 140.0f;
	float OffstageMaxStartDistance = 320.0f;

	/**
	 * ⭐⭐ **开场几位刻意近一些**（M6.6-R，2026-09-05 用户定）。
	 *
	 * > 用户原话：「开场来的几个会比较接近（**避免开局只有一个文明**）」
	 *
	 * ⚠️ 谁进这一档是**随机抽**的，不是按内容表顺序 ——
	 *    ⭐ 按顺序的话每局最先到的都是同一位神，
	 *       那正是 M6.1 判过死刑的「星图退化成背景图」。
	 */
	int32 NearBandCount = 3;
	float NearBandMinDistance = 30.0f;
	float NearBandMaxDistance = 70.0f;

	/** ⚠️ 被驱逐后被推回到多远 —— ⭐ 它**会回来** */
	float BanishDistance = 200.0f;


	// --- 动手 -----------------------------------------------------------

	/** ⭐⭐ 要几位准神才能在**地球外拦截**（⏳ 占位） */
	int32 QuasiGodsToIntercept = 3;

	// --- ⭐⭐ 呓语（XY-4 / XY-5，2026-09-21 用户定）---------------------

	/**
	 * ⭐ **核心区半径** —— 投影格 + 周围一圈 = 7 格。
	 *
	 * ⚠️ 用户原话就是「**一个六边形包括他的周围一圈**」，所以是 1。
	 *    ⭐ 留成参数而不是写死 1：⏳ 以后可能有"更强的神核心更大"。
	 */
	int32 WhisperCoreRadius = 1;

	/**
	 * ⭐⭐ 呓语区比核心区**再大几环**（用户 2026-09-21 定：**3**）。
	 *
	 * ```
	 * 总半径 = WhisperCoreRadius + WhisperExtraRings = 4
	 * 覆盖   = 1 + 3×4×5 = **61 格**（⚠️ 含水域，不查通行）
	 * ```
	 *
	 * 【⚠️⚠️ 调大它要连带想到两件事】
	 *
	 *   ① ⭐ 不重叠的最小间距是 `2 × 总半径 + 1`，
	 *      ⚠️ 半径 4 时是 9（图上放得下 ~22 位，只需要 8 位，很宽裕）；
	 *      ⚠️⚠️ 半径 8 时是 17，**只放得下 ~6 位** —— ⭐ 会开始出现
	 *      「找不到不重叠落点」的神。
	 *
	 *   ② ⭐⭐ 罩住多少人要按**陆地**算，不是按总格数：
	 *      全图陆地 30%、开局 50 人 → **14.4 格陆地 / 人**。
	 *      ⭐ 选址优先陆地，所以 61 格几乎全是陆地 → 约 **4.2 人**。
	 */
	int32 WhisperExtraRings = 3;

	/**
	 * ⭐⭐ 选址的「陆地够多」容差（旧 H-91，2026-09-21 用户定「离已有的神远一点」）。
	 *
	 * ```
	 * 陆地数 ≥ 最优候选 × 这个比例   →  都算「够好」
	 * 在「够好」里挑**离已有投影最远**的
	 * ```
	 *
	 * ⚠️⚠️ 为什么不是「陆地数相同时再比距离」（字面的「之后加一条」）：
	 *    ⭐ 圈内陆地数是 0~61 的整数，两个候选**恰好相等**极少 ——
	 *    ⚠️ 那样写，次级键几乎**永远不生效**，XY-4 实测里那三位
	 *    挤在 y=35 一行、间距恰好 9 的神会照样挤着。
	 *
	 * ⭐ 调到 1.0 就退化回「只看陆地」；调低则越来越偏向「分散」。
	 */
	float ProjectionLandTolerance = 0.8f;
};




/**
 * ⭐ 动手方式 —— ⚠️ 它们**不是并列的**，是随实力解锁的两档。
 *
 * ⚠️⚠️ **没有「杀死一位神」这一档** —— ⏳ 神会死，但会是另一套设计。🔗 已关的挂起
 */
enum class EExpulsion : uint8
{
	/** ⭐ 驱逐：推回场外。⚠️ 要花犹格之力，⚠️⚠️ 而且它会回来 */
	Banish = 0,

	/** ⭐⭐ 拦截：还在场外时就在地球外解决 */
	Intercept,

	Num
};


/** ⚠️ 失败要说清楚是**哪一种**失败 —— ⭐ 一个 false 说明不了任何事 */
enum class EExpulsionResult : uint8
{
	Done = 0,

	/** ⚠️ 没有这位神 */
	NoSuchGod,

	/** 打神挂起（Q-044：以后做星空地图，照地面战斗准则）—— 拦截现在不开打 */
	Suspended,

	/** ⚠️ 实力不够 —— ⭐ 准神数量没到门槛 */
	NotUnlocked,

	/** ⚠️ 它现在不在能被这么处置的位置上（比如对场外的神用"消灭"） */
	WrongPresence,

	/** ⚠️ 没带人去 —— ⭐ 消灭与拦截**要真打一场**（M7.5） */
	NoAttackers,

	/** ⚠️⚠️ **打输了** —— ⭐ 神还站在那儿（M7.5） */
	AttackFailed,


	Num
};



namespace XWOuterGods
{
	/**
	 * ⭐⭐ 一回合的逼近结算：场外的神朝原点走，走到了就降临。
	 *
	 * ⚠️ 复用**星图距离**（M6.1）—— 没有第二套距离。
	 * @return 这一回合有几位神**降临**了
	 */
	XWCORE_API int32 TickApproach(FXWWorld& World);

	/**
	 * ⭐⭐ 屏障这一回合要不要撤（M6.6-R）。
	 *
	 * ⚠️ 措辞是**撤去**不是破碎 —— 这是犹格的主动决策（用户定：堵不如疏）。
	 *
	 * @return 这一回合撤了没有
	 */
	XWCORE_API bool TickBarrier(FXWWorld& World);

	/** 让一位场外的神降临：挂到天上（`Star`）并投影；交涉 2026-11-07 删（D1-3）。@return 这一回合是否真的到了 */
	XWCORE_API bool Arrive(FGodHandle God, FXWWorld& World);

	/** 内层还挡着吗 —— 挡着的时候到达的外神一律进 `Star`（落不了地） */
	XWCORE_API bool IsBarrierUp(const FXWWorld& World);

	/** 撤屏障：内层撤去、外层开口；bBoth = 两层一起撤（犹格失智）。编年史「屏障撤去」 */
	XWCORE_API void LiftBarriers(FXWWorld& World, EBarrierLiftReason Reason, bool bBoth);

	/** 世界尽头（2.0 落地 B0-5、B0-7）：犹格的理性低于理智线 → 失智，两层屏障一起撤、结局 `YogMadness`；同时活在地上的外神到 `Reason.WakeCount` 位 → 结局 `AzathothWakes`。每回合在同步犹格理性之后 */
	XWCORE_API void TickEndings(FXWWorld& World);

	/** 同时活在地上的外神有几位（在地上、没陨落、不是古神） */
	XWCORE_API int32 CountAwakeOnEarth(const FXWWorld& World);




	// --- ⭐⭐ 呓语（XY-4 / XY-5）------------------------------------------

	/** ⭐ 呓语的总半径 = 核心半径 + 扩的环数 */
	XWCORE_API int32 GetWhisperRadius(const FOuterGodParams& Params);

	/** 按地图放大后的半径：基础半径 × √k，四舍五入，不小于基础半径（2026-10-07）。选投影点时按它隔开 */
	XWCORE_API int32 GetScaledWhisperRadius(const FXWWorld& World);

	/**
	 * 这一局实际用的呓语半径：放大后的半径，但放大到快和别的神的圈重叠为止（用户 2026-10-07 定乙：
	 * 不超过 (已投影的神之间最近距离 − 1) ÷ 2）；不小于基础半径
	 */
	XWCORE_API int32 GetWhisperRadius(const FXWWorld& World);

	/**
	 * ⭐⭐ 给一位刚到的神**挑一块投影地**（XY-4）。
	 *
	 * ```
	 * 硬条件   与**所有已投影的神**距离 ≥ 2 × 半径 + 1   ⭐ 不重叠
	 * 排序键   呓语区内**陆地格数**最多                  ⭐ 用户定"优先陆地多"
	 * 平手     取下标小的                                ⭐ 确定性
	 * ```
	 *
	 * ⚠️⚠️ 陆地是**排序键不是过滤器**。⭐ 用户说的是「**优先**陆地多」——
	 *    写成过滤器的话，地形不好时会"一个候选都找不到"，
	 *    ⭐⭐ 而那是个**假的失败**：明明有地方可落，只是没有完美的地方。
	 *
	 * ⚠️ 呓语**含水域**（用户明说「包括水」），所以陆地只影响**选址**，
	 *    ⭐ 不影响范围本身 —— 圈是照直径画的，不绕开海。
	 *
	 * @param Self ⚠️ 判重叠时要**排除它自己**（它可能已经有投影了）
	 * @return 选中的地块；⚠️ `INDEX_NONE` = **找不到不重叠的落点**
	 */
	XWCORE_API int32 ChooseProjectionTile(const FXWWorld& World, FGodHandle Self);

	/**
	 * ⭐ 让一位**在天上**的神挑地投影（已经有投影就什么都不做）。
	 *
	 * ⚠️ 找不到不重叠的落点会**打 Warning**并留空 —— ⭐ 静默的话，
	 *    「这位神永远没人信」与「它还没到」长得一模一样。
	 *
	 * ⭐ 两个调用方：外神降临（`Arrive`），以及真开局给犹格投影（旧 H-93）。
	 *
	 * @return 投上了没有
	 */
	XWCORE_API bool ProjectGod(FGodHandle God, FXWWorld& World);


	/** 一回合的呓语（第一版落地 L5c）：圈里无归属的凡人对这位外神信仰度 +，封顶 30，不改信。返回这回合加了几个人 */
	XWCORE_API int32 TickWhisper(FXWWorld& World);

	/** ⭐ 场上现在有几位准神 —— 三档解锁看它 */
	XWCORE_API int32 CountQuasiGods(const FXWWorld& World);

	/** ⭐ 这种动手方式现在解锁了吗（⚠️ 只看实力，不看具体那位神） */
	XWCORE_API bool IsUnlocked(EExpulsion Kind, const FXWWorld& World);

	/**
	 * ⭐⭐ 对一位外神动手。
	 *
	 * ⚠️ 驱逐会**花掉一次犹格之力**并**产生响动**；
	 *    ⭐⭐ 而且它只是被推回场外 —— **它会回来**。
	 *
	 * ⭐⭐ **拦截要真打一场**（M7.5，2026-09-07）——
	 *    ⚠️⚠️ 在此之前它是**假的**：直接置为陨落，⭐ 一场仗都不用打。
	 *
	 * ```
	 * 拦截 Intercept  ⭐⭐ **抽象战**（用户定：甲）—— 地球外没有格子，
	 *                    ⚠️ 所以造一个**临时的场外替身**（Phantom），打完就撤。
	 *                    ⭐ 它不落地、不占格，打完就撤
	 * ```
	 *
	 * ⭐ 打赢了 → **弑神者 = 打出最后一击的那个人**（用户认可）——
	 *    ⚠️ 那 1/3 神性第一次真的发得出去（`ReleaseOnFall` 的 `Slayer` 参数
	 *       从 M6.7 起就留着，⭐ 而**没有任何生产代码传过它**）。
	 *
	 * @param Attackers ⚠️ 消灭 / 拦截**必须**带人；⭐ 驱逐不用。
	 */
	XWCORE_API EExpulsionResult Expel(FGodHandle God, EExpulsion Kind, FXWWorld& World,
		const TArray<FPersonHandle>& Attackers = TArray<FPersonHandle>());

}
