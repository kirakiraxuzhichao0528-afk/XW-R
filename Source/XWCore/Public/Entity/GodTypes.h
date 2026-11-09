// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/PersonTypes.h"

// ⭐ 术式的效果指令表（阶段 7b-3）
#include "Entity/SkillOps.h"

// ⭐ 特色区域要说清楚它**替换哪个标准区域**（M6.3-2b）
#include "Entity/DistrictTypes.h"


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
 * 【有理智、没有理智】（2026-11-07 用户定，世界构造第四节：没有清醒度这个设定了）
 *
 *   所有神一样：理性到理智线（`Reason.SanityLine`，暂定 1 万）就有理智，否则没有（`FGod::IsLucid`）。
 *   神怎么说话、怎么表现，不在代码里分档，交给大模型（之后设计）。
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
 *                       不是为了配数值定出来的。⏳ 本体未落地（🔗 Q-033）
 *     奈亚拉托提普   潜伏的伪装者，社交推理（L5-4）。⏳ 未落地（🔗 Q-033）
 *
 * ⭐⭐ **阿撒托斯另占一个位置**，而且不是「一位神」：
 *      ⭐ 响动的终点 —— 祂醒来就是结局（L1-4）；
 *      ⭐⭐ 以及**神性的来源** —— CB-2 / CB-3「神性整个不守恒」的全部理由
 *         就是它来自阿撒托斯，而**世界就是阿撒托斯本身**。
 * ============================================================================
 */

/**
 * 神的状态。实体不重建，只是状态在演进。
 * 旧日 / 古神只看理性到没到理智线（`IsLucid`，2026-11-07 起；原来看理性 ÷ 神性）；第一版落地 L5c 起不再跌回旧日。
 */
enum class EGodState : uint8
{
	/** 外神 / 旧日：理性没到理智线 */
	Outer = 0,

	/** 古神：理性到了理智线。第一次成为古神时分化特质 */
	Elder,

	/** ⚠️ 已陨落。神性释放，不灭 */
	Fallen,

	Num
};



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
 *     1. `Star` 的响动"打折"—— ⭐ 没有"全额"可打折了。🔗 Q-041
 *
 *   ⏳ 神会死，但会是另一套设计。🔗 已关的挂起
 */
enum class EGodPresence : uint8
{
	/** ⭐ 场外 —— 还在星图深处朝原点逼近。⚠️ 不产生响动，也不能被信奉 */
	Beyond = 0,

	/**
	 * ⭐⭐ 以**星辰**的方式寄居在天空（用户 2026-09-05 定）。
	 *
	 * ⚠️ 它已经到了，但**落不了地** —— ⭐ 这是唯一的"到了"。
	 */
	Star,

	/** 在地上（2.0 落地 B0-6 加回，原 `Walking` 2026-09-19 删）：内层屏障撤了以后，外神从天上落地（降临 B9 做）；同时到四位阿撒托斯苏醒（B0-7） */
	Earth,

	Num
};



/**
 * ⭐ 某条途径分化出的特质叫什么（2026-09-04 用户核对通过的八个名字）。
 *
 * ⚠️ 表里没有的途径会返回一个**看得出没配名字**的串 ——
 *    ⭐ 别静悄悄地给个漂亮的默认名，那样新加的神会一直没人发现漏配了。
 */
XWCORE_API FString GetTraitNameFor(FName Pathway, int32 Index);



/** 一位神 */
struct FGod
{
	FString Name;

	/** ⭐ 神 : 途径 = 1 : 1（L5-1） */
	FName Pathway;

	EGodState State = EGodState::Outer;

