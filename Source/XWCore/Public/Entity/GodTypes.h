// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/PersonTypes.h"

// ⭐ 战法的效果指令表（阶段 7b-3）
#include "Entity/SkillOps.h"

// ⭐ 特色区域要说清楚它**替换哪个标准区域**（M6.3-2b）
#include "Entity/DistrictTypes.h"

// ⭐ 神的清醒度档位数 **等于时代数** —— 同刻度对照（M6.2-2）。
//    ⚠️ 这个 include 就是那条设计的落地形态：
//       档位数不是另写一个 9，而是**引用时代的档数**，
//       ⭐ 于是将来时代增减时，两把尺子不会悄悄错开。
#include "Progress/EraTypes.h"

/**
 * ============================================================================
 * 神（设计文档 L1-0，M6.1）
 * ============================================================================
 *
 * 【⭐⭐ 神是**一等实体**，不是文明的一个字段】
 *
 *     神      = 持久实体，独立于文明存在
 *     文明    = 可生可灭的容器
 *     绑定    = 任一时刻 1:1，但神可以「无主」一段时间
 *
 *   ⚠️ 这条不落地的话，「文明灭亡 → 神无主 → 新文明重新信奉它」
 *      整条循环都不成立 ——
 *      ⭐ 而那条循环正是"300 回合后期始终有新变量入场"的唯一来源。
 *
 * 【⭐⭐ 神的理性程度 = 它的语言能力】（L5-3）
 *
 *     外神 / 旧日   语无伦次，固定疯话库   ⭐ **不需要 LLM**
 *     有限理性       断续的可懂片段         轻量
 *     古神           能真正对话、会谈判      完整 LLM
 *
 *   ⭐ 推理成本随驯化度增长，而不是一开始就满负荷。
 *
 * 【⭐ 三柱神各占一个**系统位置**，不是某个文明的神】
 *
 * ⚠️⚠️ **2026-09-20 用户更正：阿撒托斯不在三柱神里。**
 *
 *   ⭐ 世界观文档 §2 写得很清楚：三柱神是**阿撒托斯梦境的最初**诞生的 ——
 *      ⚠️ 祂不可能是自己梦里的产物。原先这里把祂列进来是记错了。
 *
 *     犹格索托斯     ⭐ **玩家自己**，万能兼容（L4-3）
 *     莎布·尼古拉斯  ⭐ 万物之母 —— ⚠️⚠️ **外神都是她生的**（世界观 §3），
 *                    ⭐⭐ 于是「三柱神比外神高一档」是**设定必然**，
 *                       不是为了配数值定出来的。⏳ 本体未落地（🔗 H-76）
 *     奈亚拉托提普   潜伏的伪装者，社交推理（L5-4）。⏳ 未落地（🔗 H-76）
 *
 * ⭐⭐ **阿撒托斯另占一个位置**，而且不是「一位神」：
 *      ⭐ 响动的终点 —— 祂醒来就是结局（L1-4）；
 *      ⭐⭐ 以及**神性的来源** —— CB-2 / CB-3「神性整个不守恒」的全部理由
 *         就是它来自阿撒托斯，而**世界就是阿撒托斯本身**。
 * ============================================================================
 */

/**
 * 神的状态。⚠️ 实体**不重建**，只是状态在演进（L5-3）。
 *
 * ⚠️⚠️ **2026-09-04 用户更正：没有「有限理性」这个档位。**
 *
 *   > 「没有有限理性这个档位，这只是之前我用来做描述的，
 *   >   就按照之前划分的九档来。」
 *
 *   ⭐ 细粒度全在**清醒度九档**上（`GetLucidityTier`）；
 *      状态这一层只需要回答一个问题：**它成为古神了没有。**
 *
 *   ```
 *   档 0–7  旧日 Outer        档 8  ⭐ 古神 Elder
 *   ```
 *
 *   ⚠️ 我先前按 Outer/Lucid/Elder 三态分组，是把一个**描述用语**
 *      当成了机制档位 —— ⭐ 而它还牵连着两处设计：
 *      自爆的分界、神谕任务性质的分组。删掉之后两处都变简单了。
 */
enum class EGodState : uint8
{
	/** 外神 / 旧日 —— ⭐ 档 0–7 全在这里，语言能力由**档位**细分 */
	Outer = 0,

	/**
	 * ⭐ 古神 —— 档 8（理性追平神性）。能真正对话。
	 * ⚠️ 2026-09-19 起**不再落地**：原先「古神行走于大地」那一步已随化身删除。
	 */
	Elder,

	/** ⚠️ 已陨落。神性释放，不灭 */
	Fallen,

	Num
};

XWCORE_API const TCHAR* GetGodStateName(EGodState State);

/**
 * ⭐⭐ 清醒度档位 → 状态（M6.2-2）。
 *
 *   档 0–7  旧日        档 8  ⭐ 古神
 *
 * ⚠️ 陨落不在这条轴上 —— 它由「理性归零」或「自爆倒计时」单独判定。
 */
XWCORE_API EGodState GetGodStateForTier(int32 Tier);

/**
 * ⭐⭐ 神**在哪儿**（M6.6，2026-09-05 用户定的降临流程）。
 *
 * ⚠️⚠️ 我第一反应是给 `EGodState` 加一档「星辰」。**那是错的** ——
 *
 * ```
 * EGodState     它**清醒到什么程度**   （旧日 / 古神 / 已陨落）
 * EGodPresence  它**在哪儿**           （场外 / 天上）
 * ```
 *
 *   ⭐ 一位刚到的旧日、和一位已经清醒的古神，说的是两件事。
 *   ⚠️ 合成一个枚举，两件事会互相污染 —— 而且**不会报错**，
 *      只是"降临"和"清醒"从此再也分不开了。
 *
 * 【⚠️⚠️ **神不会行走于大地**】（用户定）
 *
 *   ⭐ 神最远只到天上 —— 地图上没有神。
 *
 *   ⚠️⚠️ 两处语义**没有参照物**，⏳ 都等重新设计：
 *     1. `Star` 的响动"打折"—— ⭐ 没有"全额"可打折了。🔗 H-1
 *     2. 谈崩（`bDefiant`）**没有后果** —— ⭐ 只剩一个标记。🔗 H-2
 *
 *   ⏳ 神会死，但会是另一套设计。🔗 H-4
 */
