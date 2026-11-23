// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/GodTypes.h"
#include "Entity/XWHandle.h"

/**
 * ============================================================================
 * FGodRegistry —— 神的所有权中心
 * ============================================================================
 *
 * 神是一等实体，所以它有自己的注册表，
 *    与 FCityRegistry / FDistrictRegistry 同构。
 *
 * 它保证的那条一致性是：神 ↔ 文明的双向绑定。
 *    神知道谁在信它，文明知道自己信谁 —— 让调用方自己维护必然会漏，
 *    而漏了的症状是"这个文明的神不见了"或"一位神有两个信徒"，
 *    两者都不报错。
 *
 * ```
 * 主信仰  FCivilization::PrimaryGod  ↔  FGod::PrimaryBeliever      排他
 * 一个文明只能信一位神。
 * ```
 *
 *   ⚠️ 这几个字段手写一定会漏，所以进出口只有两个函数：
 *      `BindPrimaryFaith` / `RemoveFaith`。
 * ============================================================================
 */
class XWCORE_API FGodRegistry
{
public:
	void Reset();

	// --- 查询 ---------------------------------------------------------

	FGod* Find(FGodHandle Handle);
	const FGod* Find(FGodHandle Handle) const;

	int32 Num() const { return Gods.Num(); }
	void GetAllGods(TArray<FGodHandle>& OutHandles) const
	{
		Gods.GetAllHandles(OutHandles);
	}

	template <typename TFunc>
	void ForEachGod(TFunc&& Func) const { Gods.ForEach(Forward<TFunc>(Func)); }

	template <typename TFunc>
	void ForEachGodMutable(TFunc&& Func) { Gods.ForEachMutable(Forward<TFunc>(Func)); }

	/**
	 * 某个文明的主神是哪位。
	 *
	 *    要「全部所信」读 `FCivilization::Gods`；
	 *    要「他走哪条途径」用 `XWSequence::GetPathwayOf`（那是按人问的）。
	 */
	FGodHandle FindGodOf(FCivilizationHandle Civ) const;

	/** 玩家自己那位（犹格） */
	FGodHandle FindPlayerGod() const;

	// --- 修改 ---------------------------------------------------------

	FGodHandle AddGod(FGod&& God);

	/**
	 * 把一位神绑给一个文明当主信仰。
	 *
	 * 双向 + 附带：神记住主信徒、文明记住主神、`Pathway` 跟着走。
	 *
	 * 传入无效的文明句柄 = 解绑主信仰，那位神的主信仰位进入「无主」。
	 *
	 * 它只管主信仰那一个排他位置。
	 *
	 * @return 绑定成功了吗（那位神的主信仰位已被别人占住时会失败）
	 */
	bool BindPrimaryFaith(FGodHandle God, FCivilizationHandle Civ,
		class FEntityRegistry& Entities);

	/**
	 * 让一个文明不再信某位神（只能撤主信仰）。
	 *
	 * 撤主信仰会让那位神进入无主。
	 */
	bool RemoveFaith(FGodHandle God, FCivilizationHandle Civ,
		class FEntityRegistry& Entities);

	/**
	 * 文明灭亡 → 它的神进入无主状态，神本身不删。
	 */
	void OnCivilizationLost(FCivilizationHandle Civ);

	friend FArchive& operator<<(FArchive& Ar, FGodRegistry& Registry)
	{
		Ar << Registry.Gods;
		return Ar;
	}

private:
	TXWRegistry<FGod, FXWGodTag> Gods;
};