	/**
	 * ⭐⭐⭐ **以它为主信仰的那个文明**（XY-1，2026-09-21 改名）。
	 *
	 * ⚠️⚠️ 原名 `BelieverCivilization`。改名是**故意让编译器报错**的 ——
	 *    多信仰上线之后「信奉它的文明」不再只有一个，
	 *    ⭐ 留着旧名字的话，每一处读它的代码看上去都还对，
	 *       ⚠️ 而实际上它们从「全部信徒」悄悄变成了「主信徒」。
	 *
	 * 【⭐⭐ 排他的是**主信仰**，不是信仰】（2026-09-21 用户定）
	 *
	 *   > 用户原话：「一位神能不能同时被多个文明当次要信仰来信 **可以**。
	 *   >   **主信仰建立文明具有排他**，例如信仰 1 的人首先建立文明，
	 *   >   那其他人只能主信仰其他神建立城市和文明」
	 *
	 * ```
	 * PrimaryBeliever      ⭐ 至多一个   —— 谁用它建了文明，这个位置就占住了
	 * ```
	 * ⚠️ 2026-09-23：次信仰整个删了，所以现在只剩这一个位置。
	 *
	 * 【⚠️⚠️ 为什么排他这一条必须留着】
	 *
	 *   `IsUnclaimed()` 只看这一个字段，而它身上挂着一条设计：
	 *   ⭐⭐ **「场上有多少无主之神」就是「新文明的供给量」**（L1-0）。
	 *
	 *   ⚠️⚠️ 要是把主信仰也放开成 N:N，九位神、每个文明信 2~3 个 →
	 *      **全世界只会剩下 3 个文明**，⭐ 而且不报任何错，
	 *      症状只是"这局文明特别少"。
	 *
	 * ⚠️ **可以为空** —— 那就是「无主」，等着被新诞生的文明重新信奉。
	 */
	FCivilizationHandle PrimaryBeliever;

	// ⚠️⚠️ 2026-09-23：`SecondaryBelievers`（文明级次信仰）**整个删除**。
	//
	//   用户原话：「单文明确实**只能信仰单神**，次信仰在我的世界观里太奇怪了」。
	//   它本来就**零调用方** —— `AddSecondaryFaith` 从来没有被谁调过。
	//   替代品是**神赐术式 6 选 1**（旧 H-121）：多样性从「信几位神」搬到「选哪条术式」。
	//
	//   注意：**个人**的信仰本来就是单个（`FPerson::MainGod` 是单句柄），
	//   所以这次删的只有文明那一层。城里出现信别的神的人靠**移民与征服**，
	//   `Loyalty.cpp` 的信仰压力数的就是那个，**不受影响**。


	/** ⭐ 它现在在地上有投影吗（⚠️ 没有 = 不发呓语） */

	/** ⭐ 它持有多少神性。⚠️ 神性守恒要把它算进去（M6.7） */
	float Divinity = 0.0f;

	/** 出生时定的神性上限（第一版落地 L5a-2）：开局的神性；吸收理性后上限 = 它 + 理性 × `GodReasonToCap`（`XWDivinityFlow::GetGodCap`） */
	float BaseCap = 0.0f;

	/** 这一局从犹格文明的人身上拿到了多少理性（人死、献上；第一版落地 L5c：扶持别的神的读数，长跑统计与观察层读） */
	float ReasonFromYog = 0.0f;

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
	 * ⭐⭐ 它的四维（2026-09-20，🔗 旧 H-54）。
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

	/** ⭐ 玩家自己那位 —— 犹格。⚠️ 万能兼容不受神谱距离限制 */
	bool bIsPlayerGod = false;


	// --- ⭐⭐ 降临（M6.6，2026-09-05 用户定）--------------------------------

	/**
	 * ⭐⭐ 它**在哪儿** —— ⚠️ 与 `State` **正交**，别合并（见 `EGodPresence`）。
	 *
	 * ⚠️⚠️ **谁在场外由 `CreatePantheon` 决定，不是内容表**（M6.6-R）——
	 *    ⭐ 真开局里**所有神都从宇宙来**，只有犹格在场；
	 *       而测试用的直开局会把前 N 位拉到场上绑给文明。
	 */
	EGodPresence Presence = EGodPresence::Star;

	/** ⭐ 被驱逐过几次 —— ⏳ 将来可以让它一次比一次难谈 */
	int32 BanishCount = 0;
	/** 外层外的外神：`OuterGodsBeyond.csv` 的 Id（旧日、犹格是空的；2.0 落地 B9-3） */
	FName OuterId;
	/** 第几批（6 位轮完、莎布还在就从头再来一批，强度上浮；B9-4） */
	int32 OuterRound = 0;
	/** 在地上（`Earth`）时落在哪一格（B9-2、B9-4） */
	int32 EarthTile = INDEX_NONE;
	/** 古神：内层撤时缠住的那位旧日，一直缠到结局（B9-2；世界构造第五节） */
	FGodHandle Binding;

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

