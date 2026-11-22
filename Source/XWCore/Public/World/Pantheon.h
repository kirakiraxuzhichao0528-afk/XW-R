// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/GodTypes.h"
#include "World/PantheonParams.h"

struct FRandomStream;
class FGodRegistry;
class FXWWorld;

/**
 * ============================================================================
 * 星空谱 —— 三维神谱（M6.1）
 * ============================================================================
 *
 * 【⭐⭐ 用户定：三维空间，而且每局动态】（2026-09-01）
 *
 *   我原本推荐一维环。用户否掉了，理由比我的强：
 *
 *   - ⚠️ 一维环**限制性太强**：以后加神必须"塞进环里"，
 *      而位置一旦排定，新神没有不打乱既有关系的插入方式。
 *   - ⭐⭐ 三维可以**在游戏里做成一张三维星点图** ——
 *      **因为外神本来就来自星空**。
 *
 * 【⭐⭐ 于是推出一件更要紧的事】
 *
 *   **神谱与「地图之外」是同一个空间。**
 *
 *   外神从地图之外逼近，而"之外"正是这张星图 ——
 *   「这位外神在神谱上离我们多远」与「它还有多久到」**是同一个量**。
 *   ⚠️ M6.6 的逼近系统按这个来，别再造第二套距离。
 *
 * 【⭐ 固定的是关系，随机的是方位】
 *
 *       固定：设计好的相邻 / 拉远关系（内容表里写死）
 *       随机：⭐ 每局的绝对坐标
 *
 *   ⚠️ 位置全固定的话，**每一局外神到达的顺序都一样**，
 *      那张星图就退化成了一张背景图。
 *
 * 【⭐ 犹格在原点】
 *   「与所有外神都是相邻途径」在这个模型里是**几何事实**，
 *   不是一条特例规则 —— 它不偏向任何方向，到任何一点的距离
 *   都由那一点自己决定。
 * ============================================================================
 */


namespace XWPantheon
{
	/**
	 * ⭐⭐ 摆一张星图：**带约束的力导向布局**。
	 *
	 *     ① 用种子在球内随机撒点
	 *     ② 相邻对之间加"弹簧"（拉近），拉远对之间加"斥力"
	 *     ③ 所有点之间有基础斥力（别挤成一团）
	 *     ④ 迭代若干次收敛
	 *
	 * ⭐ 同种子必出同一张星图 —— 可复现是项目底线。
	 * ⭐ 加神不用重排：新神只要声明和谁相邻，布局器自己找位置。
	 *
	 * ⚠️ 犹格（`bIsPlayerGod`）**钉在原点**，不参与迭代。
	 */
	XWCORE_API void Layout(FGodRegistry& Gods, FRandomStream& Stream,
		const FPantheonParams& Params);

	/** ⭐ 某个文明信的是哪位神。⚠️ 可能没有 —— 那是合法状态（文明比神多） */
	XWCORE_API FGodHandle FindGodOf(const FXWWorld& World, FCivilizationHandle Civilization);

	/**
	 * ⭐⭐ 开局造出这一局的神谱（M6.1）。
	 * ⚠️ 要在文明都建好之后调 —— 神与文明的绑定是双向的。
	 */
	XWCORE_API void CreatePantheon(FXWWorld& World, bool bBindToCivilizations);
}
