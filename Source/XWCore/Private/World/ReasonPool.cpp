// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ReasonPool.h"

#include "World/Items.h"

#include "Entity/GodRegistry.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"

#include <cmath>
#include <limits>

namespace
{
	/** 不超过 D 的最大 float */
	float FloatAtMost(double D)
	{
		float F = static_cast<float>(D);
		// ⚠️ 不用 INFINITY 宏：MSVC 里它是 1e+300 * 1e+300，14.51 起报 C4756（常量溢出）并按错误处理
		if (static_cast<double>(F) > D) { F = std::nextafter(F, -std::numeric_limits<float>::infinity()); }
		return F;
	}
}

void FReasonPool::Initialize(float InTotalReason)
{
	TotalReason = FMath::Max(0.0, static_cast<double>(InTotalReason));
	Available = TotalReason;
}

float FReasonPool::Withdraw(float Amount)
{
	if (Amount <= 0.0f)
	{
		return 0.0f;
	}

	// 池不够时只给剩下的那些。**不透支** ——
	// 透支会让守恒破掉，而守恒是这个系统的立身之本。
	// 给的数要 float 能精确表示：调用方拿 float 存，池子按同一个数扣，两边一分不差（2026-10-05 守恒 0.0001 的来源）
	const float Granted = FloatAtMost(FMath::Min(static_cast<double>(Amount), Available));
	Available -= static_cast<double>(Granted);
	return Granted;
}

void FReasonPool::Deposit(float Amount)
{
	if (Amount <= 0.0f)
	{
		return;
	}
	Available = FMath::Min(TotalReason, Available + static_cast<double>(Amount));
}

void FReasonPool::DepositExact(double Amount)
{
	if (Amount <= 0.0)
	{
		return;
	}
	Available = FMath::Min(TotalReason, Available + Amount);
}

void FReasonPool::MoveIntoField(float& Field, double Amount)
{
	const double Exact = static_cast<double>(Field) + Amount;
	Field = FloatAtMost(Exact);
	Available += Exact - static_cast<double>(Field);   // 舍入差额 ≥ 0，退回池子
}

float FReasonPool::AuditConservation(const FEntityRegistry& Entities,
	const FCityRegistry* Cities, const FGodRegistry* Gods,
	const FItemRegistry* Items) const
{
	double Held = 0.0;

	// --- ⭐⭐⭐ 全局道具（M7.6）---
	//
	//   ⚠️⚠️ **这一行取代了下面那两段手工枚举。**
	//      ⭐ 无论东西在人身上、城里、地上、还是长在谁身上，都算得到 ——
	//      ⚠️ 而加第三类道具、第四个容器，**这里一个字都不用改**。
	//
	//   ⭐ 病根：M7.6 之前审计硬编码枚举每一个容器，同一份枚举在
	//      审计、拆城、算格子、搬运各写了一遍，⚠️ 漏掉任何一处都不报错。
	//      ⭐⭐ 实测后果：一个人带着安抚物死掉 → **守恒误差 0 → 50**。
	if (Items)
	{
		Items->ForEach(
			[&Held](FItemHandle, const FItemInstance& Item)
			{
				Held += Item.StoredReason;
			});
	}

	// --- ⭐⭐ 活人持有的理性（2026-09-19 语义反转后是**一条式子**）---
	//
	//   ⭐ 旧：`当前持有 + 已绑定在神性上的` —— 两项相加，
	//      ⚠️ 而「绑定」那一项漏算过好几次（它不在个人手里，容易被忘掉）。
	//   ⭐⭐ 新：**理性容量就是他从犹格那里占用的全部** ——
	//      出生时一次划走，死了整份归还，中间不增不减
	//      （⚠️ 唯一的例外是听神谕，那会**真的削掉一截盒子**）。
	Entities.ForEachPerson(
		[&Held](FPersonHandle, const FPerson& Person)
		{
			Held += Person.ReasonCapacity;
		});

	// ⚠️⚠️ **城市库存那一段没有了**（M7.6）——
	//    ⭐ 安抚物现在归道具系统管，上面那一次 `ForEach` 已经算过了。
	//    ⭐⭐ 这正是这一层要的：**加容器不用回来改审计**。

	// ⭐⭐ **神持有的理性**。
	//
	//   ⚠️ 目前没有任何东西给神加理性（🔗 旧 H-5），⭐ 但陨落分化出的新神
	//      会继承一笔 —— 少了这一栏，症状看上去会像是"承载算错了"。
	//
	//   ⚠️ 陨落的神也要算：它的理性还在它身上，只是它不再说话了。
	if (Gods)
	{
		Gods->ForEachGod(
			[&Held](FGodHandle, const FGod& God)
			{
				// ⚠️⚠️ **跳过犹格** —— 它的理性**就是这个池子本身**。
				//    ⭐ 把它也算进"被持有"里就是重复记账：
				//       同一份理性会同时出现在 Available 和 Held 两边。
				if (God.bIsPlayerGod) { return; }

				Held += God.Reason;
			});
	}

	// ⚠️ 2026-09-26（ER-6-4）：原来的第五栏「政体冻结的理性」删除 ——
	//    唯一的来源古典共和已随政体新逻辑删掉，这一栏早已恒为 0。

	return FMath::Abs(static_cast<float>(Available + Held - TotalReason));
}