	/**
	 * ⭐ 「无主」= **没有信徒文明，等着被人信奉**。
	 *
	 * ⚠️⚠️ **犹格永远不算无主**（M6.6-4 实测踩到）。
	 *
	 *   ⭐ 它没有 `PrimaryBeliever` 是因为它**是玩家自己**，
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
		//      （`PrimaryBeliever` 已经有值），而不是“犹格天生不可被信奉”。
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
		//      ⚠️ 犹格被 AI 绑上之后账到底对不对，**现在能看到数**了。
		// ⚠️⚠️ XY-1：只看 `PrimaryBeliever`。⭐ **有次信徒也仍然算无主** ——
		//    用户 2026-09-21 定「主信仰建立文明具有排他」，
		return Presence != EGodPresence::Beyond
			&& !PrimaryBeliever.IsSet()
			&& State != EGodState::Fallen;
	}
	bool IsAlive() const { return State != EGodState::Fallen; }
	/** 外层外的外神（`OuterGodsBeyond.csv` 一行；2.0 落地 B9-3）：没有途径、信徒，不参与理性池 */
	bool IsBeyondOuter() const { return !OuterId.IsNone(); }

	/** 有没有理智：理性到了理智线（`Reason.SanityLine`，所有神一样，2026-11-07 用户定，世界构造第四节；取代原来的清醒度 = 理性 ÷ 神性） */
	bool IsLucid(float SanityLine) const { return Reason >= SanityLine; }

	friend FArchive& operator<<(FArchive& Ar, FGod& God)
	{
		Ar << God.Name;
		Ar << God.Pathway;

		uint8 StateRaw = (uint8)God.State;
		Ar << StateRaw;
		if (Ar.IsLoading()) { God.State = (EGodState)StateRaw; }

		// ⚠️⚠️ XY-1（2026-09-21）：`PrimaryBeliever` 改名 `PrimaryBeliever`，
		//    ⚠️ 2026-09-23：`SecondaryBelievers` 已删 —— 存档状态版本 17 → 18。
		Ar << God.PrimaryBeliever;
		Ar << God.Divinity;
		Ar << God.Reason;

		// ⚠️⚠️ 2026-09-20 新增 —— ⭐ **存档布局变了，旧档读不了**。🔗 旧 H-21
		Ar << God.Attributes;

		Ar << God.PantheonPosition;
		Ar << God.bIsPlayerGod;

		// ⭐ 降临（M6.6）
		uint8 PresenceRaw = (uint8)God.Presence;
		Ar << PresenceRaw;
		if (Ar.IsLoading()) { God.Presence = (EGodPresence)PresenceRaw; }

		Ar << God.BanishCount;
		Ar << God.bDivinityReleased;   // ⭐ 神性释放过了（M6.7）
		Ar << God.BaseCap;             // 出生上限（第一版落地 L5a-2）—— 147 → 148
		Ar << God.ReasonFromYog;       // 从犹格文明的人身上拿到的理性（第一版落地 L5c）—— 150 → 151
		Ar << God.OuterId;             // 外层外的外神（2.0 落地 B9-3）—— 187 → 188
		Ar << God.OuterRound;
		Ar << God.EarthTile;            // 2.0 落地 B9-2、B9-4 —— 188 → 189
		Ar << God.Binding;

		// ⚠️⚠️ XY-4（2026-09-21）：呓语投影格 —— ⭐ SaveStateVersion 8 → 9
		return Ar;
	}
};


/**
 * ============================================================================
 * ⭐⭐ 术式（2026-09-20 重做 —— 途径模板）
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
//      **来源术式类型**筛（参照 §3-五 点名的六项检查之一），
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
 * ⭐⭐ 一条术式。
 *
 * ⏳ `Effect` 现在是**文本** —— ⚠️ 效果系统骨架没有任何可执行内容（🔗 旧 H-58），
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

	/** ⭐ 发动几率。⚠️ 指挥术式**不掷**，填 1.0 */
	float Probability = 1.0f;

	EScalingAttribute ScalingAttribute = EScalingAttribute::None;

	/**
	 * ⭐ 准备回合数，0 = 不需要准备。
	 *
	 * ⚠️ 它是**术式的属性**不是一条指令 —— 参照拆解 §10：
	 *    「准备术式需要**独立状态机**」。
	 * ⏳ 本作还没有准备回合的实现（🔗 旧 H-58），⭐ 字段先占住。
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
 * ⭐⭐ 术式槽**总共 4 个**（旧 H-46，2026-09-20 定）：
 *
 * ```
 * 槽 1  途径主技能   初阶就有，三档投射
 * 槽 2  中立池
 * 槽 3  中立池
 * 槽 4  领域（指挥）  ⚠️ 智天使及以上才开
 * ```
 *
 * ⭐⭐ **圣徒异化与神话形态不占槽** —— 照率土「宝物与战法是两套」。
 * ⚠️ 塞进技能槽的话，圣徒要在「异化」和「一个术式」之间二选一，
 *    ⭐ 而异化是**形态跃迁的标志**，不该跟一个术式抢位置。
 *
 * ⏳ ⚠️ 槽 2 / 3 的**中立池还不存在** —— 🔗 旧 H-58 那一批内容里。
 */
