// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FMapGenContext;

/**
 * ============================================================================
 * IMapGenPass  —— 地图生成管线的一个步骤
 * ============================================================================
 *
 * 【统一签名：读 Context → 写 Context】
 *   每个 Pass 只做一件事，且只通过 Context 与其他 Pass 通信。
 *   因此它可以单独构造、单独跑、单独可视化、可跳过。
 *
 *   这不是为了架构好看 —— 调地图生成器如果只能看最终结果，等于盲调：
 *   沙漠位置不对，你分不清是板块画错了、风带错了、还是雨影算错了。
 *   能单独看每一步的中间结果，才是这套管线能被调出来的前提。
 *
 * 【Pass 序号】决定它取哪一路随机流（见 FMapGenContext::MakeStream）。
 *   ⚠️ 序号一旦定下就不要改，改了同种子会生成出不同的图。
 * ============================================================================
 */
class XWCORE_API IMapGenPass
{
public:
	virtual ~IMapGenPass() = default;

	/** 供日志与调试面板显示 */
	virtual const TCHAR* GetName() const = 0;

	/** 该 Pass 的固定序号，用于取专属随机流 */
	virtual int32 GetPassIndex() const = 0;

	/** 执行。前置 Pass 的产出已经在 Context 里。 */
	virtual void Execute(FMapGenContext& Context) = 0;
};