// ---------------------------------------------------------------------------

namespace XWReason
{

float DrawCapacityFromPool(FPerson& Person, FReasonPool& Pool)
{
	// ⚠️⚠️ **池子给多少就是多少** —— ⭐ 不透支，也不假装拿到了。
	//
	//   ⚠️ 这一行很容易写成「Withdraw 之后不管返回值」，
	//      ⭐ 那样审计会按"人身上写着的容量"求和，而池子实际只付了一部分 ——
	//      ⚠️⚠️ 守恒当场变红，而且红的方向看着像"池子凭空少了"。
	Person.ReasonCapacity = Pool.Withdraw(Person.ReasonCapacity);
	return Person.ReasonCapacity;
}

// 🗑️ 待删（2026-09-19 重构）—— 见头文件
void RollReasonTraits(FPerson& Person, FRandomStream& Stream,
	const FReasonTraitParams& Params)
{
	// 偏斜采样：取 [0,1) 后做幂，指数 >1 会把结果压向 0，
	// 于是低天赋的人更多、高理性者稀缺。
	// 稀缺是必须的 —— 否则"谁值得培养"就不成其为决策。
	const float Roll = FMath::Pow(Stream.FRand(), FMath::Max(0.01f, Params.CapacitySkew));

	Person.ReasonCapacity =
		FMath::Lerp(Params.MinCapacity, Params.MaxCapacity, Roll);

	const float RecoveryRatio = Stream.FRandRange(
		Params.MinRecoveryRatio, Params.MaxRecoveryRatio);
	Person.ReasonRecoveryRate = Person.ReasonCapacity * RecoveryRatio;

	// ⚠️ 这里只写天赋，**不动 CurrentReason** ——
	//    理性必须从全局池里取，不能凭空生成，否则守恒立刻就破了。
	Person.CurrentReason = 0.0f;
	Person.BoundReason = 0.0f;
}

void ReturnAllReason(FPerson& Person, FReasonPool& Pool, float* ToGodReason, float ToGodShare)
{
	if (ToGodReason)   // 有主信的神：理性按比例进那位神（第一版落地 L5a-1 全额；Q-131 起灵魂上天给 ToGodShare，其余回池）；舍入差额退回池子
	{
		// 给神的那份先定成一个 float，回池的 = 盒子 − 它（double 精确）；只算一次再用，免得 /fp:fast 下两处各算一遍末位不同、守恒差一点
		const double Box = static_cast<double>(Person.ReasonCapacity);
		const double ToGod = static_cast<double>(static_cast<float>(Box * FMath::Clamp(static_cast<double>(ToGodShare), 0.0, 1.0)));
		Pool.MoveIntoField(*ToGodReason, ToGod);
		Pool.DepositExact(Box - ToGod);
		Person.ReasonCapacity = 0.0f;
		Person.BoundReason = 0.0f;
		return;
	}

	// ⭐⭐ 2026-09-19：他从犹格那里占用的全部理性**就是他的盒子**。
	//
	//   ⚠️⚠️ 这里原先归还的是 `CurrentReason + BoundReason` ——
	//      ⭐ 那是旧模型的两项账。⚠️ 照搬的话，人一死只会还回 0
	//         （新模型下那两个数都不是他占用的理性），
	//      ⭐⭐ **守恒会随着死亡人数越漏越多**，而且不报错。
	//
	//   ⚠️ 体内那份神性不在这里处理 —— ⭐ 它由神性账本负责散出去。
	Pool.Deposit(Person.ReasonCapacity);
	Person.ReasonCapacity = 0.0f;
	Person.BoundReason = 0.0f;
}

} // namespace XWReason