enum class EGodPresence : uint8
{
	/** ⭐ 场外 —— 还在星图深处朝原点逼近。⚠️ 不产生响动，也不能被信奉 */
	Beyond = 0,

	/**
	 * ⭐⭐ 以**星辰**的方式寄居在天空（用户 2026-09-05 定）。
	 *
	 * ⚠️ 它已经到了，但**落不了地** —— ⭐ 这是唯一的"到了"。
	 *    ⏳ 响动系数 `StarClamorRatio` 是个没有参照物的折扣，**待重定**。🔗 H-1
	 */
	Star,

	Num
};

XWCORE_API const TCHAR* GetGodPresenceName(EGodPresence Presence);


/**
 * ⭐ 某条途径分化出的特质叫什么（2026-09-04 用户核对通过的八个名字）。
 *
 * ⚠️ 表里没有的途径会返回一个**看得出没配名字**的串 ——
 *    ⭐ 别静悄悄地给个漂亮的默认名，那样新加的神会一直没人发现漏配了。
 */
XWCORE_API FString GetTraitNameFor(FName Pathway, int32 Index);

/**
 * ⭐⭐ 语言五阶（M6.2-2，2026-09-04 用户定）。
 *
 * ⭐ 这是「理性程度 = 语言能力」那条设计的**技术含义**：
 *    ⚠️ **前四阶都不需要 LLM** —— 固定台词库足够。
 *    只有第五阶（像正常人类）才真的要接（M10）。
 *
 * ⚠️⚠️ 「字符一样的话语」**不是噪音**（2026-09-04 用户更正）——
 *    ⭐ **神的话本身是有意义的，只是从人类视角看是一串字符。**
 *    ⏳ 于是「解读那串字符」将来可以是一种能力或一件事件的产物；
 *       按噪音去实现，会把那条路提前堵死。
 */
enum class EGodSpeech : uint8
{
	Roar = 0,        // ⭐ 只会嘶吼 —— ⚠️ 这不是语言，没有内容可被理解
	Glyphs,          // ⭐ 字符一样的话语 —— 有意义，只是人类读不懂
	Words,           // 简单的几个单词
	ShortSentence,   // 短句
	Conversation,    // ⭐ 像正常人类 —— ⚠️ 只有这一阶需要 LLM

	Num
};

XWCORE_API const TCHAR* GetGodSpeechName(EGodSpeech Speech);

/** ⭐ 语言来自**清醒度档位**，不是状态 —— 九档比三态细 */
XWCORE_API EGodSpeech GetGodSpeechForTier(int32 Tier);


/**
 * ⭐⭐ 神谕会下什么样的任务（M6.2-2，2026-09-04 用户定）。
 *
 * ⚠️ 只有**三档** —— 用户原话：「三档挺好的，要不任务系统太复杂」。
 *    ⭐ 语言分九档、任务性质只分三档，是**两个不同的维度**，别合并。
 *
 * ⭐⭐ 三档**直接挂在九档上**，每档覆盖三个时代（用户 2026-09-04 定）：
 *
 *   ```
 *   档 0–2  原始  ← 远古 / 古典 / 中世纪
 *   档 3–5  收敛  ← 文艺复兴 / 工业 / 现代
 *   档 6–8  权衡  ← 原子 / 信息 / 未来
 *   ```
 *
 * ⚠️ 早先我把它挂在 Outer/Lucid/Elder 三态上，于是 3×3 分组与状态分组对不上 ——
 *    ⭐ 「有限理性」这个档位被取消之后，这处不一致自己消失了。
 *
 * ⏳ 每一档将来还要**对标它覆盖的那三个时代**再细调（M11）——
 *    ⚠️ 那是调内容，不是加档位。
 */
enum class EOracleDisposition : uint8
{
	/** ⭐⭐ 原始：讨伐、扩张、献祭生命。⚠️⚠️ **什么都不在意，包括响动** */
	Primal = 0,

	/** 开始收敛，隐约意识到代价 */
	Restrained,

	/** ⭐ 权衡过的：顾及响动 / 其他神明的威胁 / ⭐⭐ 犹格的态度 */
	Deliberate,

	Num
};

XWCORE_API const TCHAR* GetOracleDispositionName(EOracleDisposition Disposition);

/** ⭐ 任务性质来自**档位**（每三档一变），不是状态 */
XWCORE_API EOracleDisposition GetOracleDispositionForTier(int32 Tier);


/** 一位神 */
struct FGod
{
	FString Name;

	/** ⭐ 神 : 途径 = 1 : 1（L5-1） */
	FName Pathway;

	EGodState State = EGodState::Outer;

	/**
	 * ⭐ 现在信奉它的**文明**。
	 *
	 * ⚠️⚠️ 字段名特意写全 —— 早先叫 `Believer`，害我把
	 *    「神 : 文明 = 1:1」误说成了「一位神不能有两个信徒」。
	 *
	 *    ⭐ **信徒是那个文明里的所有人**：一条途径上可以有很多人，
	 *       受名额约束的只有高序列（圣者 4 / 天使 2 / 天使之王 1，L5-1）。
	 *       1:1 说的是**绑定关系**，不是人数。
	 *
	 * ⚠️ **可以为空** —— 那就是「无主」，等着被新诞生的文明重新信奉。
	 */
	FCivilizationHandle BelieverCivilization;

	/** ⭐ 它持有多少神性。⚠️ 神性守恒要把它算进去（M6.7） */
	float Divinity = 0.0f;

