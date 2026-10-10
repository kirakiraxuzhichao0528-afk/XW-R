// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/ThresholdAccumulator.h"

class FXWWorld;

/**
 * ============================================================================
 * 响动 Clamor（L1-4，M6.4）
 * ============================================================================
 *
 * ⭐⭐ **本作最核心的原创机制**，第一等公民的全局资源，与地图、回合同级。
 *
 * 【⭐ 它是一个可涨可落的**水位**，不是只增的进度条】
 *
 *   ⚠️⚠️ 苏醒**不是累积总量触发**，是「**持续**高过阈值一段时间」触发（L1-4）。
 *   ⭐ 这个区别很大：只增的进度条里，玩家做什么都只是推迟；
 *      而水位模型里，**把水位压下去是一个真实可行的目标**。
 *
 * 【⚠️⚠️ 但它**回不到 0**】（2026-09-04 用户定：甲）
 *
 * ```
 * 地板 = 历史最高水位 × FloorRatio
 * ```
 *
 *   ⭐⭐ **吵过就再也静不下来。** 你能压下去，但压不回从前 ——
 *      于是每一次"暂时的放纵"都在**永久地抬高你的下限**。
 *
 * 【⭐ 两种作用方式，别只做后一种】
 *
 * ```
 * ① 持续压力   水位每高一点，世界就坏一点点 —— 没有门槛，平时一直在压着
 * ② 阈值事件   越过某条线并持续够久才触发大事
 * ```
 *
 *   ⚠️ 只做 ② 的话，玩家会从"没事"直接跳到"完蛋"，
 *   ⭐ 中间那段"眼看着世界慢慢变糟"就没了 —— 而那才是这个机制的实际体感。
 *
 * 【⭐ 来源分解不是可选项】
 *
 *   L1-4：「玩家能看出**是谁在吵醒祂**，从而有针对性地介入」。
 *   ⚠️ 没有分解，响动就只是一个**没法应对**的数字 ——
 *      玩家知道自己要死了，却不知道该拦谁。
 * ============================================================================
 */

/**
 * ⭐ 响动的来源。⚠️ 有几项现在**恒为 0**，因为那些动作还不存在 ——
 *    ⭐ 留在枚举里是为了 M6.4 之后接上时有位置，且面板会把它们列出来
 *       （⚠️ 一个读 0 的来源摆在面板上，比它根本不存在要好：
 *          前者是"还没接"，后者是"没人记得有这回事"）。
 */
enum class EClamorSource : uint8
{
	// ⚠️ 2026-09-26：「神迹设施」一项随旧神迹设施删除（存档随之变）

	/** ⭐ 神的存在本身：神越多、古神越多，水位越高 */
	Pantheon = 0,

	/** ⭐ 失控者 —— 系统 B 已经在跑 */
	Rogue,

	/** ⭐ 准神（M6.5 接上） */
	QuasiGods,

	/** ⏳ 旧日下的任务 —— ⚠️ **现在恒为 0**，任务系统 M11 */
	OracleTasks,

	/**
	 * ⭐⭐ 动用神力 —— **准神展开神话形态**（M6.5 接上）。
	 *
	 * ⏳ 古神动用神力也走这一项，⚠️ 但那个动作还不存在。
	 */
	GodPower,

	/** ⏳ 献祭 —— ⚠️ **现在恒为 0**，M11 */
	Sacrifice,

	/** 剧情的后果「加响动」（玩家介入 A-3g）：流量，同打架那份，攒在 `PendingStoryClamor` 上、结算时取走 */
	Story,

	/** 主角（门之钥）动用能力、从门后归来（玩家介入 C-1c）：流量，攒在 `PendingProtagonistClamor` 上 */
	Protagonist,

	Num
};

XWCORE_API const TCHAR* GetClamorSourceName(EClamorSource Source);

/** ⚠️ 这个来源现在真的会产生响动吗 —— ⭐ 面板据此标出"还没接" */
XWCORE_API bool IsClamorSourceLive(EClamorSource Source);


/** 响动的可调参数。⏳ 全是占位数值 */
struct FClamorParams
{
	/** ⭐ 越过它就开始积累"苏醒风险"（⏳ 占位） */
	float Threshold = 100.0f;

	/** ⚠️ 每回合自然回落多少 —— ⭐ 有回落，"压下去"才是可行的目标 */
	float DecayPerTurn = 3.0f;

	/**
	 * ⭐⭐ **地板比例**：水位再低也不会低于「历史最高 × 这个比例」
	 * （⏳ 占位 0.4，2026-09-04 用户定：甲）。
	 *
	 * ⚠️ 这就是「可以降低，但**永远回不到 0**」的落点 ——
	 *    ⭐ 吵过就再也静不下来。
	 */
	float FloorRatio = 0.4f;

