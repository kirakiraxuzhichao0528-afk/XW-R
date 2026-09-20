// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

// ⭐ `ESequenceRank` 与 `FSkillDef` 都在这儿
#include "Entity/GodTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 途径养成 · 沐浴神恩（M6.3-3）
 * ============================================================================
 *
 * 【⭐⭐ 用户 2026-09-04 定的链条】
 *
 * ```
 * 在特色区域**沐浴神恩**  →  神性 + 理性足够  →  角色选择**突破**
 *                        →  突破成功  →  获得该阶段的途径技能
 * ```
 *
 * 【⭐ 三条要点，每条都推翻了我原来的设想】
 *
 *   1. **途径技能是固定的** —— 不是随机学到的，每条途径的每一级写死三个
 *      （1 被动 2 主动）。
 *
 *   2. ⭐ **技能来自「突破」，不是来自「熬回合」。**
 *      ⚠️ 我原本打算做成"在专家岗上待够回合就学到技能" ——
 *         那样技能会**自己长出来**，玩家没有任何决策。
 *      ⭐ 现在它是一次**主动选择**：攒够了，你决定突不突破。
 *
 *   3. ⭐⭐ **日常养成到处都能进行，特色区域只是更快；
 *      但沐浴神恩必须在特色区域。**
 *      ⚠️ 这两件事不一样：养成是积累，沐浴神恩是**突破前的那道门**。
 *
 * 【⚠️ 边界：突破本身不在这里】
 *
 *   「突破」= 序列晋升 = **M6.5** 的内容（用户 2026-09-04 定：甲）。
 *   ⭐ 那边已经配好了名额（圣徒 4 / 天使 2 / 天使之王 1）、特质容纳、圣徒转途径。
 *
 *   ⚠️⚠️ 所以本文件**只把人送到门口**：养成进度、沐浴神恩、以及
 *      「授予某一级技能」这个动作。**推门的那只手在 M6.5。**
 *      ⭐ 在这里写明，是为了 M6.5 开工时知道这半截已经铺好了。
 * ============================================================================
 */

/** 途径养成的可调参数。⏳ 全是占位数值 */
struct FPathwayTrainingParams
{
	/** ⭐ 在**普通**区域的专家岗上，每回合积累多少养成进度 */
	float ProgressPerTurn = 1.0f;

	/**
	 * ⭐⭐ 特色区域的**加速倍率**（⏳ 占位 3.0）。
	 *
	 * > 用户 2026-09-04：「特色区域的作用是**加速**角色途径养成。」
	 *
	 * ⚠️ 注意它是"更快"而不是"唯一" —— ⭐ 别写成只有特色区域才涨，
	 *    那会让没建起特色区域的文明**完全无法培养**，
	 *    而用户明确说了日常养成到处都能进行。
	 */
	float UniqueDistrictMultiplier = 3.0f;

	/** ⏳ 攒到多少可以去沐浴神恩 */
	float GraceThreshold = 20.0f;

	/**
	 * ⭐ 突破要求的神性与理性（⏳ 占位）。
	 * ⚠️ 判定在 M6.5，这里只提供数值与查询。
	 */
	float BreakthroughDivinity = 5.0f;
	float BreakthroughReason = 10.0f;
};


/** 为什么沐浴不了神恩 —— ⭐ 每一条都要说得出人话 */
enum class EGraceResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NoPathway,          // ⚠️ 无主文明的人没有途径
	NotInUniqueDistrict,// ⚠️⚠️ **沐浴神恩必须在特色区域**（用户定）
	NotEnoughProgress,  // 养成还不够
	AlreadyBathed,      // 已经沐浴过了，等着突破
	AtMaxRank,          // ⚠️ 已经到顶，没有下一级可突破

	Num
};

XWCORE_API const TCHAR* GetGraceResultName(EGraceResult Result);