	/**
	 * ⭐ 它自己的理性 —— ⚠️ 这是**被驯化的程度**，不是生命值：归零不会陨落
	 *
	 * ⚠️⚠️ **犹格这一栏是理性池余额的一份镜像**（2026-09-20）——
	 *    ⭐ 用户定「尤格的理性要远超神性要不他很容易就疯了」，
	 *       而他的理性**就是池子本身**，不另开一本账。
	 *    ⭐⭐ 每回合由 `SyncPlayerGodReason()` 同步；
	 *       ⚠️ `FReasonPool::Audit` 本来就跳过犹格，所以镜像**不会双重记账**。
	 */
	float Reason = 0.0f;

	/**
	 * ⭐⭐ 它的四维（2026-09-20，🔗 H-54）。
	 *
	 * ⚠️⚠️ 在这之前 `FGod` **根本没有这个字段** —— ⭐ 于是 `OuterGods` 造的
	 *    临时替身四维全 0，⚠️ `ComputeAttackDamage` 第一行就
	 *    `if (Attack <= 0) return 0`：**神是个零伤害的靶子**。
	 *
	 * ⭐ 值由 `XWPantheonContent::GetGodAttributes()` 按途径份额算出来，
	 *    ⚠️ **不在内容表里逐个写死** —— 改份额时它自己跟着走。
	 *
	 * ⚠️ `Growth` 全部置 1.0：⭐ 成长是**出生滚**出来的东西，神没有出生。
	 *    不置 1 的话 `AddBonus` 会乘 0，将来给神加值会静默失效。
	 */
	FAttributes Attributes;

	/** ⭐⭐ 它在**三维星空谱**上的坐标（M6.1，用户定） */
	FVector PantheonPosition = FVector::ZeroVector;

	/** ⚠️ 降过几次神谕 —— 每隔几次还要额外消耗一件安抚物 */
	int32 OracleCount = 0;

	/** ⭐ 玩家自己那位 —— 犹格。⚠️ 万能兼容不受神谱距离限制 */
	bool bIsPlayerGod = false;

	/**
	 * ⚠️⚠️ **自爆**：曾经是古神、又跌回旧日档（2026-09-04 用户定）。
	 *
	 *   > 用户原话：「让古神会变成旧日，但是**不会再次成为古神了**，
	 *   >   因为再次成为旧日是种**自爆**，会有死亡倒计时。」
	 *
	 * ⭐ 于是「古神」不是一个可以反复进出的状态，而是**一条只能走一次的路**。
	 *
	 * ⚠️ 注意分寸：跌到**有限理性**还能爬回来，跌进**旧日**才是自爆 ——
	 *    ⭐ 这道分界让"退档"有了梯度：先是警告，再是不可逆。
	 *
	 * ⭐⭐ L5-3 的「一次吞噬大量神性、与某个外神同归于尽」那个事件雏形，
	 *    **就是这条规则的一次主动使用** —— 不需要另造机制。
	 */
	bool bBurnedOut = false;

	/**
	 * ⭐ 它**曾经**是古神。
	 *
	 * ⚠️⚠️ 自爆判定必须看这个，不能看"上一回合是不是古神" ——
	 *    ⭐ 一位神可能**分两步**跌下去（古神 → 有限理性 → 旧日），
	 *       等它跌进旧日那一刻，"上一回合"已经是有限理性了。
	 *    ⚠️ 只看上一步的话，自爆**永远不会触发**，而且不会报错。
	 */
	bool bHasBeenElder = false;

	/** ⏳ 自爆后的死亡倒计时（回合）。⚠️ -1 = 没在倒计时 */
	int32 DeathCountdown = -1;

	// --- ⭐⭐ 降临（M6.6，2026-09-05 用户定）--------------------------------

	/**
	 * ⭐⭐ 它**在哪儿** —— ⚠️ 与 `State` **正交**，别合并（见 `EGodPresence`）。
	 *
	 * ⚠️⚠️ **谁在场外由 `CreatePantheon` 决定，不是内容表**（M6.6-R）——
	 *    ⭐ 真开局里**所有神都从宇宙来**，只有犹格在场；
	 *       而测试用的直开局会把前 N 位拉到场上绑给文明。
	 */
	EGodPresence Presence = EGodPresence::Star;

	/**
	 * ⚠️ 它**拒绝过交涉**。
	 *
	 * ⚠️ 记下来是因为**驱逐之后它会回来**（用户定），
	 *    ⭐ 而回来的是同一位神，不是一位新的。
	 */
	bool bDefiant = false;

	/** ⭐ 被驱逐过几次 —— ⏳ 将来可以让它一次比一次难谈 */
	int32 BanishCount = 0;

	/**
	 * ⚠️⚠️ 它陨落时的神性**已经释放过了**（M6.7-3）。
	 *
	 * ⭐ 释放只能发生一次 —— ⚠️ 没有这道闸，每回合扫到这位死神
	 *    就会再释放一遍，**每回合凭空造神性**，而且不报错。
	 */
	bool bDivinityReleased = false;

	/**
	 * ⭐⭐ 它在星图上离原点（犹格）多远 —— **这就是"还有多久到"**。
	 *
	 * ⚠️⚠️ M6.1 明确钉过：**别再造第二套距离**。
	 *    ⭐ 于是"逼近"落地成**坐标朝原点移动**，而不是一个新的进度字段。
	 *       ⚠️ 另开一个 `ApproachProgress` 的话，它与星图距离迟早会对不上，
	 *          而对不上的症状是"星图上明明很远，它却到了"。
	 */
	float GetPantheonDistance() const { return PantheonPosition.Size(); }

	/** ⭐ 它还能不能成为古神 —— 自爆过就永远不能了 */
	bool CanBecomeElder() const { return !bBurnedOut; }

