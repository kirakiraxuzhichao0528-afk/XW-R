// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

// ⭐ `EOracleDisposition` / `FGod` 都在这儿 —— 神谕的产物要带上任务性质
#include "Entity/GodTypes.h"

class FXWWorld;
struct FGod;
struct FRandomStream;

/**
 * ============================================================================
 * 神的状态机 + 特质分化 + 神谕（M6.2）
 * ============================================================================
 *
 * 【⭐ 状态机】
 *
 *     清醒度 = 理性 / 神性，映射到**九档**（与九个时代同刻度）
 *
 *     档 0–7  旧日 Outer  ──（比值追平 1.0）──→  档 8  ⭐ 古神 Elder
 *          ↑                                            │
 *          └──── ⚠️⚠️ 退下来 = **自爆** ────────────────┘
 *                （永不再成古神 + 死亡倒计时 → 陨落 Fallen）
 *
 *   ⚠️ 神的实体**不重建**，只是状态在演进（L5-3）。
 *   ⚠️⚠️ **没有「有限理性」这个中间档位**（2026-09-04 用户更正）——
 *      ⭐ 它原本只是描述用语；细粒度全在九档上。
 *
 * 【⭐⭐ 特质：旧日 → 古神时分化出来】（2026-09-01 用户补充）
 *
 *   ⚠️⚠️ **没有古神就没有天使之王** —— 天使之王必须容纳特质，
 *      而特质只在这一刻产生。
 *
 *   ⭐ 特质**有限**，于是有「抢夺特质」；
 *      能容纳本途径的、也能容纳**相邻途径**的，于是有「转途径」。
 *
 * 【⭐⭐ 古神行走于大地】
 *
 *   落地上古神就是一个 `FPerson`，`Rank = ESequenceRank::God` ——
 *   ⭐ **复用统一的人实体**（架构原则 6）。它能走、能被看见、能被杀。
 *
 *   ⚠️⚠️ 「动用神力被禁止」不是一条 if 判断，是**代价**：
 *      它会往响动里灌一大笔（⏳ M6.4 接上）。
 *      ⭐ **禁令不是规则写死的，是代价写死的。**
 *
 * 【⭐⭐ 神谕 ≠ 对话（M6.2-4，用户定）】
 *
 *   神谕 = 下给**整个文明**的任务；对话 = **个人**的闲聊。
 *   ⚠️⚠️ **旧日和古神降神谕都要付代价**；免费的是**闲聊**，且只有古神会聊。
 *
 * 【⭐⭐ 神谕要付代价才能说话】
 *
 *     ⚠️ 消耗**倾听者的理性**
 *     ⚠️ 有时还要消耗**安抚物**
 *     ⚠️ 需要**献祭窗口**
 *
 *   ⭐ 这让 L5-3 的「神的理性程度 = 语言能力」**从叙事变成了机制**：
 *      旧日不是"台词写得少"，而是**每说一句话都要有人付出理性**。
 *
 *   ⚠️⚠️ 而这笔理性直接进犹格的守恒账本 ——
 *      ⭐ **听神说话本身就在把这个世界推向疯狂。**
 * ============================================================================
 */

// ⭐ 从神身上分化出来的**特质**是**道具**：`FItemInstance`（Category = "Trait"）——
//    ⭐⭐ 查询走 `XWItems::IsTrait` / `GetTraitsOf` / `GetLooseTraits`。


/** 降神谕失败的原因 —— ⭐ 每一条都要说得出人话 */
enum class EOracleResult : uint8
{
	Ok = 0,
	InvalidGod,
	InvalidListener,
	GodFallen,           // ⚠️ 陨落的神不说话
	NoSacrificeWindow,   // ⏳ 不在献祭窗口里
	NotEnoughReason,     // ⚠️ 倾听者的理性不够付
	NeedsAppeasement,    // ⚠️ 这一次还要一件安抚物
	NotElder,            // ⚠️ 旧日**说不出人话** —— 只有古神能对话
	NoCivilization,      // ⚠️ 神谕是下给文明的，无主之神没有对象

	Num
};

XWCORE_API const TCHAR* GetOracleResultName(EOracleResult Result);