namespace XWPathway
{
	/**
	 * ⭐ 每回合推进所有专家的养成进度。
	 *
	 * ⚠️ 只有**在专家岗上**的人会涨 —— ⭐ 特色区域涨得快（倍率），
	 *    普通区域也涨（用户定：日常养成到处都能进行）。
	 *
	 * @return 这一回合有几个人涨了进度
	 */
	XWCORE_API int32 TickTraining(FXWWorld& World);

	/**
	 * ⭐⭐ 沐浴神恩 —— **突破前的那道门**。
	 *
	 * ⚠️⚠️ **必须在特色区域**（用户 2026-09-04 定）——
	 *    ⭐ 于是「这个人往哪条路走」是由**玩家把他放在哪儿**决定的，
	 *       而不是他自己长出来的。
	 */
	XWCORE_API EGraceResult BatheInGrace(FPersonHandle Person, FXWWorld& World);

	/**
	 * ⭐ 这个人现在够不够突破的条件（沐浴过 + 神性 + 理性）。
	 *
	 * ⏳ **突破本身在 M6.5** —— 这里只回答"够不够"。
	 */
	XWCORE_API bool CanBreakThrough(FPersonHandle Person, const FXWWorld& World);

	/**
	 * ⭐⭐ 把某一级解锁的途径战法授予这个人。
	 *
	 * ⭐⭐ 四个槽里途径自己出的只有两个：
	 *    **初阶**给主技能（槽 1），**天使阶**给领域（槽 4）。
	 *    ⚠️ 槽 2 / 3 是**中立池**，不由途径发 —— ⏳ 而中立池还不存在（🔗 H-58）。
	 *
	 * ⚠️ 主技能在初阶就拿到，**中/高阶不再授一遍** ——
	 *    ⭐ 长的是强度（`GetSignatureSkillRatio()` 50/75/100），不是数量。
	 *
	 * ⏳ ⚠️ **目前没有自动调用方** —— 调它的是「突破」，而突破在 M6.5。
	 *    ⭐ 在这里写明，是为了它不会烂成一段"绿着但走不到"的代码。
	 *
	 * @return 授予了几个技能（⚠️ 已经有的不重复给）
	 */
	XWCORE_API int32 GrantSkillsForRank(FPersonHandle Person, ESequenceRank Rank,
		FXWWorld& World);

	/** ⭐ 这个人已经掌握的途径技能（按途径表查，给面板用） */
	XWCORE_API void GetKnownSkills(FPersonHandle Person, const FXWWorld& World,
		TArray<FSkillDef>& OutSkills);

	// --- ⭐⭐ 跨途径容纳与半疯（M6.3-4，L4-3）----------------------------

	/**
	 * ⭐ 这个人去容纳**另一条途径**的东西，会不会半疯。
	 *
	 * ⚠️⚠️ **复用 M6.1 的神谱耦合度**（`XWPantheon::WouldMadden`）——
	 *    ⭐ 绝不另造第二套距离。神谱与「地图之外」是同一个空间，
	 *       M6.6 的外神逼近也要走这一套。
	 *
	 * ⭐ 犹格（玩家）**万能兼容**，永远不会半疯（L4-3）。
	 * ⚠️ 容纳**本途径**的东西当然也不会。
	 */
	XWCORE_API bool WouldMaddenBy(FPersonHandle Person, FName SourcePathway,
		const FXWWorld& World);

	/**
	 * ⭐⭐ 容纳一份来自 `SourcePathway` 的东西，⚠️ 跨得太远就**落半疯标记**。
	 *
	 * ⏳ ⚠️ **目前没有自动调用方** —— 调它的是「容纳特质」，而那在 M6.5。
	 *    ⭐ 在这里写明，是为了它不会烂成一段"绿着但走不到"的代码。
	 *
	 * ⏳ 半疯**在 M10 之前没有任何机械后果**（效果载体是 LLM 人格）——
	 *    ⚠️ 所以它必须在面板上看得见，否则就是个埋雷。
	 *
	 * @return 是否因此半疯了
	 */
	XWCORE_API bool ContainFrom(FPersonHandle Person, FName SourcePathway,
		FXWWorld& World);
}
