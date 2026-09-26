// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 城市边界扩张
 * ============================================================================
 *
 * 【为什么现在才有】
 *   ⚠️⚠️ 2026-09-10 梳理 M2 时查出：`FCityRegistry::ClaimTile` 全库**只在建城那一刻**
 *      被调用过，建完城之后领土**再也不会增长**。
 *      而决策记录 L2-1 写着「边界扩张：文化自动扩张 + 金币购买，两条都保留」——
 *      **两条都没实现**，连接口都没有。
 *
 *   ⭐ `FCity::CultureStockpile` 字段早就在了，注释写着「文化累积，用于自动扩张边界」，
 *      而它**零个读写点** —— 字段建好了，功能没做。
 *
 *   后果不是少个功能：建城占 2 环 19 格，工作范围却是 3 环 37 格，
 *   而 `CityYields` 明确要求「只能工作自己领土内的格」——
 *   ⚠️ 第三环那 18 格**永远够不着**，城市人口被一个谁也没打算设的上限卡住。
 *
 * 【两条路的规则不一样 —— 这是文明6 的做法，不要合并】
 *
 *   2026-09-10 上网核对（CivFanatics 讨论帖与公式帖），三处与「凭印象写」的版本不同：
 *
 *   | 项 | 文化扩张 | 金币购买 |
 *   | --- | --- | --- |
 *   | 代价 | 按**已由文化取得的格数**：`10 + 6 × n^1.3` | 按**环数**：二环 50、三环 75 |
 *   | 相邻要求 | 无 —— 走「环完成」规则 | ⭐ **必须与已有领土相邻** |
 *   | 半径 | 5 环 | 3 环 |
 *   | 涨价 | 不随时代 | ⭐ `基础值 × (1 + 4 × 游戏进度)`，后期到五倍 |
 *
 *   ⚠️ 「环完成」＝ **一整环填满才会去下一环**。所以文化扩张不需要相邻判定，
 *      环序本身就保证了不会出现飞地。
 *
 * 【本作的两处适配，都是刻意的】
 *   ⏳ 文化能到 5 环，而工作范围只有 3 环 —— 第 4、5 环拿到手目前**只是领土**，
 *      不产出、也没法工作。🔗 等 M3 区域占格之后才谈得上价值。照搬文明6 先留着。
 *   ⭐ 「游戏进度」文明6 取科技树与市政树完成度的较大者；本作有三棵树，
 *      取三棵中的最大值（神学树是本作独有的第三棵）。
 * ============================================================================
 */

struct FBorderParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Border 段（ER-6-10D D-6），这里只有字段与说明

	// --- 文化扩张：文明6 的 10 + 6 × n^1.3 ---
	float CultureBase;
	float CultureCoefficient;
	float CultureExponent;

	/** ⚠️ 文明6 是 5 环。本作工作范围只有 3 环，第 4、5 环目前只是领土 */
	int32 CultureMaxRadius;

	// --- 金币购买：文明6 的 基础值 × (1 + 4 × 游戏进度) ---
	/** 第二环的基础价 */
	float GoldBaseRing2;

	/** 第三环的基础价 —— ⚠️ 越远越贵，不是一个价 */
	float GoldBaseRing3;

	/** 进度系数。文明6 是 4，即满进度时涨到五倍 */
	float GoldProgressScale;

	/** ⚠️ 购买只到 3 环，比文化的 5 环近 */
	int32 PurchaseMaxRadius;
};


namespace XWBorders
{
	/** 购买失败的原因。⚠️ 用枚举而不是 bool —— 面板要说清为什么买不了 */
	enum class EPurchaseResult : uint8
	{
		Ok = 0,
		NoCity,
		InvalidTile,
		AlreadyOwned,      // 已经有主（自家或别家）
		TooFar,            // 超出购买半径
		NotAdjacent,       // 不与本城已有领土相邻
		NotEnoughGold,
	};

	XWCORE_API const TCHAR* GetPurchaseResultName(EPurchaseResult Result);

	// --- 文化扩张 -------------------------------------------------------

	/** 下一格要多少文化：`Base + Coef × n^Exp`，n = 已由文化取得的格数 */
	XWCORE_API float GetCultureCost(const FXWWorld& World, FCityHandle City);

	/**
	 * 下一格会扩到哪里。
	 *
	 * ⭐ 环完成规则：从第 1 环往外找**第一个还有空格的环**，
	 *    在那一环里按地块产出取最好的一格；同分取索引小的（确定性）。
	 *
	 * @return 格子索引；⚠️ 没有可扩的格时返回 INDEX_NONE（周围被占满或已到半径上限）
	 */
	XWCORE_API int32 FindNextCultureTile(const FXWWorld& World, FCityHandle City);

	/**
	 * 每回合结算：把这一回合的文化产出累进城市，够了就扩一格。
	 *
	 * ⚠️ **每回合最多扩一格** —— 攒了很多文化也不会一次吃掉一整圈。
	 * @return 是否扩了一格
	 */
	XWCORE_API bool TickBorderGrowth(FXWWorld& World, FCityHandle City,
		float CultureThisTurn);

	// --- 金币购买 -------------------------------------------------------

	/** 这一格要多少金币。⚠️ 不可购买时返回 -1 */
	XWCORE_API float GetTileGoldCost(const FXWWorld& World, FCityHandle City,
		int32 TileIndex);

	/** 买下一格。⚠️ 会从文明国库扣金币 */
	XWCORE_API EPurchaseResult PurchaseTile(FXWWorld& World, FCityHandle City,
		int32 TileIndex);

	/**
	 * 当前最值得买的那一格（按地块产出评分）。
	 * ⏳ 目前只有调试面板在用 —— **AI 不买地**（用户 2026-09-10 定：先只做接口）。
	 */
	XWCORE_API int32 FindBestPurchasableTile(const FXWWorld& World, FCityHandle City);

	/** 游戏进度 [0,1]：三棵树完成度的最大值。文明6 取科技与市政的较大者 */
	XWCORE_API float GetGameProgress(const FXWWorld& World, FCivilizationHandle Civ);
}