	/**
	 * ⭐ 「无主」= **没有信徒文明，等着被人信奉**。
	 *
	 * ⚠️⚠️ **犹格永远不算无主**（M6.6-4 实测踩到）。
	 *
	 *   ⭐ 它没有 `BelieverCivilization` 是因为它**是玩家自己**，
	 *      不是因为它在等信徒 —— 这两件事长得一模一样，
	 *      ⚠️ 而按字面判的话，「诞生新文明」会**把犹格发给一个 AI 文明**。
	 *
	 *   ⚠️⚠️ 后果不止是设定错乱：犹格的理性**就是那个池子**，
	 *      审计时是跳过它的。⭐ 任何一笔进了犹格自己账上的理性，
	 *      都会从池子里扣走、又被计进一栏**不算数**的账 ——
	 *      ⚠️ **理性守恒当场就破**。
	 */
	bool IsUnclaimed() const
	{
		// ⚠️⚠️ **场外的神也不算无主**（M6.6）——
		//    ⭐ 「无主」的意思是**等着被信奉**，而它还没到，
		//       谁也信不了它。
		//    ⚠️ 不挡的话，八位场外外神会一上来就被算成"新文明的供给"，
		//       ⭐ 于是「放一个外神进来」这件事**不放也照样发生**。
		// --- ⭐⭐ 犹格不再特例排除（2026-09-19 用户定）---
		//
		//   ⭐ 用户原话：「随机不需要绑住犹格，因为犹格开局就被玩家信奉了。
		//      犹格能被别的角色信奉，只是因为玩家一开始锁定了犹格文明，
		//      其他人并不能建立犹格文明」。
		//
		//   ⭐⭐ 区别很重要：排他性来自**玩家已经占住了那个位置**
		//      （`BelieverCivilization` 已经有值），而不是“犹格天生不可被信奉”。
		//      ⭐ 于是保护变成**结构性**的，不再靠一个特例分支。
		//
		//   ⚠️⚠️ **守恒没有验过这件事**：`XW.Core.ReasonConservation`
		//      并不把任何文明绑到犹格上，⭐ 所以它绿并不能证明这件事安全。
		//      ⏳ 真正的验证要等「种下玩家文明并绑给犹格」那一步。
		//
		//   ⚠️ ⏳ **现在有一个真空期**：真开局回合 0 没有任何文明，
		//      在玩家文明被种下来之前，犹格是**无主**的 ——
		//      ⭐ `ChancePerTurn = 0.04` 的随机新文明有可能先把他抢走。
		//      这条在玩家文明种下那一步一起解决。
		// ⭐⭐ **犹格可以被抢**（2026-09-20 最终口径）
		//
		//   ⭐ 用户原话：「犹格要给 AI，可以看作在用 AI 测试
		//      **以后准备给玩家的文明**」。
		//
		//   ⏳ 这一条当天来回过一趟（放开 → 关回 → 再放开），
		//      反复的焦点都是**理性守恒**：⭐ 犹格的理性就是那个池子、
		//      审计是跳过他的，而 `XW.Core.ReasonConservation` 走直开局、不绑犹格。
		//
		//   ⭐⭐ 所以这一次**不只是把开关拨回去** ——
		//      `XW.Sim.Run` 里加了**守恒审计读数**，
		//      ⚠️ 犹格被 AI 绑上之后账到底对不对，**现在能看到数**了（H-32）。
		return Presence != EGodPresence::Beyond
			&& !BelieverCivilization.IsSet()
			&& State != EGodState::Fallen;
	}
	bool IsAlive() const { return State != EGodState::Fallen; }

	/**
	 * ⭐⭐ 清醒度 = **理性 / 神性**（M6.2-2，2026-09-04 用户定）。
	 *
	 *   用户原话：「神应该在**理性等于神性**的时候成为古神」——
	 *   ⭐ 也就是比值 **1.0** 就是古神线。
	 *
	 * ⚠️⚠️ 门槛是**浮动**的：神性回涨会把神推回上一档。
	 *    ⭐ 而古神**想**回涨（它有了感情，留恋人性的生活）——
	 *       于是「你把一位神养清醒」与「它开始抽干你」是同一件事（L5-3）。
	 *
	 * ⚠️ 神性为 0 时按**完全清醒**算：没有需要被追平的东西。
	 *    ⭐ 但这是个真实的边界 —— 开局必须给神赋神性，
	 *       否则所有神一上来就是古神，而且**不会报任何错**。
	 */
	float GetLucidity() const
	{
		if (Divinity <= KINDA_SMALL_NUMBER) { return 1.0f; }
		return Reason / Divinity;
	}

	/**
	 * ⭐⭐ 清醒度档位 0…8 —— **与九个时代同刻度**（用户定）。
	 *
	 * ⚠️ 同刻度**不等于**由时代决定：两条线仍然独立（L1-2）。
	 *    ⭐ 刻度对齐是为了让「文明与神是两条线，交叉决定处境」
	 *       第一次能被读出来 ——
	 *       「这个文明进了工业时代，而它信的神还停在远古档。」
	 *
	 *   档 0…7  比值 [0, 1.0) 八等分（每档 0.125）
	 *   档 8    比值 ≥ 1.0                      ⭐ 古神
	 */
	// ⚠️ 要 XWCORE_API —— ⭐ `XW` 侧的面板会跨模块问它。🔗 H-57
	XWCORE_API int32 GetLucidityTier() const;

