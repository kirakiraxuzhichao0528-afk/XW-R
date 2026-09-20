// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinityTypes.h"

#include "World/ReasonPool.h"

namespace XWDivinity
{

void InitStrain(FPerson& Person, const FDivinityStrainParams& Params)
{
	Person.DivinityStrain.Value = 0.0f;
	Person.DivinityStrain.Threshold = FMath::Max(0.01f, Params.StrainThreshold);
	Person.DivinityStrain.DecayPerTurn = FMath::Max(0.0f, Params.StrainDecayPerTurn);
}

EDivinityAbsorbResult AbsorbDivinity(FPerson& Person, float Amount,
	const FDivinityStrainParams& Params, float& OutOverflow)
{
	OutOverflow = 0.0f;

	if (Amount <= 0.0f)
	{
		return EDivinityAbsorbResult::Ignored;
	}

	// 已经失控的人不再是容器，神性直接穿过去。
	// ⚠️ 不能让失控者继续吸收 —— 否则他会一边外泄一边吸收，账目在两个方向上打架。
	if (Person.bRogue)
	{
		OutOverflow = Amount;
		return EDivinityAbsorbResult::AlreadyRogue;
	}

	// ⭐⭐ 硬触发：盒子装不下就溢出来（2026-09-19 用户重定语义）。
	//
	//   ```
	//   当前神性 + 要吸收的量 > 盒子  →  装不下
	//   ```
	//
	//   ⭐ 盒子大小是固定的，不会"没恢复上来" ——
	//      ⚠️ 于是失控的唯一原因是「已经装了太多」或「盒子本来就太小」
	//         （后者是 `IsDoomedAgainst`）。
	if (!Person.CanAbsorbDivinity(Amount))
	{
		OutOverflow = Amount;
		GoRogue(Person);
		return EDivinityAbsorbResult::Overloaded;
	}

	// ⭐ 装进去 —— ⚠️ **不扣任何理性**（2026-09-19：吸收神性不消耗理性）
	Person.BoundReason += Amount;

	// 吸收本身不直接加压力 —— 压力来自**载荷率**，由 TickStrain 每回合结算。
	// 这样"吸一大口然后马上卸掉"和"常年半载"的代价才有区别。
	return EDivinityAbsorbResult::Absorbed;
}

bool TickStrain(FPerson& Person, const FDivinityStrainParams& Params)
{
	// 失控者的压力不再有意义，他已经越过去了
	if (Person.bRogue)
	{
		return false;
	}

	const float LoadRatio = Person.GetDivinityLoadRatio();
	const float Safe = FMath::Clamp(Params.SafeLoadRatio, 0.0f, 0.999f);

	// ⚠️ 先施压，再回落。顺序反了的话，"这一回合刚卸下神性"会被算成
	//    先回落再施压，净值偏低一档 —— 差别不大但会让测试的临界点飘。
	if (LoadRatio > Safe)
	{
		const float Excess = (LoadRatio - Safe) / (1.0f - Safe);
		Person.DivinityStrain.Add(Params.StrainPerTurnAtFullLoad * Excess);
	}

	Person.DivinityStrain.Tick();

	// ⭐ 软积累：慢性中毒
	if (Person.DivinityStrain.IsOver())
	{
		GoRogue(Person);
		return true;
	}

	return false;
}

void GoRogue(FPerson& Person)
{
	if (Person.bRogue)
	{
		return;
	}

	Person.bRogue = true;

	// ⚠️ **不清空 BoundReason。**
	//    体内的神性还在，只是不再受控，从此每回合往外泄（TickRogueLeak）。
	//    一次性吐光的话，失控就成了不可逆的瞬间事件，
	//    「压住他等他缓过来」这条路径根本不存在。

	// 压力顶到阈值 —— 让 UI 与 LLM 看到的是"越界"，而不是某个中间值
	Person.DivinityStrain.Value =
		FMath::Max(Person.DivinityStrain.Value, Person.DivinityStrain.Threshold);
}

float TickRogueLeak(FPerson& Person, FReasonPool& Pool,
	const FDivinityStrainParams& Params)
{
	if (!Person.bRogue || Person.BoundReason <= 0.0f)
	{
		return 0.0f;
	}

	const float Leak = FMath::Min(
		Person.BoundReason,
		FMath::Max(Person.BoundReason * Params.RogueLeakRatioPerTurn, Params.MinRogueLeak));

	Person.BoundReason -= Leak;

	// ⚠️⚠️⚠️ **这里原本会把 `Leak` 存进理性池**（2026-09-19 删除）。
	//
	//   ⭐ 旧模型里 `BoundReason` 是「绑定在神性上的理性」，
	//      所以神性离体时那份理性回归犹格 —— ⭐ 天经地义。
	//   ⚠️⚠️ 新模型里 `BoundReason` **就是神性本身**，一点理性都不绑 ——
	//      ⭐⭐ 照搬那一行等于**把神性当理性存进池子，凭空造理性**。
	//
	//   ⚠️ 这一条是新的守恒测试抓出来的：⭐ 120 回合漏出 36.0 的误差，
	//      而开局是 0 —— ⏳ 没有那条测试，它会一直静默地涨下去。
	//
	//   ⭐ 泄出去的神性由**神性账本**接手（外泄事件 → 散落 / 被别人吸收），
	//      ⚠️ 理性池在这件事上**一个字都不该动**。
	(void)Pool;

	// 浮点残渣清理，免得留下 1e-7 让"体内已空"永远判不成立
	if (Person.BoundReason < KINDA_SMALL_NUMBER)
	{
		Person.BoundReason = 0.0f;
	}

	return Leak;
}

float TickRogueReasonBurn(FPerson& Person, FReasonPool& Pool,
	const FDivinityStrainParams& Params)
{
	if (!Person.bRogue || Person.ReasonCapacity <= 0.0f)
	{
		return 0.0f;
	}

	// ⭐⭐ 烧的量挂在**体内剩余神性**上 —— 神性越多，狂乱越剧烈。
	//
	//    这一条同时解掉两个问题：
	//      · 神性多时烧得比恢复得快 → 不会"泄一下就好了"
	//      · 泄空后燃烧归零        → 理性自然回升，一定能缓过来，不会永久卡死
	//
	//    改成固定值就会失去后一半，出现永远失控的空壳。
	const float Burn = FMath::Min(
		Person.ReasonCapacity,
		Person.BoundReason * FMath::Max(0.0f, Params.RogueReasonBurnRatio));

	if (Burn <= 0.0f)
	{
		return 0.0f;
	}

	Person.ReasonCapacity -= Burn;

	// ⚠️ 烧掉的理性回归**犹格**，不是凭空消失。守恒。
	Pool.Deposit(Burn);

	if (Person.ReasonCapacity < KINDA_SMALL_NUMBER)
	{
		Person.ReasonCapacity = 0.0f;
	}

	return Burn;
}

float GetEffectiveReasonCapacity(const FPerson& Person, const FAppeasementEffect& Effect)
{
	return Person.ReasonCapacity + FMath::Max(0.0f, Effect.ReasonCapacityBonus);
}

bool CanRecoverFromRogue(const FPerson& Person)
{
	if (!Person.bRogue)
	{
		return false;
	}

	// ⭐⭐ 只有这一条：理性重新压得住体内的神性。
	//
	//    不需要安抚物 —— 外泄本来就是因为理性不足，
	//    理性够了失控自然停止。安抚物只是让这一刻来得更早。
	//
	//    ⚠️ "当前理性"的上限是 有效容量 − 体内神性，
	//       所以没有安抚物加成时这等价于载荷率 <= 0.5。
	//       安抚物的 +上限会直接抬高这条线 —— 那正是它最值钱的地方。
	return Person.ReasonCapacity >= Person.BoundReason;
}

void RecoverFromRogue(FPerson& Person, const FDivinityStrainParams& Params)
{
	Person.bRogue = false;

	// ⚠️ 不归零。刚缓过来的人仍在危急边缘，很容易二次失控 ——
	//    「救回来了」应该是一次喘息，不是一次重置。
	Person.DivinityStrain.Value =
		Person.DivinityStrain.Threshold *
		FMath::Clamp(Params.StrainAfterRecoveryRatio, 0.0f, 0.999f);
}

} // namespace XWDivinity