	/** ⭐ 越过阈值**连续**多少回合才发苏醒信号（⚠️ 不是累积总量） */
	int32 SustainedTurnsToSignal = 10;

	// --- 各来源的系数（⏳ 全是占位）---------------------------------

	/** 每位**活着的**神 → 多少响动 */
	float PerLivingGod = 0.4f;

	/** ⭐ 古神额外加多少 —— 它行走于大地，比沉睡的旧日吵得多 */
	float PerElderGod = 2.0f;

	/**
	 * ⚠️⚠️ **拒绝交涉、落地行走**的外神额外加多少（⏳ 占位，M6.6）。
	 *
	 * ⭐ 谈崩是要付账的 —— ⚠️ 没有这一项的话，
	 *    「谈成」与「谈崩」在响动上只差一个 `StarClamorRatio` 的折扣，
	 *    ⭐ 而那不足以让玩家觉得交涉值得费劲。
	 */
	float PerDefiantGod = 3.0f;

	/** 每个失控者 → 多少响动 */
	float PerRogue = 1.0f;

	/** ⭐ 每位准神 → 多少响动（M6.5 起真的有人当） */
	float PerQuasiGod = 3.0f;

	/**
	 * ⭐⭐ 响动压低忠诚度的强度（⏳ 占位）。
	 *
	 * > L1-4：「末日的低语让所有人都不安」
	 *
	 * ⚠️ 这是 M5.4 留下的四个钩子之一 —— ⭐ 在 M6.4 之前它**恒为 0**。
	 *
	 * ⚠️⚠️ **是负数** —— 忠诚度那份账里负数才是压力
	 *    （对照 `FLoyaltyParams::MadnessPerRogue = -2.0f`）。
	 *    ⭐ 写成正数会变成"响动让人更忠诚"，而那**不会报错**。
	 */
	float LoyaltyPressurePerThreshold = -6.0f;
};


/** ⭐ 响动的当前状态 */
struct FClamor
{
	/**
	 * ⭐⭐ 水位本体 —— **复用 `FThresholdAccumulator`**（L1-4 明确要求）。
	 *
	 * ⚠️ 「超过阈值 → 累积风险 → 概率性触发崩坏」这个形状，
	 *    在响动与神性载荷两处**长得一模一样** ——
	 *    ⭐ 各写一套的话，两边的手感会慢慢飘开，而没人会发现。
	 */
	FThresholdAccumulator Level;

	/** ⭐ 来源分解 —— ⚠️ 没有它，响动就是个没法应对的数字 */
	float BySource[(int32)EClamorSource::Num] = {};

	/** ⚠️ 历史最高水位 —— ⭐ 地板由它算出来 */
	float PeakLevel = 0.0f;

	/** ⚠️ 已经**连续**越过阈值多少回合（不是累计） */
	int32 SustainedTurns = 0;

	/** ⭐ 这一回合是不是发出了苏醒信号 */
	bool bAwakeningSignal = false;

	float GetLevel() const { return Level.Value; }

	/** ⭐⭐ 地板：吵过就再也静不下来 */
	float GetFloor(const FClamorParams& Params) const
	{
		return PeakLevel * FMath::Clamp(Params.FloorRatio, 0.0f, 1.0f);
	}

	void Reset()
	{
		Level.Reset();
		for (float& Value : BySource) { Value = 0.0f; }
		PeakLevel = 0.0f;
		SustainedTurns = 0;
		bAwakeningSignal = false;
	}

	friend FArchive& operator<<(FArchive& Ar, FClamor& Clamor)
	{
		Ar << Clamor.Level;
		for (float& Value : Clamor.BySource) { Ar << Value; }
		Ar << Clamor.PeakLevel;
		Ar << Clamor.SustainedTurns;
		Ar << Clamor.bAwakeningSignal;
		return Ar;
	}
};


namespace XWClamor
{
	/**
	 * ⭐⭐ 一回合的响动结算（在 `GlobalResolution` 阶段）。
	 *
	 * ⚠️⚠️ 那个阶段此前**没有任何生产代码订阅** ——
	 *    而它的注释写的正是「② 全局结算：**响动累积** → 灾害判定 → 外神逼近」。
	 *
	 * 顺序：**重算各来源 → 汇总 → 回落 → 夹地板 → 判持续越界**
	 * ⚠️ 回落要在汇总**之后**：否则这一回合刚产生的响动会先被削一刀。
	 */
	XWCORE_API void TickClamor(FXWWorld& World);

	/** ⭐ 响动此刻给所有城施加多少忠诚度压力（M5.4 那条钩子） */
	XWCORE_API float GetLoyaltyPressure(const FXWWorld& World);
}
