// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 存档辅助：按键排序写 TMap / TSet（MF.7）
 * ============================================================================
 *
 * 【为什么】TMap / TSet 的遍历顺序取决于内部稀疏数组的空洞：
 *    同样的内容，删过元素的容器与读档后紧凑的容器顺序不同，直接 `Ar << Map` 会写出不同的字节。
 *    存档往返测试比的是字节，所以存的时候统一排序；读的时候照常读。
 *
 * ⚠️ 这只让「写出来的字节」规范；内存里的遍历顺序读档前后仍可能不同。
 *    如果某处逻辑依赖 TMap 遍历顺序，存档往返测试会在后续回合报出分叉。
 * ============================================================================
 */
namespace XWArchive
{
	/** 排序用的比较器：默认用 operator<；⚠️ UE5 的 FName 没有 operator<，要用字典序比较 */
	template <typename T>
	struct FSortLess
	{
		bool operator()(const T& A, const T& B) const { return A < B; }
	};

	template <>
	struct FSortLess<FName>
	{
		bool operator()(const FName& A, const FName& B) const { return A.LexicalLess(B); }
	};

	template <typename KeyType, typename ValueType>
	void SerializeSorted(FArchive& Ar, TMap<KeyType, ValueType>& Map)
	{
		if (Ar.IsSaving())
		{
			TMap<KeyType, ValueType> Sorted = Map;
			Sorted.KeySort(FSortLess<KeyType>());
			Ar << Sorted;
		}
		else
		{
			Ar << Map;
		}
	}

	template <typename ElementType>
	void SerializeSorted(FArchive& Ar, TSet<ElementType>& Set)
	{
		if (Ar.IsSaving())
		{
			TArray<ElementType> Elements = Set.Array();
			Elements.Sort(FSortLess<ElementType>());
			TSet<ElementType> Sorted(Elements);
			Ar << Sorted;
		}
		else
		{
			Ar << Set;
		}
	}
}
