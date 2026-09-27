// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 神性的流动：散落在地图上的神性、神陨落时释放、登神（2026-09-26 由 DivinityLedger 改名）
 * ============================================================================
 *
 * ⚠️ **神性不守恒，不记账**（决策 CB-2，2026-09-19；用户 2026-09-26 定整个删掉账本）。
 *    原来这里的「神性总账」—— 基线、审计、散逸 / 凝入序列 / 凭空产生三栏 —— 已删除。
 *    剩下的：人死在野外神性散在原地；神陨落时神性散出；登神时汲取附近散落的神性。
 *    人身上的神性像兵力，只靠征兵回补，不能从地上吸、不能被灌（2026-09-27）。
 * ============================================================================
 */

/** ⏳ 登临神位的可调参数（M6.7-4）—— 全是占位数值 */
struct FApotheosisParams
{
	/**
	 * ⭐⭐ 登位那一刻的清醒度（用户定：**0.5**，中度理性的旧日）。
	 *
	 * ⚠️ 清醒度 = 理性 / 神性，所以带上去 R 点理性就要吞 R/0.5 = 2R 的神性。
	 * ⭐ 这个数就是「成神的瞬间会汲取**大量**神性」里那个"大量"的定义。
	 */
	float TargetLucidity = 0.5f;

	/** ⭐ 从脚下往外几环收散落的神性 */
	int32 DrawRadius = 3;

	/**
	 * ⚠️ 至少要汲取到目标的几成才登得上去（⏳ 占位）。
	 *
	 * ⭐ 这是一道**真实的门槛**：地上得先躺着一位神的遗产。
	 *    ⚠️ 设成 0 的话，登临神位就变成"随时想上就上"。
	 */
	float MinDrawRatio = 1.0f;
};



namespace XWDivinityFlow
{
	/** ⚠️ 守恒容差 —— ⭐ 与理性那边同一个量级 */







	// --- ⭐ 散落在地图上的神性 -------------------------------------------

	/**
	 * ⭐⭐ 把神性**撒在一块地上**。
	 *
	 * > 2026-09-05 用户定：「神性散落在地图上**对地图产生影响**」
	 *
	 * ⏳ 现在的影响是：**站在上面的人会被动吸收它** ——
	 *    ⚠️ 而吸收超过自己理性载量就会失控（系统 B 现成）。
	 *    ⭐⭐ 于是「一位神死过的地方」会变成一片**走过去就会疯的土地**。
	 */
	XWCORE_API void Scatter(FXWWorld& World, int32 TileIndex, float Amount);

	/** ⭐ 这块地上散落着多少神性 */
	XWCORE_API float GetScatteredAt(const FXWWorld& World, int32 TileIndex);

	/** ⭐ 全图散落的总量 */
	XWCORE_API float GetTotalScattered(const FXWWorld& World);

	/**
	 * ⭐ 从一块地上取走最多 `Amount` 点散落的神性。
	 * @return 实际取到多少
	 */
	XWCORE_API float TakeScatteredAt(FXWWorld& World, int32 TileIndex, float Amount);

	// --- ⭐⭐ 陨落释放与登临神位（M6.7-3 / M6.7-4）------------------------

	/**
	 * ⭐⭐ 一位神陨落 → **神性释放**（M6.7-3）。
	 *
	 * > 「神死了神性不灭。」
	 *
	 * ```
	 * 2/3  散落在地图上        ⭐ 落在它化身站过的地方 / 信徒文明的首都
	 * 1/3  留在原文明的国库
	 * ```
	 *
	 * 原先还有 1/3 给弑神者；神性像兵力、不能灌给人，那一份并入散落（2026-09-27）。
	 *
	 * ⚠️ 一位神只释放一次 —— ⭐ `bDivinityReleased` 挡住重复释放：
	 *    没有这道闸，`ReapFallenGods` 每回合扫到它就再放一次，
	 *    ⚠️ 而那是每回合凭空造神性。
	 *
	 * @return 释放了多少
	 */
	XWCORE_API float ReleaseOnFall(FGodHandle God, FXWWorld& World);

	/** ⚠️ 登临神位为什么没成 —— ⭐ 一个 false 说明不了任何事 */
	enum class EApotheosisResult : uint8
	{
		Done = 0,

		/** ⚠️ 不是准神 —— ⭐ 只有容纳了特质的人才登得上去 */
		NotQuasiGod,

		/** ⚠️ 他没有途径，判不了继承谁 */
		NoPathway,

		/** ⚠️⚠️ **那条途径原来的神还活着**（用户定的硬前提） */
		PathwayGodStillAlive,

		/** ⚠️ 附近汲取不到足够的神性 */
		NotEnoughDivinity,

		Num
	};

	XWCORE_API const TCHAR* GetApotheosisResultName(EApotheosisResult Result);

	/**
	 * ⭐⭐ **登临神位** —— 准神成为**旧日**（M6.7-4，2026-09-05 用户定）。
	 *
	 * > 用户原话：「准神登临神位后是**成为旧日**，因为准神是有特质的，
	 * >   准神成神的瞬间会**汲取大量神性**，会变成只有中度理性，
	 * >   也就是 **0.5 状态**的旧日，而且准神成为旧日，
	 * >   **必须该途径原来的古神已经死了**。」
	 *
	 * ```
	 * 准神（纯理性 + 一份特质）
	 *   →  ⭐ 汲取大量神性  →  清醒度掉到 0.5（档 4）
	 *   →  ⚠️ 成为**旧日**，不是古神
	 *   →  ⭐ 从此重新走「被信仰 → 追平 → 古神」那条路
	 * ```
	 *
	 * ⭐⭐ 这条比"直接成古神"好得多：**登临神位不是终点，是重新回到起点。**
	 *    ⚠️ 一位刚登位的新神是**疯的** —— 它得再被人驯化一遍。
	 *
	 * ⭐ 新神**继承同一条途径**（用户定：甲）——
	 *    ⏳ 「新神带来新途径」是特殊剧情，待做。
	 *
	 * ⚠️⚠️ 那个 `FPerson` 会**从世界上消失**（旧日不在地上），
	 *    ⭐ 但他的理性是**转给新神**的，**不走 `KillPerson`** ——
	 *    走了的话理性会还回犹格的池子，⚠️ 新神一出生就是零理性。
	 */
	XWCORE_API EApotheosisResult AscendToGodhood(FPersonHandle Person,
		FXWWorld& World, FGodHandle& OutNewGod);
}
