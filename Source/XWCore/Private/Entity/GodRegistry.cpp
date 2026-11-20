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
	if (!Civ.IsSet())
	{
		if (FCivilization* Old = Entities.FindCivilization(God->PrimaryBeliever))
		{
			Old->PrimaryGod = FGodHandle();
			Old->Gods.Remove(GodHandle);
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

	// ⚠️ 2026-09-23：次信仰删了 —— 撤的不是主信仰，就没有别的可撤
	return false;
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

		});
}