/**
 * ⭐⭐ 一次神谕的产物（M6.2-4，2026-09-04 用户定）。
 *
 * ⚠️⚠️ **神谕是下给整个文明的任务**，对话才是个人的闲聊：
 *
 * | | ⭐ 神谕 | 对话 |
 * | --- | --- | --- |
 * | 对象 | ⭐⭐ **整个文明** | 个人 |
 * | 性质 | ⭐⭐ **任务** | 闲聊 |
 * | 代价 | 献祭窗口 + 倾听者理性 ×1.25 + 每 N 次一件安抚物 | ⭐ 免费 |
 * | 谁能做 | 旧日 / 古神 —— ⚠️ **都要付** | ⭐ 只有古神 |
 *
 * ⏳ **任务载荷是占位的** —— 真正的任务系统在 M11。
 *    ⭐ 这里只带住「下给谁」「什么性质」，那两样是任务系统接得上的最小接口。
 */
struct FOracleOutcome
{
	EOracleResult Result = EOracleResult::Num;

	/** 神说了什么 —— ⭐ 按**清醒度档位**取不同来源（五阶） */
	FString Text;

	/** ⭐⭐ 这道神谕下给**哪个文明** —— 神谕是文明级的 */
	FCivilizationHandle TargetCivilization;

	/**
	 * ⭐⭐ 这道神谕**是什么性质的任务**（原始 / 收敛 / 权衡）。
	 *
	 * ⚠️ 由神的**清醒度档位**决定，每三档一变（对标三个时代）——
	 *    ⭐ 一位旧日会催你去讨伐、扩张、献祭生命，
	 *       **而它不在乎这些响动会不会把阿撒托斯吵醒**。
	 */
	EOracleDisposition Disposition = EOracleDisposition::Primal;

	/** ⏳ 占位：这次任务的一句话描述。真任务系统在 M11 */
	FString TaskBrief;

	bool IsOk() const { return Result == EOracleResult::Ok; }
};


/** 神的状态机与神谕的可调参数。⏳ 全是占位数值 */
struct FDivineStateParams
{
	// ⚠️⚠️ **2026-09-04（M6.2-2）删掉了两个固定阈值**：
	//
	//     ~~LucidThreshold = 150~~      ~~ElderThreshold = 300~~
	//
	//   ⭐ 状态现在由**清醒度档位**决定（`FGod::GetLucidityTier()`）——
	//      用户定：「神应该在**理性等于神性**的时候成为古神」，
	//      也就是比值 1.0 = 档 8。
	//
	//   ⚠️ 固定阈值与浮动比值**不能并存**：留着它们，
	//      神性一涨，两把尺子就会给出互相矛盾的答案，
	//      ⭐ 而那种矛盾**不会报错**，只会让状态莫名其妙地跳。

	// ⚠️⚠️ **没有"理性掉到某条线就陨落"这回事**（用户定）——
	//    ⭐ 理性是**被驯化的程度**，不是生命值。

	/**
	 * ⏳ **自爆后还能活几回合**（2026-09-04 用户定：跌回旧日 = 自爆 + 死亡倒计时）。
	 *
	 * ⚠️ 占位 20 —— ⭐ 数字是我拟的，规则是用户定的。
	 *    ⏳ 真正的长度要等「同归于尽」那个事件（M11）配平时一起定：
	 *       ⚠️ 太短就来不及做任何事，太长就不像自爆。
	 */
	int32 BurnoutCountdownTurns = 20;

	/**
	 * ⭐ 一位神晋升古神时分化出几份特质。
	 *
	 * ⏳ 占位 **1**（2026-09-04 用户改：2 → 1）——
	 * ⭐ 于是「天使之王上限 = 已成为古神的神的数量」是**精确的 1 : 1**。
	 */
	int32 TraitsPerGod = 1;

	// --- 神谕（⚠️⚠️ 旧日**和古神**都要付这些）-----------------------