	friend FArchive& operator<<(FArchive& Ar, FGod& God)
	{
		Ar << God.Name;
		Ar << God.Pathway;

		uint8 StateRaw = (uint8)God.State;
		Ar << StateRaw;
		if (Ar.IsLoading()) { God.State = (EGodState)StateRaw; }

		Ar << God.BelieverCivilization;
		Ar << God.Divinity;
		Ar << God.Reason;

		// ⚠️⚠️ 2026-09-20 新增 —— ⭐ **存档布局变了，旧档读不了**。🔗 H-21
		Ar << God.Attributes;

		Ar << God.PantheonPosition;
		Ar << God.OracleCount;
		Ar << God.bIsPlayerGod;
		Ar << God.bBurnedOut;
		Ar << God.bHasBeenElder;
		Ar << God.DeathCountdown;

		// ⭐ 降临（M6.6）
		uint8 PresenceRaw = (uint8)God.Presence;
		Ar << PresenceRaw;
		if (Ar.IsLoading()) { God.Presence = (EGodPresence)PresenceRaw; }

		Ar << God.bDefiant;
		Ar << God.BanishCount;
		Ar << God.bDivinityReleased;   // ⭐ 神性释放过了（M6.7）
		return Ar;
	}
};


/**
 * ============================================================================
 * ⭐⭐ 战法（2026-09-20 重做 —— 途径模板）
 * ============================================================================
 *
 * ⚠️⚠️ 这一段**整个换过**。原来的 `ESkillKind`（只有被动/主动）+
 *    `FPathwaySkill`（只有名字）+「每阶 3 个 × 8 阶 = 24 个全常驻」
 *    是 M6.3 的占位形状，⭐ 2026-09-20 用户定「之前那套不用了，用现在的」。
 *
 * ⭐ 正文在 `docs/进行中/系统重构/途径模板.md`。
 * ============================================================================
 */

// ⭐⭐ `ESkillType` 与 `ETargetGroup` **不在这里** —— 它们在 `Entity/SkillOps.h`。
//
//   ⚠️ 2026-09-20 搬的：`World/EffectRules.h` 的冲突选择器要按
//      **来源战法类型**筛（参照 §3-五 点名的六项检查之一），
//      ⭐ 而战斗层**不该为了一个枚举去 include 整个 `GodTypes.h`**
//         （那会把 `DistrictTypes` / `EraTypes` / `FGod` 全拖进来）。
//   ⭐ 与 `EScalingAttribute` 搬去 `AttributeTypes.h` 是同一个理由。

// ⭐⭐⭐ `EScalingAttribute` **不在这里** —— 它在 `Entity/AttributeTypes.h`。
//
//   ⚠️ 它放那儿不是图省事：`World/CombatStats.h` 要用它算「受 X 属性影响」，
//      ⭐ 而战斗层**不该为了一个枚举去 include 整个 `GodTypes.h`**
//         （那会连带把 `DistrictTypes` / `EraTypes` / `FGod` 全拖进战斗层）。
//   ⭐ 与 `EGender` 放在 `AttributeTypes.h` 是同一个理由。

/**
 * ⭐⭐ 一条战法。
 *
 * ⏳ `Effect` 现在是**文本** —— ⚠️ 效果系统骨架没有任何可执行内容（🔗 H-58），
 *    ⭐ 存文本至少让「配了什么」看得见，⚠️ 而不是假装已经能跑。
 */
struct FSkillDef
{
	FName Id;
	FString Name;

	ESkillType Type = ESkillType::Active;

	/** ⭐ 有效距离 1~5。⚠️ 追击不查距离，填 0 */
	int32 Range = 5;

	ETargetGroup TargetGroup = ETargetGroup::EnemySingle;

	/** ⭐ 发动几率。⚠️ 指挥战法**不掷**，填 1.0 */
	float Probability = 1.0f;

	EScalingAttribute ScalingAttribute = EScalingAttribute::None;

	/**
	 * ⭐ 准备回合数，0 = 不需要准备。
	 *
	 * ⚠️ 它是**战法的属性**不是一条指令 —— 参照拆解 §10：
	 *    「准备战法需要**独立状态机**」。
	 * ⏳ 本作还没有准备回合的实现（🔗 H-58），⭐ 字段先占住。
	 */
	int32 PrepareRounds = 0;

	/** ⭐⭐ 按顺序执行的效果指令（阶段 7b-3） */
	TArray<FEffectOp> Ops;

	/**
	 * ⭐⭐ 效果正文。
	 *
	 * ⚠️⚠️ **有了 `Ops` 之后它也不删。**
	 *    ⭐ `Ops` 是一串枚举和浮点，人读不出它想干什么；
	 *       出了错要能**两边一起看**，才判得出是「翻译错了」还是「执行器错了」。
	 */
	FString Effect;

	bool IsValid() const { return !Id.IsNone(); }
};


// ---------------------------------------------------------------------------
// ⭐⭐ 槽位与投射（途径模板 §1.2 / §1.3）
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 战法槽**总共 4 个**（H-46，2026-09-20 定）：
 *
 * ```
 * 槽 1  途径主技能   初阶就有，三档投射
 * 槽 2  中立池
 * 槽 3  中立池
 * 槽 4  领域（指挥）  ⚠️ 智天使及以上才开
 * ```
 *
 * ⭐⭐ **圣徒异化与神话形态不占槽** —— 照率土「宝物与战法是两套」。
 * ⚠️ 塞进技能槽的话，圣徒要在「异化」和「一个战法」之间二选一，
 *    ⭐ 而异化是**形态跃迁的标志**，不该跟一个战法抢位置。
 *
 * ⏳ ⚠️ 槽 2 / 3 的**中立池还不存在** —— 🔗 H-58 那一批内容里。
 */
inline constexpr int32 GetSkillSlotCount() { return 4; }

/**
 * ⭐⭐ 主技能的三档投射：初 50% / 中 75% / 高 100%。
 *
 * ⚠️ **圣徒以上不再涨** —— 往上长的是新槽位（异化 / 领域 / 神话形态）。
 *    ⭐ 继续堆百分比的话，高阶到准神之间就只剩下数字变大，
 *       而那三次跃迁本来是要**换形状**的。
 *
 * ⚠️⚠️ 这个比例只乘**连续量与概率**。
 *    ⭐ 离散量（持续回合 / 触发次数 / 目标数）**三档一律按 100% 给** ——
 *       用户 2026-09-20 定。回合数 × 0.5 = 1.5 回合，取整后三档很可能同值，
 *       ⭐⭐「看起来缩了其实没缩」比「没缩」更糟。
 */
