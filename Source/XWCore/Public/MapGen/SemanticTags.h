// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FMapGenContext;

/**
 * ============================================================================
 * 语义地标 —— 让剧情事件能引用"地方"而不是坐标
 * ============================================================================
 *
 * 【要解决的问题】
 *   地图完全程序生成，每局都不一样。而剧情事件想写：
 *       「南方那座旧日遗迹苏醒了」
 *   但代码里没法写"南方那座旧日遗迹"——这局它在 (34,12)，下局在 (71,45)，
 *   再下局那块大陆压根不存在。
 *
 *   不做语义地标的话只剩两条路，都不好：写死坐标（换图就失效），
 *   或者写成完全和地点无关的事件（叙事力量大打折扣）。
 *
 * 【做法】
 *   地图生成完后跑一遍分析器，给地图贴上**有意义的名字**：
 *       最大的大陆 = 大陆 #2
 *       最偏远的神迹 = 地块 2871
 *       被海隔绝的文明 = 文明 #5
 *
 *   事件的条件与效果引用**标签**，运行时解析成实际目标。
 *   同一个事件每局落在不同地方，但每次都说得通。
 *
 * 【为什么是「规则系统」而不是一堆写死的字段】
 *   硬编码写法下，新增一种"地方"要改：结构体 + 生成器 + 序列化 + 事件取值，四处。
 *   规则系统下**只加一条规则**，别处都不动。
 *   本作会写几百个事件、写好几年，每个都可能想要一种新的"地方"。
 *
 * 【当前状态】只有框架 + 五条示例规则，完整标签清单等事件系统设计时再扩。
 * ============================================================================
 */

/** 标签指向什么类型的目标 */
enum class ESemanticTargetType : uint8
{
	Tile = 0,          // 一个地块
	Continent,         // 一块大陆
	StartPosition,     // 一个文明的起始点（下标即文明编号）
};

struct FSemanticTag
{
	FName Name;

	ESemanticTargetType TargetType = ESemanticTargetType::Tile;

	/** 目标：地块索引 / 大陆编号 / 文明编号 */
	int32 TargetIndex = INDEX_NONE;

	/**
	 * 这条标签是"关于谁"的。
	 *
	 * 用于带参数的标签，比如「{文明3}所在的大陆」——
	 * Name = "CivContinent"，Subject = 3，TargetIndex = 大陆编号。
	 * INDEX_NONE 表示全局标签（如「最大的大陆」）。
	 */
	int32 Subject = INDEX_NONE;

	/** 存档 */
	friend FArchive& operator<<(FArchive& Ar, FSemanticTag& T)
	{
		uint8 TypeByte = static_cast<uint8>(T.TargetType);
		Ar << T.Name << TypeByte << T.TargetIndex << T.Subject;
		if (Ar.IsLoading())
		{
			T.TargetType = static_cast<ESemanticTargetType>(TypeByte);
		}
		return Ar;
	}
};

/**
 * 标签表。查询接口刻意做得简单，因为它的消费者是事件系统的条件求值，
 * 那里只需要"给我这个名字对应的目标"。
 */
class XWCORE_API FSemanticTagTable
{
public:
	void Reset() { Tags.Reset(); }

	void Add(FName Name, ESemanticTargetType TargetType, int32 TargetIndex,
		int32 Subject = INDEX_NONE)
	{
		Tags.Add(FSemanticTag{ Name, TargetType, TargetIndex, Subject });
	}

	int32 Num() const { return Tags.Num(); }
	TConstArrayView<FSemanticTag> GetAll() const { return Tags; }

	/** 找一条标签。Subject 为 INDEX_NONE 时匹配任意 Subject 的第一条。 */
	const FSemanticTag* Find(FName Name, int32 Subject = INDEX_NONE) const
	{
		for (const FSemanticTag& Tag : Tags)
		{
			if (Tag.Name != Name)
			{
				continue;
			}
			if (Subject != INDEX_NONE && Tag.Subject != Subject)
			{
				continue;
			}
			return &Tag;
		}
		return nullptr;
	}

	/** 找出同名的全部标签（如每个文明各有一条的那种） */
	void FindAll(FName Name, TArray<const FSemanticTag*>& OutTags) const
	{
		OutTags.Reset();
		for (const FSemanticTag& Tag : Tags)
		{
			if (Tag.Name == Name)
			{
				OutTags.Add(&Tag);
			}
		}
	}

	/** 存档 */
	friend FArchive& operator<<(FArchive& Ar, FSemanticTagTable& Table)
	{
		Ar << Table.Tags;
		return Ar;
	}

private:
	TArray<FSemanticTag> Tags;
};

/**
 * 一条标签规则。
 *
 * 新增一种"地方" = 往规则列表里加一条，不动生成器的任何其他部分。
 */
struct FSemanticRule
{
	/** 供调试与日志显示 */
	FName Name;

	/** 读地图，往表里写零条或多条标签 */
	TFunction<void(const FMapGenContext&, FSemanticTagTable&)> Evaluate;
};

/** 五条示例规则。完整清单待事件系统设计时扩充。 */
namespace XWSemanticRules
{
	XWCORE_API const TArray<FSemanticRule>& GetDefaultRules();
}
