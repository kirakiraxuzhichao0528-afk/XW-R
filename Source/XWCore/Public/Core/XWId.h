// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * TXWId  —— 强类型的实体 / 内容 ID
 * ============================================================================
 *
 * 【为什么需要】
 *   本作会同时存在大量整数 ID：文明、城市、人、神、途径、资源、改良、神迹……
 *   如果全用裸 int，把城市 ID 传给要文明 ID 的函数是编译器不会报错的经典 bug，
 *   而且这类 bug 在模拟系统里表现为"数值莫名其妙"，极难排查。
 *
 *   用不同的 Tag 类型把它们区分开，误传直接编译失败。
 *
 * 【为什么地块索引不用这个】
 *   地块索引会被当成数组下标高频使用（Tiles[Index]），包装反而处处打架。
 *   分界线：**数组下标用裸 int32，实体 / 内容 ID 用 TXWId。**
 *
 * 【无效值】统一为 INDEX_NONE (-1)，与 UE 惯例一致。
 * ============================================================================
 */
template <typename TTag>
struct TXWId
{
	/** int16 足够：内容表和同场实体的数量级都远小于 32767 */
	int16 Value = INDEX_NONE;

	constexpr TXWId() = default;
	constexpr explicit TXWId(int16 InValue) : Value(InValue) {}

	constexpr bool IsValid() const { return Value != INDEX_NONE; }
	constexpr int32 AsInt() const { return static_cast<int32>(Value); }

	friend constexpr bool operator==(TXWId A, TXWId B) { return A.Value == B.Value; }
	friend constexpr bool operator!=(TXWId A, TXWId B) { return A.Value != B.Value; }

	friend uint32 GetTypeHash(TXWId Id) { return ::GetTypeHash(Id.Value); }

	friend FArchive& operator<<(FArchive& Ar, TXWId& Id)
	{
		Ar << Id.Value;
		return Ar;
	}

	FString ToString() const
	{
		return IsValid() ? FString::FromInt(Value) : TEXT("None");
	}
};


// --- Tag 类型。只用于区分，永远不会被实例化。 ---------------------------------

struct FXWResourceTag {};
struct FXWImprovementTag {};
struct FXWLandmarkTag {};

/**
 * 资源类型 ID —— 指向**静态类型表**。
 *
 * 三类（奖励 / 安抚物 / 神性载体材料）的分类信息在表里，不在地块上。
 * 资源不需要每格独立的状态：这格的铁矿和那格的铁矿完全一样。
 */
using FResourceId = TXWId<FXWResourceTag>;

/**
 * 改良设施 ID —— 指向**静态类型表**。一格最多一个。
 *
 * ⏳ 「被掠夺」状态尚未决定要不要做（M7 军事系统已落地，这条仍未定）。
 */
using FImprovementId = TXWId<FXWImprovementTag>;

/**
 * 神迹 ID —— ⚠️ 指向**运行时实例**，不是静态类型。
 *
 * 与资源/改良不同，神迹需要两层（设计文档 L0-5）：
 *   - **模板**：这类神迹叫什么、有什么效果（静态内容）
 *   - **实例**：地图上实际存在的这一个 —— 在哪、什么状态、醒没醒
 *
 * 因为神迹分「普通地标」与「主动实体」，后者可举行仪式、可被唤醒、
 * 有自己的状态与脾气，更接近一个驻留在地图上的角色。
 * 而且神迹**可后天生成**（某位神陨落，坠落处成为新神迹），
 * 所以实例表是**运行时会增长的**，不是打包时就固定的内容表。
 *
 * 【多格神迹】让相邻几格指向**同一个实例 ID** 即可，不需要额外机制。
 *
 * ⏳ 实例表**至今未建**。M0.3 生成神迹时先发临时 ID，沿用到现在。
 */
using FLandmarkId = TXWId<FXWLandmarkTag>;

// ---------------------------------------------------------------------------
// ⚠️ 领土**没有**「地块归属」ID —— 唯一真相是
//   FCity::OwnedTiles（正向）与 FCityRegistry::GetTileOwner（反向）。
//
//   连带作废的还有原来那条规则「文明灭亡后槽位若被复用，旧地块会静默
//   归到新文明名下，所以灭亡时必须显式清理地块」—— 载体没了，规则自然消失。
//   城市销毁时清理反向索引的逻辑在 FCityRegistry 里，已经有了。
// ---------------------------------------------------------------------------
