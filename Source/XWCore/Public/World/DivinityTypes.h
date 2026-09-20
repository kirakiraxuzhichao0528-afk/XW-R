// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/PersonTypes.h"

class FReasonPool;

/**
 * ============================================================================
 * 神性的承载与失控（系统 B，设计文档 L2-4）
 * ============================================================================
 *
 * 【一句话】
 *   人体是容器，理性是把神性按在容器里的力量，按不住就失控。
 *
 * 【账目】
 *   吸收 N 点神性  →  当前理性 −N，那 N 点转为**绑定态**
 *   所以：体内神性 ≡ BoundReason，是 1:1 的，不需要第二个字段。
 *
 * 【失控的两条路】（2026-08-31 定）
 *
 *   硬触发   当前理性 < 这次要吸收的量        →  **当场**失控
 *   软积累   载荷率长期偏高，压力攒满阈值      →  失控
 *
 *   前者是一口噎死，后者是慢性中毒。
 *   只有硬触发的话，"把神性全堆在少数强者身上"不会有任何代价 ——
 *   而那恰恰是玩家最想做的事，必须有长期成本。
 *
 * 【⭐ 失控不是一次性把神性全吐出来】
 *   失控 = **失去对体内神性的控制**，神性从此每回合持续外泄。
 *
 * 【⭐⭐ 恢复的条件只有一条，不需要外力】（2026-08-31 用户修订）
 *
 *       当前理性 >= 体内神性     →  重新接管，恢复
 *
 *   道理很直白：**外泄本来就是因为理性不足**。
 *   那么只要神性泄到理性重新压得住的程度，失控自然就该停止。
 *   不需要"必须有安抚物"这种额外条件。
 *
 * 【⭐⭐ 那为什么不会"刚失控泄一下就好了"】
 *
 *       因为**失控期间会持续烧掉理性**。
 *
 *   失控者的行为本身（狂乱、被神性支配）大幅消耗理性，
 *   而消耗掉的理性一律回归犹格。烧的量与**体内剩余神性**成正比 ——
 *   神性越多，狂乱越剧烈，理性越攒不起来。
 *
 *   这条设计同时解掉两个问题：
 *     · 不会秒恢复：神性多的时候烧得比恢复得快，人会长期陷在失控里
 *     · 不会永久卡死：泄空后燃烧停止，理性自然回升，人一定能缓过来
 *
 *   ⚠️ 早先的方案是"必须被安抚物压制才能恢复"，那会造出**死锁**：
 *      压制若阻止外泄，体内神性永不下降，也就永远达不到恢复条件。
 *      现在安抚物只是**加速**，不再是恢复的必要条件。
 * ============================================================================
 */

/**
 * ⚠️⚠️ 占位数值。语义是认真的，数字待平衡。
 *
 * ⚠️⚠️ **2026-09-21：神性稳定度（软积累那一路）整个删除**（用户定）——
 *    原先这里还有 `SafeLoadRatio` / `StrainPerTurnAtFullLoad` /
 *    `StrainThreshold` / `StrainDecayPerTurn` / `StrainAfterRecoveryRatio`，
 *    ⭐ 现在失控**只剩硬触发**：装不下就当场失控（`CanAbsorbDivinity`）。
 *    ⭐⭐ 于是「角色的神性上限看的是持有者理性」这句话是字面成立的。
 */
struct FDivinityRogueParams
{
	/**
	 * 失控者每回合泄掉体内神性的比例。
	 * 至少泄 MinRogueLeak，否则残量很小时会拖成无限长的尾巴。
	 */
	float RogueLeakRatioPerTurn = 0.25f;
	float MinRogueLeak = 1.0f;

	/**
	 * 失控的**人**外泄时波及几环。⚠️ 占位 2 环。
	 *
	 * ⚠️ 半径最终是**由源决定**的（用户："根据外泄单位的不同"），
	 *    所以它是 FDivinityLeak 自带的字段，不是传播代码里的常数。
	 *    这里只是"人"这一类源的取值；M3 的神性设施、M6 的地标会有各自的数，
	 *    到时候不需要动传播代码一行。
	 */
	int32 RogueLeakRadius = 2;

