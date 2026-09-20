// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CombatStats.h"

namespace XWCombat
{

FCombatStats GetStatsFor(const FPerson& Person, const FCombatParams& Params)
{
	FCombatStats Stats;

	// --- ⭐⭐ 攻 / 防 / 速 **读四维** ---
	//
	//   ⚠️⚠️ **过渡态**：途径加值还没接（🔗 阶段 7 / H-35），
	//      ⭐⭐ 所以**现在序列完全不影响攻防** ——
	//      力量成长高的凡人比天使之王能打。
	//      ⭐ 等 `FAttributes::AddBonus` 那条链接上，这条自己正过来。
	//
	//   ⭐ 个体差异由四维自己带（出生滚成长 0.1~3.5），不再另叠一层。
	Stats.Attack    = Person.Attributes.Get(EAttribute::Strength);
	Stats.Defense   = Person.Attributes.Get(EAttribute::Endurance);
	Stats.Speed     = Person.Attributes.Get(EAttribute::Agility);

	// --- ⭐⭐ 血上限 = **神性上限**（2026-09-19 阶段 4 改）---
	//
	//   ⚠️⚠️ 原来查 `HealthByRank`（凡人 10、天使之王 2000），
	//      ⭐ 而四维是 `基准 10 × 成长 0.1~3.5` ≈ 1~35 ——
	//      ⚠️⚠️ **两个量级根本对不上**：一下伤害 ≈ 10，正好等于凡人满血，
	//         ⭐⭐ 实测就是**一下秒杀**（观测读数从 15 下挥击掉到 1 下）。
	//
	//   ⭐⭐ 修法不是调 `HealthByRank`，是**认下「血上限就是神性上限」**：
	//      映射说兵力 = 神性，那么血上限当然等于神性能装到多少。
	//      ⭐ 于是等 H-52 把兵力真的换成神性时，**量级已经对好了，
	//         不用再标定第二次**。
	//
	//   ⚠️ 不再乘 `IndividualFactor` —— ⭐ 上限是**规则**，不是掷出来的属性；
	//      个体差异由四维（成长）和实际持有的神性提供，⚠️ 不该再叠一层名字散列。
	Stats.MaxHealth = GetDivinityCeilingForRank(Person.Rank);

	// --- ⭐⭐ 当前兵力 ---
	//
	//   ⭐⭐⭐ **兵力就是神性本身**（2026-09-20 R31，🔗 H-52 结案）。
	//
	//   ⚠️ 在这之前它喂的是 `CurrentHealth`（一个临时替身）——
	//      ⭐ 因为 H-49 说没人拿得到神性，直接上神性主伤害恒为 0。
	//   ⭐⭐ 用户 2026-09-20 定「**出生带 10 点神性**」之后那个前提没了，
	//      ⚠️ 于是临时替身整个删掉：**现在只有一个数**。
	Stats.Troops = FMath::Min(Person.GetHeldDivinity(), Stats.MaxHealth);

	// --- ⭐⭐ **失控者：攻 ×1.5，防 ×0.5**（2026-09-06 用户定）---
	//
	//   ⚠️⚠️ 注意方向：**攻是涨的**，不是跌的。
	//      ⭐ 失控不是"变弱"，是**变成一头更危险、更脆的东西** ——
	//         他打得更狠，也更容易被打死。
	//      ⚠️ 我最初写成攻防都打对折，⭐ 那读起来像"失控 = 战斗力下降"，
	//         把这个机制的味道完全弄反了。
	//
	//   ⏳ 另一半（**无差别攻击附近的人**）在 M7.3 —— 那是个行为，不是面板。
	if (Person.bRogue)
	{
		Stats.Attack *= Params.RogueAttackMultiplier;
		Stats.Defense *= Params.RogueDefenseMultiplier;
	}


	// --- ⭐ **神话形态：数据增幅 ×1.5**（M7.3，2026-09-06 用户定）---
	//
	//   > 「神话形态的战斗效果，可以先改成**数据增幅 大概 1.5 倍**吧，占位用」
	//
	//   ⭐ 攻防血速**一起**乘 —— ⏳ 真正的形态规则待设计。
	//   ⚠️⚠️ 它同时让这个人打架**吵得多**（`ClamorMythicForm`）——
	//      ⭐ 「半神形态不是免费的强力按钮」在这里第一次有了战斗侧的落点：
	//         ⚠️ 你变强了，而**整个世界都听见了**。
	if (Person.bMythicFormActive)
	{
		Stats.Attack    *= Params.MythicFormMultiplier;
		Stats.Defense   *= Params.MythicFormMultiplier;
		Stats.MaxHealth *= Params.MythicFormMultiplier;
		Stats.Speed     *= Params.MythicFormMultiplier;

		// ⚠️ 兵力也要跟着洨 —— ⭐ 否则血上限涨了而输出乘区没涨，
		//    ⚠️⚠️ 读起来就是「神话形态更能挨打、但不更能打」。
		Stats.Troops *= Params.MythicFormMultiplier;
	}
	return Stats;
}

float GetUpkeepFor(const FPerson& Person, const FCombatParams& Params)
{
	return GetSequenceUpkeep(Person.Rank);
}

float GetTroopBandCoefficient(float Troops, const FCombatParams& Params)
{
	// ⭐ 分档边界就是神性阶梯（100/300/600/1000/1500）
	constexpr int32 EdgeCount = UE_ARRAY_COUNT(FCombatParams::TroopBandEdges);

	for (int32 Index = 0; Index < EdgeCount; ++Index)
	{
		if (Troops < Params.TroopBandEdges[Index])
		{
			return Params.TroopBandCoefficients[Index];
		}
	}
	return Params.TroopBandCoefficients[EdgeCount];
}

float ComputeAttackDamage(const FCombatStats& Attacker, const FCombatStats& Defender,
	const FCombatParams& Params, float BaseDamageRoll, float DamageRate,
	float DefenderMultiplier)
{
	// ⚠️ 没力量就打不出伤害 —— ⭐ 两个乘区都以它为因子
	if (Attacker.Attack <= 0.0f || DamageRate <= 0.0f) { return 0.0f; }

	// --- ⭐⭐ 零、兵力基础伤害：**只要有兵就有伤害** ---
	//
	//   ⚠️⚠️ 这一项**不受任何其他因素影响** —— ⭐ 不看属性、不看防御、
	//      不受伤害率与增减伤影响。⚠️ 所以它加在最外面，不进任何乘区。
	//
	//   ⭐ 率土实测：兵力 10000 → 约 211。⚠️ 社区读数，非官方公布。
	const float TroopBase =
		FMath::Max(0.0f, Attacker.Troops) * Params.TroopBaseDamageRate;

	// --- ⭐⭐⭐ 「属性基础伤害」**已删除**（2026-09-20 R31）---
	//
	//   ⚠️⚠️ 它原本是一块**补丁**：闭式版整个是乘积、第一项就是兵力，
	//      ⭐ 而当年 H-49 说没人有兵 → 照抄的话**伤害恒为 0**，
	//         所以补了一项「完全无视防御、只看攻击属性」的分量顶着。
	//
	//   ⭐⭐ 用户 2026-09-20：「**也不用那个基础值了**」——
	//      ⚠️ 出生带 10 点神性 + 兵力改读真神性之后，那个前提没了。
	//
	//   ⭐ 删之前两端都算过：
	//      ```
	//      凡人  兵力 10  攻 12  →  每下约 1.3  vs 血 10    ≈ 8 下
	//      准神  兵力 2100 攻 41 →  每下约 185  vs 血 2100  ≈ 11 下
	//      ```
	//      ⚠️ 两端都在「一场仗打得完」的范围内。
	//
	//   ⚠️⚠️ `BaseDamageRoll` **仍然要留** —— ⭐ 它现在只进主伤害，
	//      但那一掷**就是普攻波动本身**，删了战斗会变成完全确定的。

	// --- ⭐ 二、主伤害 ---
	//
	//   ⭐⭐ **兵力既是血、也是输出乘数** —— 率土最要紧的那条性质。
	//      ⚠️ 掉血 → 输出跟着掉 → 劣势会**滚雪球**。
	const float BandCoef = GetTroopBandCoefficient(Attacker.Troops, Params);

	// ⭐ 城防加值乘在**守方的防**上（L5-2：保留城市类修正）
	const float Defense = FMath::Max(0.0f,
		Defender.Defense * Params.DefenseCoefficient
		* FMath::Max(0.0f, DefenderMultiplier));

	// ⚠️ 比值型减伤：⭐ **永远到不了 0** —— 接住 L5-2「不做硬免疫」
	const float DefenseFactor = 1.0f / (1.0f + Defense);

	const float Main = FMath::Max(0.0f, Attacker.Troops) * BandCoef
		* Attacker.Attack * DamageRate * DefenseFactor * Params.MainDamageScale
		* (BaseDamageRoll / 0.345f);   // ⭐ 波动归一到中值，⚠️ 否则删掉那一项后战斗就没有随机性了

	// ⭐⭐ 三分量**相加**，⚠️ 不要提前合并成一个整数 ——
	//    率土的刘禅「重复施法 50%」实测是 `B_N + 0.5·B_X + 0.5·M`，
	//    ⭐ 而**不是** `0.5·D`。⚠️ 分量一旦合并，那类效果就再也做不出来了。
	// ⭐⭐ 两分量相加（原来是三个，⚠️ 属性基础伤害已删）——
	//    ⚠️ 不要提前合并成一个数：率土刘禅「重复施法 50%」实测是
	//       `B_N + 0.5·M`，⭐ 而**不是** `0.5·D`。
	//    ⚠️⚠️ 分量一旦合并，那类效果就再也做不出来了。
	return TroopBase + Main;
}


// ---------------------------------------------------------------------------
// ⭐⭐⭐ 「受 X 属性影响」的缩放（H-61，2026-09-20）
// ---------------------------------------------------------------------------

float GetAttributeScale(const FAttributes& Caster, EScalingAttribute Scaling,
	const FCombatParams& Params)
{
	// ⭐ 不产生数值的战法（如「无锁之门」只转发）—— ⚠️ 不是「没加成」，是「不适用」
	if (Scaling == EScalingAttribute::None) { return 1.0f; }

	const float Value = Caster.Get(ToAttribute(Scaling));
	const float Scale = 1.0f
		+ (Value - Params.AttributeScaleBaseline) * Params.AttributeScaleRate;

	return FMath::Clamp(Scale, Params.AttributeScaleMin, Params.AttributeScaleMax);
}

float GetContestedScale(const FAttributes& Caster, const FAttributes& Target,
	EScalingAttribute Scaling, const FCombatParams& Params)
{
	if (Scaling == EScalingAttribute::None) { return 1.0f; }

	// ⭐⭐ 对抗类看**差值**，不看绝对值 ——
	//    ⚠️ 用绝对值的话，两个准神对控会变成两边都拿满倍率，
	//       ⭐ 而控制的本意是「谁更强谁说了算」。
	const EAttribute A = ToAttribute(Scaling);
	const float Diff = Caster.Get(A) - Target.Get(A);
	const float Scale = 1.0f + Diff * Params.AttributeScaleRate;

	// ⚠️ 钳得比无对抗类紧 —— ⭐ 双方在同一把尺子上，差值本来就该小
	return FMath::Clamp(Scale, Params.ContestedScaleMin, Params.ContestedScaleMax);
}

} // namespace XWCombat