inline constexpr float GetSignatureSkillRatio(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::Mortal:            return 0.00f;   // ⚠️ 凡人没有
	case ESequenceRank::LowExtraordinary:  return 0.50f;
	case ESequenceRank::MidExtraordinary:  return 0.75f;
	default:                               return 1.00f;   // ⭐ 高阶起封顶
	}
}


// ---------------------------------------------------------------------------
// ⭐⭐ 圣徒异化（途径模板 §1.7）
// ---------------------------------------------------------------------------
/** ⭐ 一条词条。⚠️ 它不是技能 —— **占宝物位，不占战法槽** */
struct FMutationEntry
{
	FString Name;
	FString Effect;
	EScalingAttribute ScalingAttribute = EScalingAttribute::None;

	/** ⭐ 翻成指令后的样子 —— ⚠️ `Effect` 原文**同样不删**，要能并排看 */
	TArray<FEffectOp> Ops;
};

/**
 * ⭐⭐⭐ 圣徒异化 = **稀世三词条组**。
 *
 * ⭐ 配方直接取自率土宝物库：全库 114 件宝物由 43 个词条排列组合而成，
 *    精品 1 条 / 罕俦 2 条 / **稀世 3 条**，⭐ 而稀世那 3 条里
 *    **两条是基础词条**（平铺数值）、**一条是独有词条**（带条件的机制）。
 *
 * ⚠️ 点数类词条要按本作量纲重算（率土四维 100~300，本作 1~35 起步）——
 *    ⭐⭐ **能写成百分比的就写百分比**，那样以后调加值预算不用回头改它。
 */
struct FSaintMutation
{
	FString Name;               // 例：黄金瞳
	FMutationEntry Entries[3];  // ⭐ [0][1] 基础，[2] 独有

	bool IsValid() const { return !Name.IsEmpty(); }
};


// ---------------------------------------------------------------------------
// ⭐⭐ 神话形态（途径模板 §1.8）
// ---------------------------------------------------------------------------
/**
 * ⭐ 准神的形态切换：**对自己的强增幅，或对敌方的大削弱**，
 *    ⚠️⚠️ 并且**持续消耗自己的神性**。
 *
 * ⭐⭐ 神性 = 当前兵力，所以「持续消耗神性」落地就是**展开期间一直在掉血** ——
 *    代价自带刹车，不需要另外加回合数限制。
 * ⚠️ 但必须有自动解除阈值，⭐ 否则准神会把自己开死。
 */
struct FMythicForm
{
	FString Name;
	FString Effect;

	/** ⭐ 每回合开始时消耗**神性上限**的这个比例 */
	float DivinityUpkeepRatio = 0.10f;

	/** ⭐ 神性降到上限的这个比例以下就**自动解除** */
	float AutoReleaseRatio = 0.20f;

	/**
	 * ⭐⭐ **展开期间**一直成立的那些效果。
	 *
	 * ⚠️ 翻 9 个形态时确认了一件事：**神话形态不需要 `ToggleForm` 动词** ——
	 *    ⭐ 形态本身就是容器，`Ops` 就是「它开着的时候什么是真的」，
	 *       每回合的神性消耗是上面那两个字段，⭐⭐ 不必再造一个动词。
	 */
	TArray<FEffectOp> Ops;

	bool IsValid() const { return !Name.IsEmpty(); }
};


// ---------------------------------------------------------------------------
// ⭐⭐ 四维加值（途径模板 §1.5）
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 主属性个数 → 总乘数。
 *
 * ⚠️⚠️ 为什么是一张**离散表**而不是幂函数：
 *    ⭐ 幂缩放的性质是「摊得越开总数越高」—— 四维平均会**反超双修**，
 *       而用户要的次序是 **专精 1.00 < 全面 1.10 < 双修 1.15**。
 *    ⭐⭐ 这张表简单到近乎粗糙，但它是唯一能**精确命中**那三个数、
 *       且次序正确的写法。
 *
 * ⚠️ `PrimaryCount` 是途径**声明**的，⭐ 不从份额反推 ——
 *    反推会让「.34/.33/.33」这种份额算成几个主属性变成一个阈值问题。
 */
inline constexpr float GetAttributeShareMultiplier(int32 PrimaryCount)
{
	if (PrimaryCount <= 1) { return 1.00f; }   // 专精
	if (PrimaryCount == 2) { return 1.15f; }   // ⭐ 双修补贴最厚
	return 1.10f;                              // 全面
}

/**
 * ⭐ 各序列的**四维加值预算**（全局一套，与途径无关）。
 *
 * ⚠️ 原案是 `神性门槛 ÷ 10`（累计 10/30/60/100/150/210），
 *    ⭐ 用户 2026-09-20：「**这里太强了**」，改成线性 10~60。
 *
 * ⭐⭐ 用新数跑过伤害公式（准神 攻 41 / 防 20 / 兵力 2100）：每击约 199，
 *    其中**主伤害 141 占七成** —— ⚠️ 四维缩水**不影响战斗骨架**，
 *    因为主伤害是「兵力 × 攻击」，而兵力那一头（= 神性，最高 2100）没动。
 */
inline constexpr float GetAttributeBudget(ESequenceRank Rank)
{
	switch (Rank)
	{
	case ESequenceRank::LowExtraordinary:  return 10.0f;
	case ESequenceRank::MidExtraordinary:  return 20.0f;
	case ESequenceRank::HighExtraordinary: return 30.0f;
	case ESequenceRank::Saint:             return 40.0f;
	case ESequenceRank::Angel:             return 50.0f;
	case ESequenceRank::AngelKing:         return 60.0f;
	default:                               return 0.0f;   // ⚠️ 凡人与神都不走这条
	}
}


