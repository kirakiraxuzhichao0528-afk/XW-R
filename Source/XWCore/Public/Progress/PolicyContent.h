// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Progress/PolicyTypes.h"

/**
 * ============================================================================
 * 政体表 / 政策卡表
 * ============================================================================
 *
 * 【⭐ 世俗那一半用真文明6 的数据】
 *   政体的名字、插槽配比、卡的名字与效果，都照文明6。
 *
 * 【⚠️ 但"哪个节点解锁哪张卡"是**摆位**，不是文明6 原样】
 *   文明6 有五十来个市政节点，我们的市政树目前只有 9 个占位节点。
 *   卡挂在哪一个上，只能是我们自己摆的 —— 树长齐之前没有"原样"可抄。
 *   ⭐ 卡本身（名字、效果、插槽类型）仍然是真文明6 的。
 *
 * 【⚠️⚠️ 表里**不放**没有解锁节点的政体】
 *   XWProgress::IsUnlocked 的规则是「没有任何节点提到它 = 不需要解锁」——
 *   所以往表里塞一个没人解锁的政体，结果不是"永远锁着"，
 *   而是**第一回合就能用**。文明6 的君主制/商业共和/民主/法西斯/共产
 *   因此都还不在表里，等市政树长到那儿再加。
 *
 * 【⭐ 神学信条是本作独有的，全部占位】
 * ============================================================================
 */

namespace XWPolicy
{
	/** ⏳ 占位内容表 */
	XWCORE_API const TArray<FGovernmentDef>& GetGovernments();
	XWCORE_API const TArray<FPolicyCardDef>& GetPolicyCards();

	XWCORE_API const FGovernmentDef* FindGovernment(FName Id);
	XWCORE_API const FPolicyCardDef* FindCard(FName Id);
}
