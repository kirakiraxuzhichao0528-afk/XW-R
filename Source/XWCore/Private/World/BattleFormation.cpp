// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BattleFormation.h"

#include "Algo/StableSort.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetBattleSlotName(EBattleSlot Slot)
{
	switch (Slot)
	{
	case EBattleSlot::Front:  return TEXT("前");
	case EBattleSlot::Middle: return TEXT("中");
	case EBattleSlot::Back:   return TEXT("后");
	default:                  return TEXT("未入列");
	}
}

namespace XWFormation
{

int32 GetWeaponRange(const FXWWorld& World, FPersonHandle Person)
{
	// ⏳⏳ **占位：恒为 1**（用户 2026-09-19：「不带武器默认 1」）。
	//
	//   ⚠️⚠️ 装备系统还不存在 —— ⭐ 接上它时改的应该**只有这个函数**。
	//   ⚠️ 别在别处手写 `1`：⭐ 那样装备上线时会漏掉几处，
	//      而症状是"某些人的武器不起作用"，**不报错**。
	//
	//   🔗 H-50：⚠️ 外观层已经有武器槽，但外观是旁表、模拟层故意不读 ——
	//      ⭐⭐ 装备系统要先决定**武器归谁管**。
	(void)World;
	(void)Person;
	return 1;
}

int32 FormTeam(const FXWWorld& World,
	const TArray<FPersonHandle>& Candidates, FBattleTeam& OutTeam)
{
	OutTeam = FBattleTeam();

	// ⚠️ 先滤掉不存在的 —— ⭐ 候选名单可能是上一回合收的，中间有人死了
	TArray<FPersonHandle> Ordered;
	Ordered.Reserve(Candidates.Num());
	for (FPersonHandle Handle : Candidates)
	{
		if (World.GetEntities().FindPerson(Handle)) { Ordered.Add(Handle); }
	}

	// --- ⭐⭐ 排位（用户定「先写死一条，以后交给玩家手排」）---
	//
	//   ```
	//   ① 攻击距离大的  →  站**后**
	//   ② 距离相同      →  ⭐ 序列高的站**前**
	//   ③ 再相同        →  按句柄 —— ⚠️ 确定性兜底
	//   ```
	//
	//   ⚠️⚠️ 用 `StableSort` 而不是 `Sort`：⭐ 第 ③ 条已经保证全序，
	//      但稳定排序让"输入顺序变了、输出不变"这件事**不依赖比较器写得全对**。
	//
	//   ⚠️ 这里**不能**用随机数、不能用指针地址、不能用哈希遍历序 ——
	//      ⭐ 任何一条都会让同一场仗算两遍结果不同（打穿 `XW.Core.Determinism`）。
	Algo::StableSort(Ordered,
		[&World](FPersonHandle A, FPersonHandle B)
		{
			// ① 射程小的更靠前
			const int32 RangeA = GetWeaponRange(World, A);
			const int32 RangeB = GetWeaponRange(World, B);
			if (RangeA != RangeB) { return RangeA < RangeB; }

			// ② 射程相同时，序列**高**的更靠前 —— ⭐ 站前面才打得到
			const FPerson* PersonA = World.GetEntities().FindPerson(A);
			const FPerson* PersonB = World.GetEntities().FindPerson(B);
			const uint8 RankA = PersonA ? (uint8)PersonA->Rank : 0;
			const uint8 RankB = PersonB ? (uint8)PersonB->Rank : 0;
			if (RankA != RankB) { return RankA > RankB; }

			// ③ 句柄兜底 —— ⚠️ 保证全序，⭐ 不留任何"看运气"的余地
			return A < B;
		});

	// ⚠️ 超过 3 个人只有前 3 个上场 —— ⏳ 逐队打在阶段 3
	const int32 Count = FMath::Min(Ordered.Num(), GetBattleSlotCount());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		OutTeam.Slots[Index] = Ordered[Index];
	}

	return Count;
}

int32 GetEffectiveRank(const FXWWorld& World, const FBattleTeam& Team,
	EBattleSlot Slot)
{
	// ⭐⭐ 「**前面的人倒下了，就不占用攻击距离了**」（用户 2026-09-19）——
	//    ⚠️ 所以数的是**前面还站着几个**，不是槽位下标。
	//
	//   ⚠️⚠️ 没有这一条，**前位一倒双方就僵住**：射程 1 下谁都够不着谁，
	//      ⭐ 白打满 8 回合然后判平局（阶段 4 的观测读数就是它）。
	int32 StandingAhead = 0;

	for (int32 Index = 0; Index < (int32)Slot; ++Index)
	{
		const FPersonHandle Handle = Team.Slots[Index];
		if (!Handle.IsSet()) { continue; }

		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (Person && Person->IsStanding()) { ++StandingAhead; }
	}

	return StandingAhead + 1;
}

int32 GetLiveAttackDistance(const FXWWorld& World,
	const FBattleTeam& MyTeam, EBattleSlot MySlot,
	const FBattleTeam& FoeTeam, EBattleSlot FoeSlot)
{
	return GetAttackDistanceBetweenRanks(
		GetEffectiveRank(World, MyTeam, MySlot),
		GetEffectiveRank(World, FoeTeam, FoeSlot));
}

bool CanReach(const FXWWorld& World,
	const FBattleTeam& MyTeam, EBattleSlot MySlot,
	const FBattleTeam& FoeTeam, EBattleSlot FoeSlot)
{
	// ⚠️ 空槽够不着任何人
	const FPersonHandle Attacker = MyTeam.Get(MySlot);
	if (!Attacker.IsSet()) { return false; }

	// ⭐ 只管**普通攻击** —— ⚠️ 主动战法 / 领域不受距离约束（率土原规则）
	return GetWeaponRange(World, Attacker)
		>= GetLiveAttackDistance(World, MyTeam, MySlot, FoeTeam, FoeSlot);
}

} // namespace XWFormation
