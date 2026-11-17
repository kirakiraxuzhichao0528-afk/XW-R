// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 神国（用户 2026-11-11 定；卡 GODS/神）：一神一国，准神的神性就是本国国库的神性
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 谁算 | 有国籍的准神，亚当除外（亚当的神性照旧是他自己的，也不占名额） |
 * | 一国一位 | 本国已有活着的准神（亚当不算），别人晋升不了准神（卡在天使） |
 * | 同步 | 每回合年账之后、交战结算之后、神战前后、用了权能之后：先把上次同步以来他掉的神性（上次同步记下的数 − 现在身上的，记在 `FWorldYogAbilities::GodSynced`；第一次同步不扣）从国库扣，再把神性上限与当前都设成国库的数（不小于 0） |
 * | 国库到 0 | 神不死，倒下（一碰就倒、权能放不出来）；国库回到正数时，回合末那一次同步把他扶起来 |
 * | 不加在准神身上 | 凝聚、神的恩赐、兵营回补、大招的回满与抽空 |
 * | 灭国 | 这一国丢了最后一座城（城易手的那一刻），准神陨落；主角也一样，这一局输（死因 KingdomFell，用户 11-12） |
 * | C0-03 | 准神的神性不受理性容量限制（用户 11-11 改 C0-03：准神身上有特质） |
 */
namespace XWGodKingdom
{
	/** 他是不是神国的神（有国籍的准神，亚当除外） */
	XWCORE_API bool IsKingdomGod(const FXWWorld& World, FPersonHandle Person);
	/** 这一国有没有活着的神国之神（Except 不算） */
	XWCORE_API bool HasKingdomGod(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Except = FPersonHandle());
	/** 某国的准神是谁（一国一位，C3 第 17 步外交页「神与准神」）；没有返回空 */
	XWCORE_API FPersonHandle GetKingdomGod(const FXWWorld& World, FCivilizationHandle Civ);
	/** 同步一位 / 全部；bYearEnd：回合末那一次（顺带扶起国库回正的、灭国的陨落） */
	XWCORE_API void SyncOne(FXWWorld& World, FPersonHandle Person, bool bYearEnd = false);
	XWCORE_API void SyncAll(FXWWorld& World, bool bYearEnd = false);
}