// ---------------------------------------------------------------------------
// ⭐⭐ 神的四维（2026-09-20 用户定，🔗 H-54）
// ---------------------------------------------------------------------------
/**
 * ⭐⭐⭐ **八位外神同预算、不同分配** —— 这是「外神就是差不多」的落地形态。
 *
 *   > 用户 2026-09-20 否掉了我第一版的递增方案：
 *   >   「莫名其妙你怎么可以这么想，这样子的话**神和神之间的差距
 *   >     比人和狗之间的差距还大**，外神应该是差不多的区间，
 *   >     三柱神比他们高但是也差不多」
 *
 *   ⭐ 于是**强弱只放在神性上**（6000 / 6300 / 6600，极差 1.10），
 *      ⭐⭐ 四维只回答**「它擅长什么」** —— 预算一样，份额各不相同。
 *
 * 【⚠️⚠️ 底盘这一项必须有】
 *
 *   ⭐ 不加底盘的话克苏鲁力量 = 80 × 0.10 = **8**，比凡人中位 12 还低 ——
 *      ⚠️ 「神在自己不擅长的方向上弱于凡人」读起来不对。
 *   ⭐ 凡人那头的底盘是**出生滚**出来的（中位 12），神没有出生，所以给定值。
 *
 * ⏳ 用户 2026-09-20：「最后所有系统落地再做平衡」——
 *    ⚠️ 这四个数是**有依据的占位**，不是最终平衡值。
 */
struct FGodAttributeTier
{
	/** ⭐ 全属性底盘 —— ⚠️ 对应凡人出生滚出来的那一份 */
	float Base = 0.0f;

	/** ⭐ 按途径份额分配的预算 —— ⚠️ 对应 `GetAttributeBudget` 那条线 */
	float Budget = 0.0f;
};

/** ⭐ 外神档 —— 八位全部用这一档 */
inline constexpr FGodAttributeTier GetOuterGodAttributeTier()
{
	return FGodAttributeTier{ 20.0f, 80.0f };
}

/**
 * ⭐⭐ 三柱神档 —— 犹格 / 莎布 / 奈亚。
 *
 * ⭐ 比外神高一档（合计 246 vs 外神均值 166，**1.48 倍**），
 *    ⚠️ 与神性那头的 9000/6300 = 1.43 同步 —— 两条线不各走各的。
 */
inline constexpr FGodAttributeTier GetPillarGodAttributeTier()
{
	return FGodAttributeTier{ 30.0f, 110.0f };
}


// ---------------------------------------------------------------------------
// ⭐⭐ 途径表只收**六个非凡序列**
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 下标**不再与 `ESequenceRank` 直接对齐** —— 凡人与神不在途径表里。
 *
 * ⭐⭐ 所以**一律走 `PathwayRankIndex()`**，⚠️ 别在调用点手写 `-1`：
 *    那种减一迟早漏一处，⭐ 而症状是「圣徒拿到了高阶的东西」，**不报错**。
 */
inline constexpr int32 GetPathwayRankCount() { return 6; }

inline constexpr int32 PathwayRankIndex(ESequenceRank Rank)
{
	return (Rank >= ESequenceRank::LowExtraordinary
		 && Rank <= ESequenceRank::AngelKing)
		? (int32)Rank - (int32)ESequenceRank::LowExtraordinary
		: INDEX_NONE;
}


/**
 * ⭐ 一条途径上某个序列的内容。
 *
 * ⚠️ 原来这里还有 `ReasonCapacityBonus` / `ReasonRecoveryBonus` /
 *    `DivinityCapacityMultiplier` / `Signature` 四个字段 ——
 *    ⭐ 2026-09-20 核实**全项目零读取**，一并删除。
 *    ⚠️ 其中「理性容量随序列涨」那条已被 H-41 判死（**不涨**，改用神性阶梯）。
 */
struct FSequenceAbility
{
	/** ⭐ 这一级的称号。⚠️ 准神那一级**留空** —— 它 = 所容纳特质的名字 */
	FString Title;

	/**
	 * ⭐⭐ 这一级的**战斗外**能力（一句话）。
	 *
	 * ⚠️ 种类在**初阶就定死**（用户 2026-09-20：「涅槃就是初阶」）——
	 *    ⭐ 门之钥拿到传送门就一辈子是传送门，后面各阶只改数量与规格。
	 * ⚠️ 天使阶的**飞行与双翼是全途径通用**的，⭐ 只有翅膀的**样式**按途径走。
	 */
	FString OutOfCombat;
};


/** 一条途径 */
struct FPathwayDef
{
	FName Id;
	FString DisplayName;

	/** 这条途径属于哪位神（内容表里的名字） */
	FString GodName;

	/** ⭐ 意象，一句话（尊名式） */
	FString Flavor;

	// --- ⭐⭐ 称号三件套（途径模板 §1.1）--------------------------------
	//
	//   ⭐ 拆成「全局前缀/后缀 + 途径词」之后，每条途径只填三个字段，
	//      ⭐⭐ 而**跨途径的一致性是结构保证的** ——
	//      ⚠️ 不是靠取名时记得「所有途径的天使阶都叫 X 天使」。

	/** 初/中/高阶共用的那个词（例：旅行家） */
	FString PathwayWord;

	/** 圣徒的专名（例：记录官）。⭐ 规则 = 职司名，选词偏「他失去了什么」 */
	FString SaintTitle;

	/** 天使阶的那一个字（例：智 → 智天使） */
	FString AngelWord;

	/** ⚠️ 六个非凡序列，⭐ 下标走 `PathwayRankIndex()` */
	FSequenceAbility Ranks[6];

	// --- ⭐⭐ 四个槽位里途径自己出的那两个 -------------------------------

	/** 槽 1 —— 初阶就有，⭐ 三档投射见 `GetSignatureSkillRatio()` */
	FSkillDef SignatureSkill;

