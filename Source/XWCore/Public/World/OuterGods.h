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
};




/** 外层外的外神在地上怎么祸害（`OuterGodsBeyond.csv` 的 Harm；2.0 落地 B9-3） */
enum class EOuterHarm : uint8
{
	Disaster = 0,   // 唤醒灾害（格赫罗斯）
	Burn,           // 绿焰烧城：毁楼、死人（图尔兹查）
	Spawn,          // 不断生怪物（撒托古亚、乌波-萨斯拉、阿布霍斯）
	Madness,        // 看见真相发疯：城的民心落到最低一档（道罗斯）

	Num
};

XWCORE_API const TCHAR* GetOuterHarmId(EOuterHarm Harm);

/** 外层外的外神一行（`OuterGodsBeyond.csv`；2.0 落地 B9-3） */
struct FOuterGodDef
{
	FName Id;
	EOuterHarm Harm = EOuterHarm::Spawn;
	int32 Radius = 4;
	int32 PerYear = 2;
	FName SpawnSpecies;
	/** 神战里的强度，单位「一位天使」 */
	float Strength = 5.0f;
	/** 落地前几年开始有征兆；0 = `OuterGods.OmenYearsDefault` */
	int32 OmenYears = 0;
	/** 神战星空那一层里它是哪一行怪物（B9-5） */
	FName Unit;
};

/** 外层外的外神（`Params.csv` 的 OuterGods 段；2.0 落地 B9） */
struct FOuterArrivalParams
{
	/** 造神时的神性 = 强度 × 这个数（强度 5 = 旧日中档 6300） */
	float DivinityPerStrength = 1260.0f;
	/** 外层开口后每隔几年来一位（第一位在开口那年 + 这个数；B9-4） */
	int32 ArriveEveryYears = 25;
	/** 表里没写 OmenYears 时，落地前几年有征兆 */
	int32 OmenYearsDefault = 10;
	/** 落点：随机一块陆地，离所有首都至少几格（汇总第 35 条） */
	int32 LandMinCapitalDistance = 8;
	/** 落点离树根至少几格（树根上是亚当的囚笼） */
	int32 LandMinTreeDistance = 8;
	/** 6 位来完、莎布还在就再来一批：每多一批强度乘这么多百分点（汇总第 38 条） */
	float RoundStrengthPct = 120.0f;
	/** 绿焰：被烧的城每年毁几栋楼（降一级，一级的拆掉；宫殿不烧） */
	int32 BurnBuildingsPerYear = 1;
	/** 绿焰：被烧的城每年死几成凡人（百分数） */
	float BurnDeathPct = 10.0f;
	/** 看见真相发疯：城里每个人自己的「恐惧」加多少（民心落到最低一档） */
	float MadnessTerror = 100.0f;
	/** 降临的旧日：落在它文明首都几格内（首都没了落在它文明的哪座城旁，没城随机落；B9-2） */
	int32 OldOneDescendNearCapital = 3;
	/** 降临的旧日每年祸害：几格以内、几座城（唤醒灾害；自定，B9 总结写明） */
	int32 OldOneHarmRadius = 4;
	int32 OldOneHarmPerYear = 2;
	/** 神战打死的外神坠落成一座新的天然神迹（汇总第 37 条；1 = 是） */
	int32 CorpseBecomesWonder = 1;
};

/** 外神排队来（存档一段 `OuterArrivals`；2.0 落地 B9-4） */
struct FOuterArrivals
{
	/** 下一位落地的年（回合）；外层还没开口 = INDEX_NONE */
	int32 NextTurn = INDEX_NONE;
	/** 下一位是谁（征兆读它） */
	FGodHandle Next;
	/** 第几批 */
	int32 Round = 1;
	/** 这一位的征兆记过编年史了 */
	bool bOmenNoted = false;
	/** 这一位落在哪一格：征兆开始那年就挑好（C3-9，用户 11-12 定：征兆画在落地格上），落地时用它；还没到征兆 = INDEX_NONE */
	int32 NextTile = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FOuterArrivals& S)
	{
		Ar << S.NextTurn;
		Ar << S.Next;
		Ar << S.Round;
		Ar << S.bOmenNoted;
		Ar << S.NextTile;   // 199（C3-9）
		return Ar;
	}
};

namespace XWOuterGods
{
	/** 外层外的外神表（`OuterGodsBeyond.csv`） */
	XWCORE_API const TArray<FOuterGodDef>& GetBeyondDefs();
	XWCORE_API const FOuterGodDef* FindBeyondDef(FName Id);

	/**
	 * 每回合（一年）：外层开口后排队来（2.0 落地 B9-4）——按星空谱离原点由近到远，每隔 `ArriveEveryYears` 年落一位到随机一块陆地
	 * （离首都、离树根各几格，外神随机流）；落地前 `OmenYears` 年记一条征兆；6 位轮完再来一批，强度上浮。返回这一年落地了几位
	 */
	XWCORE_API int32 TickArrivals(FXWWorld& World);

	/** 每回合（一年）：在地上的外神（含降临的旧日）祸害周围的城（B9-4） */
	XWCORE_API void TickHarm(FXWWorld& World);

	/** 让一位在场外的外层外外神现在就落地（排队到了；场景也走这里）。@return 落在哪一格，落不了 INDEX_NONE */
	XWCORE_API int32 Land(FXWWorld& World, FGodHandle God, int32 PreferredTile = INDEX_NONE);

	/** 征兆期间（征兆记过、还没落地）下一位外神要落的那一格，渲染器在那里画征兆（C3-9）；不在征兆期间返回 INDEX_NONE */
	XWCORE_API int32 GetOmenTile(const FXWWorld& World);

	/**
	 * ⭐⭐ 屏障这一回合要不要撤（M6.6-R）。
	 *
	 * ⚠️ 措辞是**撤去**不是破碎 —— 这是犹格的主动决策（用户定：堵不如疏）。
	 *
	 * @return 这一回合撤了没有
	 */
	XWCORE_API bool TickBarrier(FXWWorld& World);


	/** 内层还挡着吗 —— 挡着的时候到达的外神一律进 `Star`（落不了地） */
	XWCORE_API bool IsBarrierUp(const FXWWorld& World);

	/** 撤屏障：内层撤去、外层开口；bBoth = 两层一起撤（犹格失智）。编年史「屏障撤去」 */
	XWCORE_API void LiftBarriers(FXWWorld& World, EBarrierLiftReason Reason, bool bBoth);

	/** 世界尽头（2.0 落地 B0-5、B0-7）：犹格的理性低于理智线 → 失智，两层屏障一起撤、结局 `YogMadness`；同时活在地上的外神到 `Reason.WakeCount` 位 → 结局 `AzathothWakes`。每回合在同步犹格理性之后 */
	XWCORE_API void TickEndings(FXWWorld& World);

	/** 同时活在地上的外神有几位（在地上、没陨落、不是古神） */
	XWCORE_API int32 CountAwakeOnEarth(const FXWWorld& World);
	/** 同一个判定的名单（只读，C3 第 9 步页头外神格的悬停） */
	XWCORE_API void GetAwakeOnEarth(const FXWWorld& World, TArray<FGodHandle>& Out);






}
