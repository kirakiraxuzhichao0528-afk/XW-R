// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/GodRegistry.h"

#include "Entity/EntityRegistry.h"

void FGodRegistry::Reset()
{
	Gods.Reset();
}

FGod* FGodRegistry::Find(FGodHandle Handle)
{
	return Gods.Find(Handle);
}

const FGod* FGodRegistry::Find(FGodHandle Handle) const
{
	return Gods.Find(Handle);
}

FGodHandle FGodRegistry::FindGodOf(FCivilizationHandle Civ) const
{
	FGodHandle Result;
	if (!Civ.IsSet())
	{
		return Result;
	}

	// ⚠️ 按槽位顺序扫 —— 确定性，不按哈希
	Gods.ForEach(
		[&Result, Civ](FGodHandle Handle, const FGod& God)
		{
			if (!Result.IsSet() && God.BelieverCivilization == Civ)
			{
				Result = Handle;
			}
		});

	return Result;
}

FGodHandle FGodRegistry::FindPlayerGod() const
{
	FGodHandle Result;
	Gods.ForEach(
		[&Result](FGodHandle Handle, const FGod& God)
		{
			if (!Result.IsSet() && God.bIsPlayerGod)
			{
				Result = Handle;
			}
		});
	return Result;
}

int32 FGodRegistry::CountLivingGods() const
{
	// ⚠️⚠️ 这个数是**全球天使之王的理论上限**（L5-1）。
	//    ⭐ 「放一个外神进来 = +1 个天使之王的席位」的全部依据就在这里 ——
	//       所以它必须真的被晋升系统读到（M6.2），不能只是一句设定。
	//
	// ⚠️⚠️ **但实际上不会有这么多天使之王**（2026-09-01 用户指出）。
	//
	//    ⭐ 真正的约束是**响动**：天使之王和神一多，响动就很容易越过阈值 ——
	//       而越过阈值意味着阿撒托斯可能苏醒，那是结局。
	//
	//    ⭐ 所以这个函数返回的是**天花板，不是预期值**。
	//       ⚠️ 谁在配平衡时照着这个数去算"世界上会有 9 位天使之王"，
	//          就一定会把响动的量级配错。
	//    ⏳ 响动那一层在 M6.4；两者的耦合要在那里体现。
	//
	// ⚠️⚠️ **场外的神不算**（M6.6）。
	//    ⭐ 「放一个外神进来 = +1 个席位」里的"放进来"是有分量的 ——
	//       它还在星图深处飘着的时候，什么也不给你。
	//    ⚠️ 不排除的话，加进八位场外外神那一刻，这个上限会从 9 跳到 17，
	//       ⭐ 而**跳得毫无代价** —— 那正好把这条设计的赌博性抹平了。
	int32 Count = 0;
	Gods.ForEach(
		[&Count](FGodHandle, const FGod& God)
		{
			if (God.IsAlive() && God.Presence != EGodPresence::Beyond) { ++Count; }
		});
	return Count;
}

void FGodRegistry::GetUnclaimedGods(TArray<FGodHandle>& OutHandles) const
{
	OutHandles.Reset();
	Gods.ForEach(
		[&OutHandles](FGodHandle Handle, const FGod& God)
		{
			if (God.IsUnclaimed()) { OutHandles.Add(Handle); }
		});
}

FGodHandle FGodRegistry::AddGod(FGod&& God)
{
	return Gods.Add(MoveTemp(God));
}

bool FGodRegistry::BindToCivilization(FGodHandle GodHandle, FCivilizationHandle Civ,
	FEntityRegistry& Entities)
{
	FGod* God = Gods.Find(GodHandle);
	if (!God)
	{
		return false;
	}

	// ⭐ 传无效句柄 = 解绑，那位神进入「无主」
	if (!Civ.IsSet())
	{
		if (FCivilization* Old = Entities.FindCivilization(God->BelieverCivilization))
		{
			Old->God = FGodHandle();
		}
		God->BelieverCivilization = FCivilizationHandle();
		return true;
	}

	// ⚠️ 已经被某个文明信奉的神，不能再绑给第二个文明。
	//
	//    ⚠️⚠️ 说的是**绑定关系** 1:1，不是"只能有一个信徒" ——
	//       信徒是那个文明里的所有人，一条途径上可以有很多人。
	//
	//    ⭐ 「任一时刻 1:1」是 L1-0 的硬规则：破了会出现两个文明信同一位神，
	//       而那会让神性、途径名额、天使之王上限全部算错。
	if (God->BelieverCivilization.IsSet() && God->BelieverCivilization != Civ)
	{
		return false;
	}

	FCivilization* CivData = Entities.FindCivilization(Civ);
	if (!CivData)
	{
		return false;
	}

	// ⚠️ 这个文明原来信的那位要先解绑 —— 否则它会留下一个指向旧信徒的悬挂引用
	if (CivData->God.IsSet() && CivData->God != GodHandle)
	{
		if (FGod* Previous = Gods.Find(CivData->God))
		{
			Previous->BelieverCivilization = FCivilizationHandle();
		}
	}

	God->BelieverCivilization = Civ;
	CivData->God = GodHandle;

	// ⭐ 途径跟着神走（神 : 途径 : 文明 = 1 : 1 : 1）
	CivData->Pathway = God->Pathway;

	return true;
}

void FGodRegistry::OnCivilizationLost(FCivilizationHandle Civ)
{
	// ⚠️⚠️ **神本身不删** —— 它进入「无主」，等着被新诞生的文明重新信奉。
	//    ⭐ 这条循环正是"300 回合后期始终有新变量入场"的唯一来源（L1-0）。
	Gods.ForEachMutable(
		[Civ](FGodHandle, FGod& God)
		{
			if (God.BelieverCivilization == Civ)
			{
				God.BelieverCivilization = FCivilizationHandle();
			}
		});
}