	/** 槽 4 —— ⚠️ **智天使及以上才开** */
	FSkillDef Domain;

	// --- ⭐⭐ 三次形态跃迁（M6.5）-----------------------------------------
	//
	// | 序列 | 外形 | 能力 |
	// | --- | --- | --- |
	// | 圣徒 | ⚠️ **异化** | ⭐ 由外形长出的三词条组 |
	// | 天使 | ⭐ **重归人类外表** + 翼 | ⭐⭐ 飞行 |
	// | 准神 | 翼 + ⭐⭐ **神话形态** | 半神 |
	//
	// ⭐ 三条要点：
	//   1. **真正的断层在圣徒** —— 初/中/高阶与凡人差距还没那么大，
	//      ⭐ 而圣徒的标志是**外形不再是人**。
	//   2. ⭐⭐ **天使是一次"重归"，不是继续异化** ——
	//      顺序是「人 → 非人 → 人 + 翼」，那个绕回来本身就是叙事。
	//   3. ⭐⭐ **神话形态**与你容纳的那份特质绑在一起 ——
	//      ⚠️ 于是特质不再只是一张晋升门票，**它是你的形状**。

	FSaintMutation SaintMutation;
	FMythicForm MythicForm;

	/** ⭐ 天使的翼 —— ⚠️ 飞行与「有双翼」是通用的，**样式**按途径走 */
	FString AngelWingName;
	FString AngelWingDesc;

	// --- ⭐⭐ 四维加值（途径模板 §1.5）------------------------------------

	/** ⚠️ 原始份额，**和为 1**。⭐ 实得权重见 `GetAttributeWeight()` */
	float AttributeShares[(int32)EAttribute::Num] = {};

	/** ⭐ 主属性个数 —— ⚠️ 途径自己**声明**，不从份额反推 */
	int32 PrimaryAttributeCount = 1;

	// --- ⭐ 特色区域（M6.3-2b）-------------------------------------------
	//
	//   ⭐ 照文明6：**替换某个标准区域**，生产力成本减半。
	//   ⚠️ 每条途径替换的是**不同**的标准区域 —— ⭐ 于是「信什么神」
	//      第一次影响到了**选址**。
	//   ⏳ 门之钥这一条用户 2026-09-20 明说「待定，建筑那里再考虑」。🔗 H-60

	FString UniqueDistrictName;
	EDistrictType ReplacesDistrict = EDistrictType::HolySite;

	/**
	 * ⏳⏳ 这一条**只配了名字**的占位途径。
	 *
	 * ⚠️⚠️ 为什么要一个显式的标记，而不是"技能是空的就当它是占位"——
	 *    ⭐ 后者会让一条**配漏了的正式途径**被当成占位悄悄放过；
	 *       ⚠️ 而"配漏了"正是这个项目反复栽的那种不报错的坑。
	 */
	bool bContentStub = false;

	/** ⭐ 这一项四维加值的**实得权重** = 原始份额 × 主属性个数乘数 */
	float GetAttributeWeight(EAttribute Attribute) const
	{
		return AttributeShares[(int32)Attribute]
			* GetAttributeShareMultiplier(PrimaryAttributeCount);
	}
};

/**
 * ⭐⭐ 某一级的称号。
 *
 * ⚠️ 不做成 `FPathwayDef` 的成员：⭐ 准神那一级要去查**特质名**
 *    （`GetTraitNameFor`），⚠️ 而那是内容表的事，
 *    不该让结构体反过来依赖内容表。
 */
XWCORE_API FString GetSequenceTitle(const FPathwayDef& Pathway, ESequenceRank Rank);


/**
 * ⭐ 神谱上一条**设计好的**关系。
 *
 * ⚠️ 这些是**固定的**，不随局变 —— 而绝对坐标每局随机（用户定）。
 *    ⭐ 位置全固定的话，每一局外神到达的顺序都一样，
 *       那张星图就退化成了一张背景图。
 */
struct FPantheonRelation
{
	FString A;
	FString B;

	/** true = 天然接近，false = ⚠️ 刻意拉远 */
	bool bNear = true;

	/** ⏳ 为什么 —— 写下来免得以后没人知道这条关系是哪来的 */
	const TCHAR* Reason = TEXT("");
};


namespace XWPantheonContent
{
	/** ⏳ 占位内容表：八位起始神的途径 */
	XWCORE_API const TArray<FPathwayDef>& GetPathways();

	XWCORE_API const FPathwayDef* FindPathway(FName Id);

	/** ⭐ 设计好的相邻/拉远关系（固定，不随局变） */
	XWCORE_API const TArray<FPantheonRelation>& GetRelations();

	// --- ⭐⭐ 神的属性（2026-09-20，🔗 H-54）----------------------------

	/**
	 * ⭐⭐ 这位神开局持有多少神性 —— 按途径查。
	 *
	 * ⭐ 三档：**弱 6000 / 中 6300 / 强 6600**，三柱神 **9000**。
	 *    ⚠️ 极差只有 1.10 —— 用户定「外神应该是差不多的区间」。
	 *
	 * ⚠️ 表外的途径返回**外神中档** —— ⭐ 将来加神时至少不会是 0
	 *    （神性为 0 会让 `GetLucidity()` 直接判它是古神，而且**不报错**）。
	 */
	XWCORE_API float GetGodDivinity(FName Pathway);

	/**
	 * ⭐⭐ 这位神的四维 —— **由途径份额算出来，不是查表查出来的**。
	 *
	 * ⭐ 与 `GetSequenceTitle` 同一条思路：内容表里只填份额，
	 *    ⚠️ 逐个写死 36 个数字的话，改份额时迟早有人忘了同步。
	 *
	 * @param Pathway  它走哪条途径 —— ⚠️ 份额从这里取
	 * @param Tier     外神档还是三柱神档
	 */
	XWCORE_API FAttributes GetGodAttributes(FName Pathway, const FGodAttributeTier& Tier);
}
