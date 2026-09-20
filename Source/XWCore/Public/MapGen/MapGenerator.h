// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenPass.h"

/**
 * ============================================================================
 * FMapGenerator  —— 地图生成管线的驱动器
 * ============================================================================
 *
 * 按固定顺序跑一串 Pass。
 *
 * 【种子可复现是硬约束】
 *   同一个种子 + 同一套参数，必出逐字节一致的地图。
 *   这是调试与复现 bug 的刚需。
 *
 * 【只跑前 N 个 Pass】
 *   RunUpTo() 供**单 Pass 隔离测试**用（例如只跑 Pass 1，
 *   在没有后续 Pass 干扰的情况下检查板块划分）。
 *
 *   ⚠️ 2026-09-10 用户定：**调试面板不做单步查看**。
 *      面板的视图下拉已经能看到各 Pass 的产出字段，「停在第 N 步」没有额外价值。
 * ============================================================================
 */
class XWCORE_API FMapGenerator
{
public:
	FMapGenerator();

	// 持有 TUniquePtr 的 Pass 列表，天然不可拷贝。
	// 不显式禁掉的话，编译器会去实例化隐式拷贝赋值并报错。
	FMapGenerator(const FMapGenerator&) = delete;
	FMapGenerator& operator=(const FMapGenerator&) = delete;
	FMapGenerator(FMapGenerator&&) = default;
	FMapGenerator& operator=(FMapGenerator&&) = default;

	/** 跑完整条管线 */
	void Generate(const FMapGenParams& Params, FMapGenContext& OutContext) const;

	/**
	 * 只跑前 N 个 Pass 就停。供单 Pass 隔离测试用，不是面板的单步功能。
	 * @param PassCount  跑几个。<=0 表示只做初始化不跑任何 Pass
	 */
	void RunUpTo(const FMapGenParams& Params, int32 PassCount, FMapGenContext& OutContext) const;

	int32 GetPassCount() const { return Passes.Num(); }
	const TCHAR* GetPassName(int32 Index) const;

	/**
	 * 生成后自动把中间结果导成调试图。
	 * 传空字符串则关闭（默认关闭）。
	 */
	void SetDebugImageDirectory(const FString& Directory) { DebugImageDirectory = Directory; }
	const FString& GetDebugImageDirectory() const { return DebugImageDirectory; }

private:
	TArray<TUniquePtr<IMapGenPass>> Passes;
	FString DebugImageDirectory;
};
