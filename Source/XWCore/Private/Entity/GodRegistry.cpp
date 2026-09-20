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
			if (!Result.IsSet() && God.PrimaryBeliever == Civ)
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

bool FGodRegistry::BindPrimaryFaith(FGodHandle GodHandle, FCivilizationHandle Civ,
	FEntityRegistry& Entities)
{
	FGod* God = Gods.Find(GodHandle);
	if (!God)
	{
		return false;
	}

	// ⭐ 传无效句柄 = 解绑**主信仰**，那位神的主信仰位进入「无主」
	//
	// ⚠️ 解绑只动主信仰这一侧 —— ⭐ 它的次信徒不受影响，
	//    别的文明照样次信着它（次信仰本来就不排他）。
	if (!Civ.IsSet())
	{
		if (FCivilization* Old = Entities.FindCivilization(God->PrimaryBeliever))
		{
			Old->PrimaryGod = FGodHandle();
			Old->Gods.Remove(GodHandle);
			Old->UnlockedPathways.Remove(God->Pathway);
		}
		God->PrimaryBeliever = FCivilizationHandle();
		return true;
	}

	// ⚠️⚠️ **主信仰位是排他的**（2026-09-21 用户定）。
	//
	//    > 「主信仰建立文明具有排他，例如信仰 1 的人首先建立文明，
	//    >   那其他人只能主信仰其他神建立城市和文明」
	//
	//    ⭐ 排他的是**这一个位置**，不是"一位神只能被一个文明信" ——
	//       ⚠️ 次信仰（`SecondaryBelievers`）完全不受这条约束。
	//
	//    ⭐⭐ 放开它的代价见 `GodTypes.h::PrimaryBeliever`：
	//       `IsUnclaimed()` 只看这个位置，而它就是**新文明的供给量**。
	if (God->PrimaryBeliever.IsSet() && God->PrimaryBeliever != Civ)
	{
		return false;
	}

	FCivilization* CivData = Entities.FindCivilization(Civ);
	if (!CivData)
	{
		return false;
	}

	// ⚠️ 这个文明原来的主神要先解绑 —— 否则它会留下一个指向旧主信徒的悬挂引用
	if (CivData->PrimaryGod.IsSet() && CivData->PrimaryGod != GodHandle)
	{
		if (FGod* Previous = Gods.Find(CivData->PrimaryGod))
		{
			Previous->PrimaryBeliever = FCivilizationHandle();
			CivData->UnlockedPathways.Remove(Previous->Pathway);
		}

		// ⚠️ 这一句在 `if` **外面**是故意的：⭐ 前任主神的句柄可能已经悬空
		//    （神被删过），⚠️ 那时 `Find` 返回空 —— ⭐⭐ 但文明的 `Gods` 里
		//    那条陈旧记录**照样得摘掉**，否则它会一直挂在那儿，
		//    ⚠️ 症状是「这个文明信着一位查不到的神」。
		CivData->Gods.Remove(CivData->PrimaryGod);
	}

	God->PrimaryBeliever = Civ;
	CivData->PrimaryGod = GodHandle;

	// ⭐⭐ 主神恒在 `Gods[0]`（XY-1）。
	//
	// ⚠️ 它可能已经在数组里（这个文明先次信了它、后来改成主信），
	//    ⭐ 所以先 `Remove` 再 `Insert` —— 直接 Insert 会留下重复条目，
	//       而重复条目的症状是「这个文明信了同一位神两次」，⚠️ 不报错。
	CivData->Gods.Remove(GodHandle);
	CivData->Gods.Insert(GodHandle, 0);

	// ⭐ 途径跟着主神走（神 : 途径 = 1 : 1）
	CivData->Pathway = God->Pathway;
	CivData->UnlockedPathways.AddUnique(God->Pathway);

	return true;
}

bool FGodRegistry::AddSecondaryFaith(FGodHandle GodHandle, FCivilizationHandle Civ,
	FEntityRegistry& Entities)
{
	FGod* God = Gods.Find(GodHandle);
	if (!God || !Civ.IsSet())
	{
		return false;
	}

	FCivilization* CivData = Entities.FindCivilization(Civ);
	if (!CivData)
	{
		return false;
	}

	// ⚠️ 已经信着了（不管是主信还是次信）就什么都不做。
	//    ⭐ 返回 false 而不是 true：调用方问的是"加上了吗"，
	//       ⚠️ 而"本来就有"和"刚加上"对建筑那边是两件事
	//          （该不该扣造价、该不该弹提示）。
	if (CivData->Gods.Contains(GodHandle))
	{
		return false;
	}

	// ⚠️⚠️ **这里没有排他检查，是故意的**（2026-09-21 用户定：
	//    「一位神能不能同时被多个文明当次要信仰来信 **可以**」）。
	//    ⭐ 也正因为如此，`IsUnclaimed()` 不看这个列表 ——
	//       ⚠️ 一位被三个文明次信着的神，仍然可以被第四个文明拿去建新文明。
	God->SecondaryBelievers.AddUnique(Civ);
	CivData->Gods.AddUnique(GodHandle);

	// ⭐⭐ **这一条途径就是 BD 多出来的那格空间**（XY-1 的全部目的）。
	//
	// ⚠️⚠️ 但光加在这里**还不够** —— 人走哪条途径由 `GetPathwayOf` 决定，
	//    ⭐ 要 XY-2 把优先级反转成「个人信仰 > 文明主神」之后，
	//       同文明的人才会真的走上不同的路。
	CivData->UnlockedPathways.AddUnique(God->Pathway);

	return true;
}

bool FGodRegistry::RemoveFaith(FGodHandle GodHandle, FCivilizationHandle Civ,
	FEntityRegistry& Entities)
{
	FGod* God = Gods.Find(GodHandle);
	if (!God || !Civ.IsSet())
	{
		return false;
	}

	// ⭐ 撤的是主信仰 → 走解绑那条路（它会把神放回「无主」）
	if (God->PrimaryBeliever == Civ)
	{
		return BindPrimaryFaith(GodHandle, FCivilizationHandle(), Entities);
	}

	if (God->SecondaryBelievers.Remove(Civ) == 0)
	{
		return false;   // ⭐ 本来就没信
	}

	if (FCivilization* CivData = Entities.FindCivilization(Civ))
	{
		CivData->Gods.Remove(GodHandle);
		CivData->UnlockedPathways.Remove(God->Pathway);
	}

	return true;
}

void FGodRegistry::OnCivilizationLost(FCivilizationHandle Civ)
{
	// ⚠️⚠️ **神本身不删** —— 它进入「无主」，等着被新诞生的文明重新信奉。
	//    ⭐ 这条循环正是"300 回合后期始终有新变量入场"的唯一来源（L1-0）。
	Gods.ForEachMutable(
		[Civ](FGodHandle, FGod& God)
		{
			if (God.PrimaryBeliever == Civ)
			{
				God.PrimaryBeliever = FCivilizationHandle();
			}

			// ⚠️⚠️ XY-1：次信徒列表也得清 —— ⭐ 不清就是**悬挂引用**，
			//    而症状是「一位神的次信徒里有个已经不存在的文明」，
			//    ⚠️ 在有人拿那个句柄去查文明之前不报任何错。
			God.SecondaryBelievers.Remove(Civ);
		});
}