	/**
	 * ⭐⭐ 失控期间每回合烧掉多少理性 = 这个比例 × 体内剩余神性。
	 *
	 * 这是**唯一**阻止"刚失控泄一下就恢复"的机制。⚠️ 占位数值。
	 *
	 * ⚠️ 挂在**体内剩余神性**上而不是固定值，是刻意的：
	 *      · 神性多时烧得比恢复得快 → 人长期陷在失控里，救援有真实难度
	 *      · 泄空后燃烧归零        → 理性自然回升，人一定能缓过来，不会永久卡死
	 *    改成固定值就会失去后一半，出现"永远失控的空壳"。
	 *
	 * ⚠️ 烧掉的理性一律**回归犹格**，不是凭空消失 —— 守恒。
	 */
	float RogueReasonBurnRatio = 0.5f;
};


/** 一次吸收神性的结果 */
enum class EDivinityAbsorbResult : uint8
{
	/** 接住了 */
	Absorbed = 0,

	/** ⭐ 接不住，当场失控（硬触发） */
	Overloaded,

	/** 本来就已经是失控状态，神性直接穿过去，不进入身体 */
	AlreadyRogue,

	/** 量为 0 或人无效，什么也没发生 */
	Ignored,

	Num
};


namespace XWDivinity
{
	/**
	 * ⭐⭐ 吸收 Amount 点神性 —— **装进盒子，不烧理性**。
	 *
	 * ⭐ 理性容量是盒子大小，神性装进去就占住一格；
	 *    容量本身**不因吸收而减少**。
	 *
	 * 成功：绑定理性 +Amount（= 体内神性 +Amount），当前理性不动。
	 * 失败：**当场失控**，且这份神性不会进入身体（由调用方决定它去哪）。
	 *
	 * ⚠️⚠️ **神目前没有任何理性来源** —— ⭐ 承载神性不再给神分一笔，
	 *    而替代品「献祭含有理性的存在」还没做。🔗 H-5。
	 *
	 * @param OutOverflow 没能被吸收的量。失控时等于 Amount，成功时为 0
	 */
	XWCORE_API EDivinityAbsorbResult AbsorbDivinity(FPerson& Person, float Amount,
		const FDivinityRogueParams& Params, float& OutOverflow);

	/**
	 * 让一个人失控。
	 * 体内神性**不清空** —— 见文件头，持续外泄才让"可逆"有意义。
	 * 已经失控的人调用它无副作用。
	 */
	XWCORE_API void GoRogue(FPerson& Person);

	/**
	 * 失控者这一回合泄出多少神性。
	 *
	 * 会就地扣减 BoundReason，并把等额的理性**归还犹格**
	 * —— 神性离体，绑定它的那份理性就回到犹格，不回个人。
	 *
	 * @return 泄出的神性量。0 表示体内已经空了
	 */
	XWCORE_API float TickRogueLeak(FPerson& Person, FReasonPool& Pool,
		const FDivinityRogueParams& Params);

	/**
	 * ⭐⭐ 失控期间烧掉的理性。**回归犹格**，不是凭空消失。
	 *
	 * 这是阻止"刚失控泄一下就恢复"的唯一机制，见文件头。
	 * @return 实际烧掉的量
	 */
	XWCORE_API float TickRogueReasonBurn(FPerson& Person, FReasonPool& Pool,
		const FDivinityRogueParams& Params);

	/**
	 * 这个人此刻的**有效**理性上限 = 天赋容量 + 安抚物加成。
	 *
	 * ⭐ 安抚物的「临时提高理性上限」这一效果，全部作用就在这个函数里。
	 *    它直接决定了恢复门槛能不能达到 —— 见 CanRecoverFromRogue。
	 */
	XWCORE_API float GetEffectiveReasonCapacity(const FPerson& Person,
		const FAppeasementEffect& Effect);

	/**
	 * ⭐⭐ 能否从失控中恢复。
	 *
	 *       当前理性 >= 体内神性
	 *
	 * **不需要任何外力。** 外泄本来就是因为理性不足，
	 * 那么理性重新压得住体内的神性时，失控自然就该停止。
	 *
	 * ⚠️ 注意"当前理性"的上限是 **有效容量 − 体内神性**，
	 *    所以没有安抚物时这个条件等价于「载荷率 <= 0.5」——
	 *    必须泄到半载才救得回来。
	 *    而安抚物的 +上限加成会直接抬高这条线，
	 *    于是**能救回一个还带着神性的人**，而不是一个被掏空的人。
	 *    这是安抚物最值钱的地方。
	 */
	XWCORE_API bool CanRecoverFromRogue(const FPerson& Person);

	/** 执行恢复。不检查条件，调用方先问 CanRecoverFromRogue */
	XWCORE_API void RecoverFromRogue(FPerson& Person, const FDivinityRogueParams& Params);
}