inline constexpr int32 GetSkillSlotCount() { return 4; }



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

// ---------------------------------------------------------------------------
// ⭐⭐ 神的四维（2026-09-20 用户定，🔗 旧 H-54）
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

	/** ⭐ 按途径份额分配的预算 —— 对应凡人那头晋升时加的四维（人现在由吃的安抚物给，ER-6-11g） */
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


/**
 * 一条途径（数据表 `Pathways.csv`，2026-10-23 从代码搬过去）。
 * 主技能、神话形态、六阶战斗外能力、翼、称号三件套这些旧内容同日删掉：重做后没人读（术式在 `SignatureSkills.csv`，天使异化在 `Mutations.csv`）
 */
/** 地形特色「走不了的地形放开到哪」（`Pathways.csv` 的 `WalkScope`，2.0 落地 B2-12，用户 11-08 定） */
enum class EHomeWalkScope : uint8
{
	None = 0,
	/** 只限本国领土里的那几格（哈斯塔的山） */
	OwnTerritory,
	/** 本国没点亮「近海航行」（能力 `CoastalWading`）时只限本国领土，点亮以后哪里都行（克苏鲁的海岸与深海） */
	OwnUntilWading,

	Num
};

XWCORE_API const TCHAR* GetHomeWalkScopeId(EHomeWalkScope Scope);

struct FPathwayDef
{
	FName Id;

	/** 途径名、神名：文字表 `God.<Id 去掉 Path.>.Name / God`，切语言时重填 */
	FString DisplayName;
	FString GodName;

	// --- ⭐⭐ 四维加值（途径模板 §1.5）------------------------------------

	/** ⚠️ 原始份额，**和为 1**。⭐ 实得权重见 `GetAttributeWeight()` */
	float AttributeShares[(int32)EAttribute::Num] = {};

	/** ⭐ 主属性个数 —— ⚠️ 途径自己**声明**，不从份额反推 */
	int32 PrimaryAttributeCount = 1;

	/** 不生成神（`Pathways.csv` 的 `NoGod`，2.0 落地 B1-1）：途径照样能查（术式、打法、序列），但开局不造这位神、不出特质 */
	bool bNoGod = false;

	/** 王位怎么接（`Pathways.csv` 的 `Succession`：Hereditary · Abdication · Election · Divine · Protagonist；2.0 落地 B7-7） */
	FName Succession;

	/** 始祖偏爱的地形（`Pathways.csv` 的 `FounderTerrain`，地形或地貌的英文 Id；2.0 落地 B1-11，世界构造第十四节第 3 条） */
	TArray<FName> FounderTerrain;

	// --- 地形特色（2.0 落地 B2-10，世界构造第十四节「神的差异第二轮」；规则在 `World/HomeTerrain`）---

	/** 偏爱的地形：格的地形、地貌、起伏任一对上就算（`HomeTerrains` / `HomeFeatures` / `HomeElevations`）。对上的格走路按平地、工作多一份 `HomeYield`、`HomeDisaster` 伤害减半 */
	TArray<ETerrainType> HomeTerrains;
	TArray<EFeatureType> HomeFeatures;
	TArray<EElevationType> HomeElevations;
	/** 照常谁都走不了、对这位神的人放开的地形与起伏（`WalkOn`：克苏鲁的海岸与深海、哈斯塔的山） */
	TArray<ETerrainType> WalkTerrains;
	TArray<EElevationType> WalkElevations;
	/** 放开到哪（`WalkScope`） */
	EHomeWalkScope WalkScope = EHomeWalkScope::None;
	/** 在偏爱的地形工作时多一份的产出（`YieldBonus`）；`Num` = 不给 */
	EYieldType HomeYield = EYieldType::Num;
	/** 偏爱的地形上伤害减半的灾害（`DisasterHalf`，灾害的英文 Id）；空 = 不减 */
	FName HomeDisaster;

