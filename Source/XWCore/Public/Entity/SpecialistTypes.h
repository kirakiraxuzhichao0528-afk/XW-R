// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/YieldTypes.h"
#include "Entity/EntityHandles.h"

enum class EDistrictType : uint8;
class FDistrictRegistry;

/**
 * ============================================================================
 * 专家岗产出（M6.3-2a）
 * ============================================================================
 *
 * ⚠️⚠️ **这个文件是来补债的。**
 *
 *   `SpecialistSlots`、`Specialists`、`AssignSpecialist` 从 M3.3 就在了，
 *   ⭐ 但**专家岗一直没有任何产出** —— 产出结算里一次都没出现过它。
 *   ⚠️ 而且 `AssignSpecialist` 只被测试调过：
 *      **游戏里没有任何东西会往岗位上派人。**
 *
 *   ⭐ 于是「上岗」在此之前是**纯亏**：占着一个人，什么都不给。
 *   ⚠️⚠️ 这是「系统不报错地关着」的第六、七例
 *      （前五：金币来源、生产队列、解锁检查、魅力度脏标记、AI 改良）。
 *
 * 【⭐ 照抄真文明6】（已核实，非记忆）
 *
 *   ⚠️ 括号内是 GS 里区域建满后的升级值 —— ⏳ 我们还没做那层，先用基础值。
 *
 * 【⭐⭐ 两处本作独有的改动】（2026-09-04 用户定）
 *
 *   1. ⚠️ **没有伟人点数。**
 *      ⭐ 顺带核实到：**文明6 的专家本来就不给伟人点数**（那些点数来自
 *         区域与建筑本身）。而本作连伟人概念都没有（L4-3 天使体系替代伟人）——
 *         ⭐ 所以这条实际是「**确保别顺手把它抄进来**」。
 *
 *   2. ⭐ **每个专家额外给信仰**（⏳ 占位）。
 *      ⭐ 这是伟人点数腾出来的位置 —— 而信仰正是喂养序列体系的燃料，
 *         于是「专家 → 信仰 → 晋升」接成了一条线。
 * ============================================================================
 */

/** 专家岗的可调参数 */
struct FSpecialistParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Specialist 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * ⭐ 每个专家额外产出多少信仰（⏳ 占位 1.0）。
	 *
	 * ⚠️ 这一项**不在文明6 里** —— 它顶替的是伟人点数的位置（用户 2026-09-04 定）。
	 */
	float FaithPerSpecialist;

	/**
	 * ⚠️ 每栋建筑给几个专家位（文明6：1）。
	 *
	 * ⭐ 由此推出「每种专家上限 3」：一城每种区域一个，每区域最多 3 栋建筑。
	 */
	int32 SlotsPerBuilding;

	/**
	 * ⭐ **每种专家最多几个**（真文明6 规则：3，已核实）。
	 *
	 * 推导：每栋建筑给 1 个专家位，一个区域最多 3 栋建筑，
	 * 而一座城每种区域只能有一个 —— ⭐ 于是每种专家天然封顶 3。
	 *
	 * ⚠️ 我们的内容表里有神迹建筑配了 2 个位（本作独有）——
	 *    ⭐ 总数仍然封在这里，否则堆神迹建筑就能无限加专家，
	 *       把文明6 的这条平衡**抄漏了**。
	 */
	int32 MaxPerDistrict;
};


/** 派专家的检查结果（AI 第 b2 步） */
enum class EAssignSpecialistResult : uint8
{
	Ok = 0,
	NoDistrict,    // 没有这个区域 / 没有这个人
	NoSlot,        // 专家位满了
	AlreadyHere,   // 已经在这个区域当专家
};


namespace XWSpecialist
{
	/**
	 * ⭐ 一个专家在这种区域里产出什么（**真文明6 数值**）。
	 *
	 * ⚠️ 不含每专家的额外信仰 —— 那一项是本作独有的，由调用方按参数加。
	 */
	XWCORE_API FYields GetYieldPerSpecialist(EDistrictType District);

	/** ⭐ 这种区域的专家叫什么（文明6 的默认名） */
	XWCORE_API const TCHAR* GetSpecialistName(EDistrictType District);

	/** ⚠️ 这种区域收不收专家 —— 只有专业区域收 */
	XWCORE_API bool AcceptsSpecialists(EDistrictType District);

	/**
	 * ⭐⭐ 这座城**所有专家**的产出（M6.3-2a；解耦 J4 从 `FDistrictRegistry` 搬来，登记表只管谁在哪个岗）。
	 *
	 * ⚠️⚠️ 这是**补债**：专家岗从 M3.3 就在，但产出结算里**一次都没出现过** ——
	 *    ⭐ 上岗在此之前是纯亏，占着一个人什么都不给，而且**不报错**。
	 *
	 * ⭐ 每个专家给「所在区域的文明6 专家产出」+「本作独有的额外信仰」。
	 * ⚠️ 失效的区域不产出 —— 与建筑同一条规矩。
	 */
	XWCORE_API FYields GetCityYields(const FDistrictRegistry& Districts, FCityHandle City,
		const FSpecialistParams& Params);
}