	/**
	 * ⭐ 一次神谕**用来倾听**的那部分理性（M6.2-4）。
	 *
	 * ⚠️⚠️ 倾听者实际付的是 **1.25 倍**（用户定：与承载神性同一个比例）：
	 *
	 * ```
	 * 倾听者付 1.25 × OracleReasonCost
	 *          ├─ 1.00 ×  用来倾听  → ⭐ 回犹格的池子
	 *          └─ 0.25 ×  ⭐ 流向神明 —— 让神拥有理性
	 * ```
	 *
	 * ⭐⭐ 于是**听神说话本身就在驯化它** —— 与信徒承载神性是同一条管子。
	 */
	float OracleReasonCost = 8.0f;

	/** ⚠️ 每隔几次神谕，还要额外消耗一件安抚物 */
	int32 OracleAppeasementEvery = 3;

	/**
	 * ⏳⏳ **占位的献祭窗口**：每隔几回合开一次。
	 *
	 * ⚠️⚠️ 这是**占位**（2026-09-01 用户定）——
	 *    真正的献祭系统在 M11。
	 *    ⭐ 在这里标明，是为了 M11 开工时有人知道该替换掉它；
	 *       不标的话它会安安静静地一直留着。
	 */
	int32 SacrificeWindowEvery = 20;

	/** ⭐ 古神动用神力时往响动里灌多少。⏳ M6.4 接上 */
	float GodPowerClamor = 50.0f;
};


namespace XWDivineState
{
	/** ⏳ 现在是不是献祭窗口（**占位**，M11 换成真的） */
	XWCORE_API bool IsSacrificeWindow(const FXWWorld& World);

	/**
	 * ⭐⭐ 每回合推进所有神的状态。
	 *
	 * @return 这一回合有几位神的状态变了
	 */
	XWCORE_API int32 TickGodStates(FXWWorld& World);

	/**
	 * ⭐⭐ 让一位神晋升到古神，并**分化出特质**。
	 *
	 * ⚠️ 同时把它变成**地图上的常驻单位**（`Rank = God` 的 `FPerson`）。
	 * @return 分化出了几份特质
	 */
	XWCORE_API int32 AscendToElder(FGodHandle God, FXWWorld& World);

	/**
	 * ⭐⭐ 降一道**神谕** —— 下给整个文明的**任务**（M6.2-4）。
	 *
	 * ⚠️⚠️ **旧日和古神都要付代价**（2026-09-04 用户更正）：
	 *    献祭窗口 + 倾听者理性 ×1.25 + 每 N 次一件安抚物。
	 *    ⭐ 我先前实现成"古神免费"是错的 —— 免费的是**闲聊**，不是神谕。
	 *
	 * ⭐ 那 1.25 里：1 份回犹格的池子，0.25 份**流向这位神** ——
	 *    ⚠️⚠️ 于是**听神说话本身就在驯化它**，也在把世界推向疯狂。
	 */
	XWCORE_API FOracleOutcome SpeakOracle(FGodHandle God, FPersonHandle Listener,
		FXWWorld& World);

	/**
	 * ⭐ 跟神**闲聊** —— 个人的，免费的（M6.2-4）。
	 *
	 * ⚠️⚠️ **只有古神能对话。** 旧日不是"台词写得少"，是**它说不出人话** ——
	 *    ⭐ 对旧日调这个会返回 `NotElder`，而不是给你一句疯话。
	 *       给疯话的话，「理性程度 = 语言能力」那条设计就被悄悄抹平了。
	 *
	 * ⭐ 不需要献祭窗口，也不用谁付理性 —— 古神**就在那儿**。
	 */
	XWCORE_API EOracleResult Converse(FGodHandle God, FPersonHandle Listener,
		FXWWorld& World, FString& OutText);

	/**
	 * ⭐ 这位神此刻会说出什么样的话。
	 *
	 * ⚠️ 疯话库是**固定台词**，不需要 LLM ——
	 *    ⭐ 这正是「理性程度 = 语言能力」那条设计省下的推理预算。
	 */
	XWCORE_API FString GetGodUtterance(const FGod& God, FRandomStream& Stream);

	/** ⭐ 这份特质还没人要吗 —— 给「抢夺特质」用 */
	XWCORE_API void GetAvailableTraits(const FXWWorld& World,
		TArray<FItemHandle>& OutTraits);
}