	/** 这一格是不是这位神偏爱的地形 */
	bool IsHomeTile(const FTile& Tile) const
	{
		return HomeTerrains.Contains(Tile.Terrain) || (Tile.Feature != EFeatureType::None && HomeFeatures.Contains(Tile.Feature)) || HomeElevations.Contains(Tile.Elevation);
	}

	// 特色区域（替换哪种、名字、造价）不在这里：在 `GodDistricts.csv`（`World/GodDistricts`，神的专属区域 2026-11-01）


	/** ⭐ 这一项四维加值的**实得权重** = 原始份额 × 主属性个数乘数 */
	float GetAttributeWeight(EAttribute Attribute) const
	{
		return AttributeShares[(int32)Attribute]
			* GetAttributeShareMultiplier(PrimaryAttributeCount);
	}
};



/**
 * ⭐ 神谱上一条**设计好的**关系。
 *
 * ⚠️ 这些是**固定的**，不随局变 —— 而绝对坐标每局随机（用户定）。
 *    ⭐ 位置全固定的话，每一局外神到达的顺序都一样，
 *       那张星图就退化成了一张背景图。
 */
struct FPantheonRelation
{
	/** 两条途径的 Id（`Path.X`）—— 不用神名：神名随语言变 */
	FString A;
	FString B;

	/** true = 天然接近，false = ⚠️ 刻意拉远 */
	bool bNear = true;

	/** 为什么 —— 写下来免得以后没人知道这条关系是哪来的 */
	FString Reason;
};


namespace XWPantheonContent
{
	/** 途径表（`Pathways.csv`），九位神各一条 */
	XWCORE_API const TArray<FPathwayDef>& GetPathways();

	XWCORE_API const FPathwayDef* FindPathway(FName Id);

	/**
	 * ⭐⭐ 这位神的**神话古文明名**（XY-8，2026-09-21 用户定）。
	 *
	 * > 用户：「这个文明的名称可以建一个**神话古文明表**，最好是原本就和我们的
	 * >   外神对应的，比如**克苏鲁和拉莱耶**」
	 *
	 * ⭐ 用户同时定：**首都与文明同名**（拉莱耶文明的首都就叫拉莱耶）。
	 *
	 * ⚠️ 犹格索托斯那一行「亚狄斯」是**暂用**（用户原话）—— ⭐ 原典里犹格没有固定居所。
	 *
	 * ⚠️⚠️ 表外的途径返回**空串** —— ⭐ 调用方据此退回占位名并**出声**，
	 *    别在这里给个漂亮的默认名：那样新加的神会一直没人发现漏配了。
	 */
	XWCORE_API FString GetAncientCivilizationName(FName PathwayId);

	/** 设计好的相邻 / 拉远关系（`PantheonRelations.csv`，固定，不随局变） */
	XWCORE_API const TArray<FPantheonRelation>& GetRelations();

	// --- ⭐⭐ 神的属性（2026-09-20，🔗 旧 H-54）----------------------------

	/**
	 * ⭐⭐ 这位神开局持有多少神性 —— 按途径查。
	 *
	 * ⭐ 三档：**弱 6000 / 中 6300 / 强 6600**，三柱神 **9000**。
	 *    ⚠️ 极差只有 1.10 —— 用户定「外神应该是差不多的区间」。
	 *
	 * ⚠️ 表外的途径返回**外神中档** —— ⭐ 将来加神时至少不会是 0
	 *    （神性为 0 的神打不了仗）。
	 */
	XWCORE_API float GetGodDivinity(FName Pathway);

	/**
	 * ⭐⭐ 这位神的四维 —— **由途径份额算出来，不是查表查出来的**。
	 *
	 * ⭐ 内容表（`Pathways.csv`）里只填份额，
	 *    ⚠️ 逐个写死 36 个数字的话，改份额时迟早有人忘了同步。
	 *
	 * @param Pathway  它走哪条途径 —— ⚠️ 份额从这里取
	 * @param Tier     外神档还是三柱神档
	 */
	XWCORE_API FAttributes GetGodAttributes(FName Pathway, const FGodAttributeTier& Tier);
}
