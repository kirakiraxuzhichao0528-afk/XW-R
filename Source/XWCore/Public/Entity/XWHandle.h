// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 稳定句柄与稀疏注册表
 * ============================================================================
 *
 * 【为什么不能用裸索引】
 *   本作里的人**会死**（战争、献祭、失控崩坏），也**会新生**。
 *   而 AI 的记忆、剧情事件、关系网、天使之王的名额，
 *   全都会引用**具体的某个人**。
 *
 *   用裸索引的话：某人死后槽位被复用，所有旧引用会**静默指向另一个人**。
 *   不崩、不报错，只表现为"这个角色的记忆错乱了" —— 最难查的一类 bug。
 *
 * 【方案：索引 + 世代号】
 *   槽位每次被复用时世代号 +1。解引用前比对世代号，不匹配就返回 nullptr。
 *   于是旧句柄**自动失效**，而不是悄悄指向别人。
 *
 * 【与 TXWId 的分工】
 *   TXWId       指向**内容表**（资源类型、改良设施）—— 那些东西不会死
 *   TXWHandle   指向**会生会灭的实体**（人、城市、神迹实例）
 * ============================================================================
 */
template <typename TTag>
struct TXWHandle
{
	int32 Index = INDEX_NONE;
	int32 Generation = 0;

	constexpr TXWHandle() = default;
	constexpr TXWHandle(int32 InIndex, int32 InGeneration)
		: Index(InIndex), Generation(InGeneration) {}

	constexpr bool IsSet() const { return Index != INDEX_NONE; }

	friend constexpr bool operator==(TXWHandle A, TXWHandle B)
	{
		return A.Index == B.Index && A.Generation == B.Generation;
	}
	friend constexpr bool operator!=(TXWHandle A, TXWHandle B) { return !(A == B); }

	/** MF.7：存档时按句柄排序写 TMap / TSet，让同样的内容永远写出同样的字节 */
	friend constexpr bool operator<(TXWHandle A, TXWHandle B)
	{
		return A.Index < B.Index || (A.Index == B.Index && A.Generation < B.Generation);
	}

	friend uint32 GetTypeHash(TXWHandle H)
	{
		return HashCombine(::GetTypeHash(H.Index), ::GetTypeHash(H.Generation));
	}

	friend FArchive& operator<<(FArchive& Ar, TXWHandle& H)
	{
		Ar << H.Index;
		Ar << H.Generation;
		return Ar;
	}

	FString ToString() const
	{
		return IsSet() ? FString::Printf(TEXT("#%d.%d"), Index, Generation) : TEXT("None");
	}
};


/**
 * 稀疏注册表：稳定句柄 + 槽位复用 + 世代号。
 *
 * 【为什么槽位要复用】
 *   一局游戏三百回合，人不断生死。若只追加不复用，
 *   数组会一直涨，而且遍历时要跳过大量死人。复用让容量稳定在"同时活着的人数"量级。
 *
 * 【遍历顺序是确定的】
 *   按槽位下标顺序遍历，与创建/销毁的历史无关。
 *   这是模拟可复现的前提 —— 若遍历顺序随机，AI 的决策顺序就会变，整局都不一样了。
 */
template <typename TElement, typename TTag>
class TXWRegistry
{
public:
	using FHandle = TXWHandle<TTag>;

	void Reset()
	{
		Slots.Reset();
		FreeIndices.Reset();
		LiveCount = 0;
	}

	int32 Num() const { return LiveCount; }

	/** 已分配的槽位总数（含空闲的）。遍历时用它做上界。 */
	int32 GetSlotCount() const { return Slots.Num(); }

	FHandle Add(TElement&& Element)
	{
		int32 Index;
		if (FreeIndices.Num() > 0)
		{
			Index = FreeIndices.Pop(EAllowShrinking::No);
			Slots[Index].Element = MoveTemp(Element);
			Slots[Index].bAlive = true;
		}
		else
		{
			Index = Slots.Num();
			FSlot& NewSlot = Slots.AddDefaulted_GetRef();
			NewSlot.Element = MoveTemp(Element);
			NewSlot.bAlive = true;
			NewSlot.Generation = 1;
		}

		++LiveCount;
		return FHandle(Index, Slots[Index].Generation);
	}

	FHandle Add(const TElement& Element)
	{
		TElement Copy = Element;
		return Add(MoveTemp(Copy));
	}

	bool IsValid(FHandle Handle) const
	{
		return Slots.IsValidIndex(Handle.Index)
			&& Slots[Handle.Index].bAlive
			&& Slots[Handle.Index].Generation == Handle.Generation;
	}

	TElement* Find(FHandle Handle)
	{
		return IsValid(Handle) ? &Slots[Handle.Index].Element : nullptr;
	}

	const TElement* Find(FHandle Handle) const
	{
		return IsValid(Handle) ? &Slots[Handle.Index].Element : nullptr;
	}

	/**
	 * 移除。世代号 +1，于是所有指向这个槽位的旧句柄立刻失效。
	 * @return 是否真的移除了（句柄本来就失效时返回 false）
	 */
	bool Remove(FHandle Handle)
	{
		if (!IsValid(Handle))
		{
			return false;
		}

		FSlot& Slot = Slots[Handle.Index];
		Slot.Element = TElement();
		Slot.bAlive = false;

		// ★ 世代号递增 —— 旧句柄从此对不上号
		++Slot.Generation;

		FreeIndices.Add(Handle.Index);
		--LiveCount;
		return true;
	}

	/** 按槽位下标取句柄。配合 GetSlotCount() 做确定性遍历。 */
	FHandle GetHandleAtSlot(int32 SlotIndex) const
	{
		if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].bAlive)
		{
			return FHandle();
		}
		return FHandle(SlotIndex, Slots[SlotIndex].Generation);
	}

	/**
	 * 遍历所有存活的元素。
	 * 顺序按槽位下标，与创建销毁历史无关 —— 保证模拟可复现。
	 */
	template <typename TFunc>
	void ForEach(TFunc&& Func) const
	{
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].bAlive)
			{
				Func(FHandle(Index, Slots[Index].Generation), Slots[Index].Element);
			}
		}
	}

	template <typename TFunc>
	void ForEachMutable(TFunc&& Func)
	{
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].bAlive)
			{
				Func(FHandle(Index, Slots[Index].Generation), Slots[Index].Element);
			}
		}
	}

	/** 收集所有存活的句柄（顺序确定） */
	void GetAllHandles(TArray<FHandle>& OutHandles) const
	{
		OutHandles.Reset();
		OutHandles.Reserve(LiveCount);
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].bAlive)
			{
				OutHandles.Add(FHandle(Index, Slots[Index].Generation));
			}
		}
	}

	friend FArchive& operator<<(FArchive& Ar, TXWRegistry& Registry)
	{
		Ar << Registry.Slots;
		Ar << Registry.FreeIndices;
		Ar << Registry.LiveCount;
		return Ar;
	}

private:
	struct FSlot
	{
		TElement Element;

		/** 从 1 开始。0 留给"从未使用过"，这样默认构造的句柄一定无效。 */
		int32 Generation = 0;

		bool bAlive = false;

		friend FArchive& operator<<(FArchive& Ar, FSlot& Slot)
		{
			Ar << Slot.Element;
			Ar << Slot.Generation;
			Ar << Slot.bAlive;
			return Ar;
		}
	};

	TArray<FSlot> Slots;
	TArray<int32> FreeIndices;
	int32 LiveCount = 0;
};
