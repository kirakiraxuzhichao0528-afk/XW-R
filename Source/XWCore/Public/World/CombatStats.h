// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "World/CombatParams.h"

struct FPerson;

/**
 * ============================================================================
 * 战斗数值
 * ============================================================================
 *
 * 【这个文件收什么】
 *
 *   **战斗规则的可调参数** —— 伤害公式、城防、队伍上限、回合数、
 *   伤兵与回城恢复、神话形态的乘数。
 *
 *   序列的属性（名额、神性阶梯、维护费、响动）在 `Entity/SequenceTable.h`。
 *
 *   ```
 *   攻 / 防 / 速     →  读**四维**（力量 / 耐力 / 敏捷）
 *   血上限           →  **神性上限**
 *   伤害             →  照率土之滨（兵力基础伤害 + 主伤害）
 *   ```
 *
 *   神的神性与四维读内容表（`XWPantheonContent`）。
 *
 * 【两条设计】
 *
 *   - 序列碾压不写成规则，让它从属性差里长出来 —— 由**四维差**承担，四维靠途径加值拉开。
 *   - 没有地形类修正，保留城市类修正 —— 城防减伤（`XWCityDefense::GetWallReduction`，星给）。
 * ============================================================================
 */

/**
 * 一个人的战斗面板 —— **全部来自四维**：
 *    力量 → 攻，耐力 → 防，敏捷 → 速。
 *
 * 序列靠晋升时加的四维（`FAttributes::AddBonus`）拉开攻防。
 *
 * 字段名 `Attack` / `Defense` 分别就是力量、耐力（见下）。
 */
struct FCombatStats
{
	/** 攻 —— **力量**（`EAttribute::Strength`） */
	float Attack = 0.0f;

	/** 防 —— **耐力**；比值减伤，不是硬免疫 */
	float Defense = 0.0f;

	/**
	 * **当前兵力** —— 伤害公式的第一个乘区，**就是持有的神性**（不超过血上限）。
	 *
	 * 率土最要紧的那条性质：
	 *    **兵力既是血、也是输出乘数** —— 掉血 → 输出跟着掉 → 劣势滚雪球。
	 */
	float Troops = 0.0f;

	/**
	 * 血上限 —— **就是神性上限**（`FPerson::GetDivinityCeiling`，凝聚出来的上限）。
	 *
	 * 映射说兵力 = 神性，那么血上限当然等于神性能装到多少 ——
	 *    于是量级天然对齐，**不用另外标定**。
	 */
	float MaxHealth = 0.0f;

	/** 速 —— **敏捷**。⏳ 没有读它的地方（定序直接读四维） */
	float Speed = 0.0f;

	bool IsValid() const { return MaxHealth > 0.0f; }
};



namespace XWCombatStats
{
	/**
	 * 算出这个人的战斗面板（四维、神性、神话形态）。
	 *
	 * ⚠️ 不读随机流 —— 同一个人每次问到的面板必须一样，
	 *    否则同一场仗算两遍会得到不同结果。
	 */
	XWCORE_API FCombatStats GetStatsFor(const FPerson& Person,
		const FCombatParams& Params);

	/** 这个人每回合要花多少金币养 */
	XWCORE_API float GetUpkeepFor(const FPerson& Person, const FCombatParams& Params);

	/** 这个兵力落在哪一档的系数上 */
	XWCORE_API float GetTroopBandCoefficient(float Troops,
		const FCombatParams& Params);

	/**
	 * 一次攻击造成多少伤害（策略伤害由调用方把四维换成智力后同样走这里）。
	 *
	 * ```
	 * 伤害 = 兵力基础伤害 + 主伤害
	 *
	 * 兵力基础伤害 = 兵力 × TroopBaseDamageRate                完全无视防御
	 * 主伤害      = 兵力 × 区间系数 × 力量 × 伤害率 × MainDamageScale
	 *               × 1/(1 + 耐力 × 防守系数) × (BaseDamageRoll / 中值)
	 * ```
	 *
	 * 城防减伤不在这里，挨打的人在城里时由 `CombatAction.cpp` 另乘。
	 *
	 * @param BaseDamageRoll   0.30~0.39 的那一掷 —— 用 `RollBaseDamage` 取
	 * @param DamageRate       伤害率，普攻 = 1.0；术式带自己的
	 */
	XWCORE_API float ComputeAttackDamage(const FCombatStats& Attacker,
		const FCombatStats& Defender, const FCombatParams& Params,
		float BaseDamageRoll, float DamageRate = 1.0f);

	/**
	 * 「受 X 属性影响」的缩放。
	 *
	 * ⚠️ 两个重载对应**两种语义**，别混：
	 *   - 无对抗（增益 / 恢复 / 自身增伤）—— 只看施法者
	 *   - 有对抗（减益 / 控制 / 降敌属性）—— 看**双方差值**，且钳得更紧
	 *
	 * `EScalingAttribute::None` 一律返回 **1.0** ——
	 *    那不是「没加成」，是「这条术式本来就不产生数值」。
	 */
	XWCORE_API float GetAttributeScale(const FAttributes& Caster,
		EScalingAttribute Scaling, const FCombatParams& Params);

	XWCORE_API float GetContestedScale(const FAttributes& Caster,
		const FAttributes& Target, EScalingAttribute Scaling,
		const FCombatParams& Params);
}
