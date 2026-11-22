// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "World/CombatParams.h"

struct FPerson;

/**
 * ============================================================================
 * 战斗数值（2026-09-19 阶段 6 重写本段）
 * ============================================================================
 *
 * 【这个文件现在收什么】
 *
 *   **战斗规则的可调参数** —— 伤害公式、城防、队伍上限、回合数、
 *   伤兵与回城恢复、神话形态的乘数。
 *
 *   它**不再收序列的属性**：名额、神性阶梯、维护费、响动
 *   已经搬到 `Entity/SequenceTable.h`。
 *
 * 【原来那一大段说明已经整个作废】
 *
 *   那段讲的是 2026-09-06 的**占位**系统：「攻防血速四个字段 +
 *   你打我一下我打你一下」，以及神的面板 900/600/4500 → 600/300/3000
 *   那次调参。阶段 3~6 之后：
 *
 *   ```
 *   攻 / 防 / 速     →  改读**四维**（力量 / 耐力 / 敏捷）
 *   血上限           →  改用**神性阶梯**（100~2100）
 *   演算规则         →  照搬率土之滨（三层回合 + 三分量伤害）
 *   六张 by-rank 表   →  死的删掉，活的搬进序列表
 *   ```
 *
 *   **神的面板那一段尤其要作废**：那套数字是照旧公式算的，
 *   神现在的神性与四维读内容表（`XWPantheonContent`）。
 *
 * 【仍然成立的两条旧设计】
 *
 *   - 「序列碾压不写成规则，让它从属性差里长出来」（L5-2）
 *     —— 现在由**四维差**承担，而四维靠途径加值拉开（阶段 7）。
 *   - 「取消地形类修正，保留城市类修正」（L5-2）
 *     —— 城防减伤还在（`XWCityDefense::GetWallReduction`，星给），地形修正一个都没有。
 * ============================================================================
 */

/**
 * ⭐ 一个人的战斗面板 —— ⭐⭐ **全部来自四维**：
 *    力量 → 攻，耐力 → 防，敏捷 → 速。
 *
 * ⭐ 序列靠晋升时加的四维（`FAttributes::AddBonus`）拉开攻防。
 *
 * ⭐ 字段名保留 `Attack` / `Defense`：现在分别就是力量、耐力（见下）。
 */
struct FCombatStats
{
	/** ⭐ 攻 —— ⚠️ 现在是**力量**（`EAttribute::Strength`） */
	float Attack = 0.0f;

	/** ⭐ 防 —— ⚠️ 现在是**耐力**；⭐ 比值减伤，不是硬免疫 */
	float Defense = 0.0f;

	/**
	 * ⭐⭐ **当前兵力** —— 伤害公式的第一个乘区，**就是持有的神性**（不超过血上限）。
	 *
	 * ⭐⭐ 率土最要紧的那条性质：
	 *    **兵力既是血、也是输出乘数** —— 掉血 → 输出跟着掉 → 劣势滚雪球。
	 */
	float Troops = 0.0f;

	/**
	 * ⭐⭐ 血上限 —— ⚠️ **就是神性上限**（`FPerson::GetDivinityCeiling`，第一版落地 L5a-3 起是凝聚出来的上限）。
	 *
	 * ⭐ 映射说兵力 = 神性，那么血上限当然等于神性能装到多少 ——
	 *    ⚠️ 于是量级天然对齐，**不用另外标定**。
	 */
	float MaxHealth = 0.0f;

	/** ⭐ 速 —— ⚠️ 现在是**敏捷**。⏳ 目前没有读它的地方（定序直接读四维） */
	float Speed = 0.0f;

	bool IsValid() const { return MaxHealth > 0.0f; }
};



namespace XWCombatStats
{
	/**
	 * ⭐ 按序列算出这个人的战斗面板。
	 *
	 * ⚠️ 个体差异用**这个人自己的稳定散列**，不是随机流 ——
	 *    ⭐ 同一个人每次问到的面板必须一样，
	 *       ⚠️ 否则同一场仗算两遍会得到不同结果。
	 */
	XWCORE_API FCombatStats GetStatsFor(const FPerson& Person,
		const FCombatParams& Params);

	/** ⭐ 这个人每回合要花多少金币养 */
	XWCORE_API float GetUpkeepFor(const FPerson& Person, const FCombatParams& Params);

	/** ⭐ 这个兵力落在哪一档的系数上 */
	XWCORE_API float GetTroopBandCoefficient(float Troops,
		const FCombatParams& Params);

	/**
	 * ⭐⭐ 一次**攻击（物理）**造成多少伤害 —— 2026-09-19 阶段 4 重写。
	 *
	 * ```
	 * 伤害 = 属性基础伤害 + 主伤害
	 *
	 * 属性基础伤害 = 力量 × BaseDamageRoll × 伤害率        ⭐ 完全无视防御
	 * 主伤害      = 兵力 × 区间系数 × 力量 × 伤害率
	 *               × 1/(1 + 耐力 × 防守系数 × 城防加值)
	 * ```
	 *
	 * ⚠️⚠️ **函数改名了**（原 `ComputeDamage`）——
	 *    ⭐ 参数表变了（多了 `BaseDamageRoll` 与 `DamageRate`），
	 *    ⚠️ 不改名的话旧的四参调用**会静默编译过去**，把 `1.0f`
	 *       当成随机数掷值用 —— ⭐⭐ 改名逼每个调用点都被看一遍。
	 *
	 * ⏳ **策略伤害那条通道还没做** —— 普攻是物理，策略伤害的来源全是术式，
	 *    ⚠️ 现在做就是又一个「写好了没人调」。🔗 跟术式一起，阶段 7。
	 *
	 * @param BaseDamageRoll   ⭐ 0.30~0.39 的那一掷 —— ⚠️ 用 `RollBaseDamage` 取
	 * @param DamageRate       ⭐ 伤害率，普攻 = 1.0；⏳ 术式带自己的（阶段 7）
	 */
	XWCORE_API float ComputeAttackDamage(const FCombatStats& Attacker,
		const FCombatStats& Defender, const FCombatParams& Params,
		float BaseDamageRoll, float DamageRate = 1.0f);

	/**
	 * ⭐⭐⭐ 「受 X 属性影响」的缩放。
	 *
	 * ⚠️ 两个重载对应**两种语义**，别混：
	 *   - 无对抗（增益 / 恢复 / 自身增伤）—— 只看施法者
	 *   - 有对抗（减益 / 控制 / 降敌属性）—— 看**双方差值**，且钳得更紧
	 *
	 * ⭐ `EScalingAttribute::None` 一律返回 **1.0** ——
	 *    ⚠️ 那不是「没加成」，是「这条术式本来就不产生数值」。
	 */
	XWCORE_API float GetAttributeScale(const FAttributes& Caster,
		EScalingAttribute Scaling, const FCombatParams& Params);

	XWCORE_API float GetContestedScale(const FAttributes& Caster,
		const FAttributes& Target, EScalingAttribute Scaling,
		const FCombatParams& Params);
}
